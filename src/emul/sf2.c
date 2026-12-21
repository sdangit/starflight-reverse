// SF2 reference runtime. Execute the supplied 16-bit Forth engine and its
// graphics driver. Guest files live in RAM and have no host write path.
#include <SDL.h>
#include <unicorn/unicorn.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "graphics.h"
#include "speaker.h"
#include "sf2_step.h"
#include "saves.h"
#include "session.h"
#include "disk_trace.h"
#include <strings.h>
#include "../disasOV/global.h"
#include "../../starflt2-out/data/dictionary.h"
#include "../../starflt2-out/data/directory.h"

enum
{
    PSP = 0x193,
    BASE = PSP * 16,
    RAM_SIZE = 0x200000
};
static uc_engine *cpu;
static unsigned char *ram;
static Sf2Scheduler guest;
static Sf2Status cpu_status;
static int trace, comm_trace, mode = 3, saw_port, resumed;
static unsigned dta = BASE + 0x80, key;
static unsigned char palette[768];

static void check(uc_err err)
{
    if (err != UC_ERR_OK)
    {
        fprintf(stderr, "SF2 CPU: %s\n", uc_strerror(err));
        exit(1);
    }
}

static unsigned reg(int r)
{
    unsigned v = 0;
    check(uc_reg_read(cpu, r, &v));
    return v;
}

static void put(int r, unsigned v) { check(uc_reg_write(cpu, r, &v)); }

#define R(r) reg(UC_X86_REG_##r)
#define W(r, v) put(UC_X86_REG_##r, (v))

static unsigned word(unsigned addr) { return ram[addr] | ram[addr + 1] << 8; }

static void store(unsigned addr, unsigned v)
{
    ram[addr] = v;
    ram[addr + 1] = v >> 8;
}

// The overlay number is a paragraph offset in the combined disks.
// Lookups must remain safe even when reporting corrupt guest state.
static int overlay_index(unsigned segment)
{
    if (segment)
        for (int i = 0; dir[i].name; i++)
            if (dir[i].start == (int)(segment << 4))
                for (int j = 0; overlays[j].name; j++)
                    if (overlays[j].id == dir[i].idx) return j;
    return -1;
}

static const char *overlay_name(int index)
{
    return index < 0 ? "STARFLT2" : overlays[index].name;
}

static const WORD *nearest(unsigned address, int ov)
{
    const WORD *best = NULL;
    if (address < FILESTAR0SIZE + 0x100) ov = -1;
    else if (ov < 0) return NULL;
    for (const WORD *w = dictionary; w->name; w++)
        if (w->ov == ov && w->word <= address && (!best || best->word < w->word))
            best = w;
    return best;
}

static void location(const char *label, unsigned address, int ov)
{
    const WORD *w = nearest(address, ov);
    if (w) fprintf(stderr, "  %s %04x  %s %s+%x\n", label, address,
                   overlay_name(w->ov), w->name, address-w->word);
}

// In DAMAGE-OV, both death messages call WEAF4, which polls 'KEY,
// waits in KEY, then calls BYE. Match both threaded return cells so
// ordinary combat input cannot be mistaken for the game-over prompt.
static int game_over;
static void trace_game_over(void)
{
    if (game_over || word(BASE+0x570d) != 0x8faf || R(SS) != PSP) return;
    unsigned bp = R(BP), end = word(BASE+0x78e);
    if (bp > end || end-bp > 1024) return;
    for (unsigned p = bp; p+4 <= end; p += 2) {
        unsigned key_return = word(BASE+p), caller = word(BASE+p+2);
        if (key_return != 0xeb0d && key_return != 0xeb11) continue;
        if (caller != 0xeb32 && caller != 0xeb51) continue;
        fprintf(stderr, "SF2 %u ms  GAME OVER (%s), waiting for key before BYE\n",
                guest.milliseconds, caller == 0xeb32 ? "hull destroyed" : "crew deceased");
        game_over = 1;
        return;
    }
}

static void diagnostics(void)
{
    unsigned seg = word(BASE+0x570d);
    int ov = overlay_index(seg);
    fprintf(stderr, "SF2 %u ms  OV=%04x (%s) context=%u XY=(%d,%d) SP=%04x BP=%04x INT00=%04x:%04x\n",
            guest.milliseconds, seg, overlay_name(ov), word(BASE+0x5c2c),
            (int16_t)word(BASE+0x5f31), (int16_t)word(BASE+0x5f3c),
            R(SP), R(BP), word(2), word(0));
    if (R(CS) != PSP) return;
    location("IP", R(IP), ov);
    location("SI", R(SI), ov);
    // Forth mixes loop counters and data with return addresses. Only show
    // plausible call cells, using the currently loaded overlay for names.
    unsigned bp = R(BP), end = word(BASE+0x78e);
    if (R(SS) != PSP || bp > end || end-bp > 1024) return;
    fprintf(stderr, "  Possible Forth callers (current overlay only)\n");
    for (unsigned p = bp; p < end; p += 2) {
        unsigned si = word(BASE+p);
        if (si < 0x102 || si > 0xf600) continue;
        unsigned target = word(BASE+si-2)+2;
        const WORD *w = nearest(target, ov);
        if (!w || w->word != target) continue;
        location("->",si-2,ov);
        // MODULE executes another overlay. Older addresses can refer to
        // entirely different words occupying the same memory.
        if (si == 0x84e5) break;
    }
}

// Opt-in observation only. The Forth 2! primitive stores the high word
// first, so the low write supplies the complete deadline before commit.
static void comm_write(uc_engine *uc, uc_mem_type type, uint64_t address,
                       int size, int64_t value, void *unused)
{
    unsigned ov = word(BASE+0x570d), off = address-BASE;
    if (size != 2 || (ov != 0x7b03 && ov != 0x7cdb)) return;
    const char *name;
    unsigned v = (uint16_t)value;
    switch (off) {
    case 0x5220: name = "%TALK"; break;
    case 0x5654: name = "A-POSTU"; break;
    case 0x5c1a: name = "STOP-C"; break;
    case 0x5fbb: name = "TERMINA"; break;
    case 0x62c1: name = "TIRED-T"; break;
    case 0x6453: name = "OK-TALK"; break;
    case 0xd929: if (ov != 0x7b03) return; name = "reply"; break;
    default: return;
    }
    if (off >= 0x62c1) {
        if (R(IP) != 0xc2a) return;
        v |= (unsigned)word(address-2)<<16;
    } else if (word(address) == v) return;
    unsigned now = ((unsigned)word(BASE+0x188)<<16) | word(BASE+0x18a);
    fprintf(stderr,"SF2 %u ms  comm %s=%u time=%u mps=%u origin=%04x:%02x ov=%04x si=%04x posture=%u vessels=%u\n",
            guest.milliseconds,name,v,now,word(BASE+0x53a9),word(BASE+0x64f1),
            ram[BASE+0x64f3],ov,R(SI),off == 0x5654 ? v : word(BASE+0x5654),word(BASE+0x593d));
}

// @INST-C in BEHAV-OV's 1SIMULATE selects the next local actor.
static void actor_read(uc_engine *uc, uc_mem_type type, uint64_t address,
                       int size, int64_t value, void *unused)
{
    if (word(BASE+0x570d) != 0x8aeb || R(CS) != PSP ||
        R(SI) != 0x7528 || word(BASE+R(BP)) != 0xef18) return;
    ReplayLog("actor class=%u x=%u y=%u index=%u local=%u storm=%u hour=%u",
              ram[address],word(BASE+0x65ee),word(BASE+0x65f0),word(BASE+0x6129),
              word(BASE+0x5bc5),word(BASE+0x5c43),word(BASE+0x5ff4));
}

// Observe the original ORBIT-OV call sites and return tokens during timing replays.
static void planet_read(uc_engine *uc, uc_mem_type type, uint64_t address,
                        int size, int64_t value, void *unused)
{
    if (size == 2 && R(CS) == PSP && address == BASE + R(SI) && word(BASE+0x570d) == 0x802d)
        ReplayLog("planet-phase %04x", (unsigned)(address-BASE));
}

static void environment_write(uc_engine *uc, uc_mem_type type, uint64_t address,
                              int size, int64_t value, void *unused)
{
    if (size != 2 || R(CS) != PSP) return;
    unsigned ov = word(BASE+0x570d);
    if (address == BASE+0xdbcc && ov == 0x802d && value >= 0 && value < 48)
        ReplayLog("rotation %u", (unsigned)value);
    if (address == BASE+0x6129 && ov == 0x8aeb && word(BASE+0x5dd4))
        ReplayLog("simulate %u local=%u", (unsigned)(uint16_t)value,word(BASE+0x5bc5));
}

static void state_write(uc_engine *uc, uc_mem_type type, uint64_t address,
                        int size, int64_t value, void *unused)
{
    unsigned v = (uint16_t)value;
    if (size != 2 || word(address) == v) return;
    if (address == BASE+0x570d) {
        int ov = overlay_index(v);
        if (ov < 0) return;
        fprintf(stderr, "SF2 %u ms  Load overlay '%s' (%04x)\n", guest.milliseconds, overlay_name(ov), v);
        ReplayLog("overlay %04x %s", v, overlay_name(ov));
    } else {
        fprintf(stderr, "SF2 %u ms  context %u -> %u  XY=(%d,%d)\n", guest.milliseconds,
                word(address), v, (int16_t)word(BASE+0x5f31), (int16_t)word(BASE+0x5f3c));
        ReplayLog("context %u %u", word(address), v);
    }
}

static void data_probe(uc_engine *uc, uint64_t pc, uint32_t size, void *unused)
{
    unsigned file = word(BASE+0x5613);
    if (file < SDL_arraysize(dir)-1)
        fprintf(stderr, "SF2 %u ms  Load data '%.12s' record %u SI=%04x\n",
                guest.milliseconds, dir[file].name, word(BASE+0x5621), R(SI));
}

static void fail(const char *reason)
{
    fprintf(stderr, "SF2 %s at %04x:%04x SI=%04x AX=%04x BX=%04x CX=%04x DX=%04x\n", reason, R(CS),
            R(IP), R(SI), R(AX), R(BX), R(CX), R(DX));
    diagnostics();
    cpu_status = SF2_ERROR;
    uc_emu_stop(cpu);
}

typedef struct
{
    const char *name;
    unsigned size;
    unsigned char *data;
} File;

enum
{
    PROGRAM,
    DISK_A,
    DISK_B,
    FIRST_ASSET,
    FIRST_SAVE = 19
};
static File files[] = {{"STARFLT2.COM", 54512},
                       {"STAR2A.COM", 256000},
                       {"STAR2B.COM", 362496},
                       {"R2.OVL", 9090},
                       {"ANIM.RAW", 3970},
                       {"CPICS.VGA", 121142},
                       {"ENDPIC.VGA", 32013},
                       {"PORT.RAW", 15853},
                       {"SPLSH.VGA", 32013},
                       {"STARS.VGA", 2799},
                       {"STRPICS.RAW", 220100},
                       {"TRPICS.VGA", 58900},
                       {"CPICS.EGA", 121142},
                       {"ENDBOT.EGA", 16013},
                       {"ENDTOP.EGA", 16013},
                       {"SPLSHBOT.EGA", 16013},
                       {"SPLSHTOP.EGA", 16013},
                       {"STARS.EGA", 2767},
                       {"TRPICS.EGA", 58900},
                       [FIRST_SAVE] = {"LASTSAVE.SVA", 0},
                       {"LASTSAVE.SVB", 0}};

static int load_files(unsigned first, unsigned end, int video)
{
    const char *dirs[] = {"starflt2-in", "starflt2-in/gog", "starflt2-in/exodos",
                          "starflt2-in/tdc"};
    for (unsigned i = first; i < end; i++)
    {
        File *f = &files[i];
        if (strstr(f->name,video == VIDEO_VGA ? ".EGA" : ".VGA")) continue;
        char path[256];
        FILE *fp = NULL;
        for (unsigned j = 0; j < (i < FIRST_ASSET ? 1 : SDL_arraysize(dirs)); j++)
        {
            snprintf(path, sizeof path, "%s/%s", dirs[j], f->name);
            fp = fopen(path, "rb");
            if (fp) break;
        }
        f->data = malloc(f->size);
        if (!fp || !f->data || fread(f->data, 1, f->size, fp) != f->size || fgetc(fp) != EOF || ferror(fp))
        {
            fprintf(stderr, "Missing or wrong size: %s (expected %u bytes in starflt2-in%s)\n",
                    f->name, f->size,
                    i < FIRST_ASSET ? "" : " or its gog, exodos or tdc directory");
            if (fp) fclose(fp);
            return 0;
        }
        ReplayLog("file %s", path);
        fclose(fp);
    }
    return 1;
}

// DOS 8.3 file control blocks. Never use a guest name as a host path.
static void parse_name(void)
{
    unsigned p = R(DS) * 16 + R(SI), dest = R(ES) * 16 + R(DI);
    unsigned start = p;
    while (p - start < 128 && ram[p] == ' ')
        p++;
    ram[dest] = 0;
    if (ram[p + 1] == ':')
    {
        ram[dest] = toupper(ram[p]) - 'A' + 1;
        p += 2;
    }
    memset(ram + dest + 1, ' ', 11);
    for (int i = 1; i <= 11 && p - start < 144 && ram[p] > ' '; p++)
    {
        if (ram[p] == '.')
            i = 9;
        else
            ram[dest + i++] = toupper(ram[p]);
    }
    W(SI, p - R(DS) * 16);
    W(AL, 0);
}

static File *lookup(unsigned fcb)
{
    char name[13];
    int n = 0;
    for (int i = 1; i <= 11; i++)
    {
        if (ram[fcb + i] == ' ') continue;
        if (i == 9) name[n++] = '.';
        name[n++] = toupper(ram[fcb + i]);
    }
    name[n] = 0;
    for (unsigned i = 0; i < SDL_arraysize(files); i++)
        if (!strcmp(name, files[i].name)) return files + i;

    return NULL;
}

// Only the subset used by the supplied drivers. File requests outside
// the fixed table cannot read or write host paths.
static int copying, copied_a;
static void dos(void)
{
    unsigned f = 16 * R(DS) + R(DX), op = R(AH);
    W(EFLAGS, R(EFLAGS) & ~1u);
    switch (op)
    {
    case 0:
    case 0x4c:
        fprintf(stderr, "SF2 %u ms  DOS exit INT 21h AH=%02x status=%u\n",
                guest.milliseconds, op, op == 0x4c ? R(AL) : 0);
        cpu_status = SF2_EXIT;
        uc_emu_stop(cpu);
        return;
    case 0x0d:
        return;
    case 0x19:
        W(AL, 2);
        return;
    case 0x1a:
        dta = f;
        return;
    case 0x29:
        parse_name();
        return;
    case 0x25:
        store(4 * R(AL), R(DX));
        store(4 * R(AL) + 2, R(DS));
        return;
    case 0x35:
        W(BX, word(4 * R(AL)));
        W(ES, word(4 * R(AL) + 2));
        return;
    case 0x36:
        W(AX, 8);
        W(BX, 1024);
        W(CX, 512);
        W(DX, 2048);
        return;
    case 0x30:
        W(AX, 5);
        return;
    case 0x4b:
    { // Load a binary overlay at the requested segment
        unsigned segment = word(R(ES) * 16 + R(BX));
        if (trace) fprintf(stderr, "overlay %.12s at %04x\n", ram + f, segment);
        for (unsigned i = FIRST_ASSET; i < FIRST_SAVE && R(AL) == 3; i++)
        {
            File *file = files + i;
            if (file->data && !strncasecmp((char *)ram + f, file->name, strlen(file->name) + 1))
            {
                if (!strcmp(file->name, "PORT.RAW")) saw_port = 1;
                ReplayLog("load %s %04x", file->name, segment);
                check(uc_mem_write(cpu, 16 * segment, file->data, file->size));
                return;
            }
        }
        W(AX, 2);
        W(EFLAGS, R(EFLAGS) | 1);
        return;
    }
    case 0x4a:
        if (R(BX) > 0xa000 - PSP)
        {
            W(BX, 0xa000 - PSP);
            W(AX, 8);
            W(EFLAGS, R(EFLAGS) | 1);
        }
        return;
    case 0x0f:
    case 0x16:
    {
        File *file = lookup(f);
        if (trace && file) fprintf(stderr, "open %s\n", file->name);
        if (op == 0x16 && file && file >= files + FIRST_SAVE)
        {
            copying = (int)(file - files);
            if (copying == FIRST_SAVE) copied_a = 0;
            unsigned capacity = files[DISK_A + (file - files - FIRST_SAVE)].size;
            if (!file->data) file->data = calloc(1, capacity);
            file->size = 0;
        }
        else if (op == 0x16)
            file = NULL;
        if (!file || !file->data)
        {
            W(AL, 255);
            return;
        }
        ram[f] = 3;
        store(f + 12, 0);
        store(f + 14, 128);
        store(f + 16, file->size);
        store(f + 18, file->size >> 16);
        ram[f + 32] = 0;
        W(AL, 0);
        return;
    }
    case 0x10:
        // MODGAME copies A, then B. Accept only newly created, complete
        // archives matching this save, before live play changes the disks.
        if (copying && lookup(f) == files + copying) {
            File *saved = files + copying;
            File *working = files + DISK_A + (copying - FIRST_SAVE);
            if (saved->size != working->size || memcmp(saved->data,working->data,saved->size)) {
                fail("incomplete LASTSAVE copy");
                return;
            }
            if (copying == FIRST_SAVE) copied_a = 1;
            else {
                File *a = files + FIRST_SAVE;
                if (!copied_a || !a->data || a->size != SAVE_A ||
                    memcmp(a->data,files[DISK_A].data,SAVE_A) || !SavePublish(a->data,saved->data)) {
                    fail("LASTSAVE publication failed");
                    return;
                }
                copied_a = 0;
            }
            copying = 0;
        }
        W(AL, 0);
        return;
    case 0x13:
    {
        File *file = lookup(f);
        if (!file || file < files + FIRST_SAVE || !file->data)
        {
            W(AL, 255);
            return;
        }
        free(file->data);
        file->data = NULL;
        file->size = 0;
        W(AL, 0);
        return;
    }
    case 0x11:
    {
        File *file = lookup(f);
        W(AL, file && file->data ? 0 : 255);
        return;
    }
    // Sequential, random and random block transfers use the current DTA.
    case 0x14:
    case 0x15:
    case 0x21:
    case 0x22:
    case 0x27:
    {
        File *file = lookup(f);
        unsigned len = word(f + 14), count = op == 0x27 ? R(CX) : 1;
        unsigned index =
            op < 0x20 ? word(f + 12) * 128 + ram[f + 32] : word(f + 33) + (ram[f + 35] << 16);
        if (!file || !file->data || !len || index > 362496 / len || count > (RAM_SIZE - dta) / len)
        {
            W(AL, 1);
            return;
        }
        unsigned pos = index * len, size = len * count, result = 0;
        if (op == 0x15 || op == 0x22)
        {
            unsigned limit = file >= files + FIRST_SAVE
                                 ? files[DISK_A + (file - files - FIRST_SAVE)].size
                                 : file->size;
            if ((file != files + DISK_A && file != files + DISK_B && file < files + FIRST_SAVE) ||
                pos > limit || size > limit - pos)
            {
                W(AL, 1);
                return;
            }
            TraceDiskWrite(file->name, pos, size, pos + size > file->size ? NULL : file->data + pos,
                           ram + dta);
            if (comm_trace && file == files + DISK_B) {
                // The two parts of the Gorzek upgrade flush separately.
                const unsigned offsets[] = {196097,187296}, lengths[] = {1,24};
                for (unsigned i = 0; i < 2; i++) {
                    unsigned at = offsets[i], n = lengths[i];
                    if (pos <= at && pos + size >= at+n &&
                        memcmp(file->data+at,ram+dta+(at-pos),n))
                        fprintf(stderr,"SF2 %u ms  comm %s changed on STAR2B.COM at %u\n",
                                guest.milliseconds,i ? "artifact 54" : "weapon button",at);
                }
            }
            memcpy(file->data + pos, ram + dta, size);
            if (pos + size > file->size) file->size = pos + size;
        }
        else
        {
            unsigned avail = pos < file->size ? file->size - pos : 0;
            if (avail < size)
            {
                count = (avail + len - 1) / len;
                size = count * len;
                result = avail % len ? 3 : 1;
                memset(ram + dta, 0, size);
            }
            if (size) check(uc_mem_write(cpu, dta, file->data + pos, avail < size ? avail : size));
        }
        index += count;
        store(f + 12, index / 128);
        ram[f + 32] = index % 128;
        if (op == 0x27)
        {
            store(f + 33, index);
            ram[f + 35] = index >> 16;
            W(CX, count);
        }
        W(AL, result);
        return;
    }
    default:
        fail("unhandled DOS service");
    }
}

// Build the real-mode interrupt frame consumed by the guest IRET.
static void vector(unsigned n)
{
    unsigned sp = R(SP), ss = R(SS) * 16, flags = R(EFLAGS);
    store(ss + (Uint16)(sp - 2), flags);
    store(ss + (Uint16)(sp - 4), R(CS));
    store(ss + (Uint16)(sp - 6), R(IP));
    W(SP, sp - 6);
    W(EFLAGS, flags & ~0x300);
    W(CS, word(4 * n + 2));
    W(IP, word(4 * n));
}

// Unicorn can escalate a second divide exception into a double fault.
// Check the resident and overlay DIV/IDIV instructions before execution.
// Successful divisions still run on the guest CPU. The 8086 saves the IP
// after DIV for INT 0, which SET0/ detects to select its IRET routine.
static int awaiting_umod;
static void division(uc_engine *uc, uint64_t pc, uint32_t size, void *unused)
{
    if (R(CS) != PSP) return;
    unsigned op = word(pc);
    // The same overlay addresses can hold unrelated instructions.
    if (op == 0xf3f7) { // DIV BX, including the deliberate SET0/ probe
        if (R(DX) < R(BX)) return;
    } else if (op == 0xf1f7) { // DIV CX
        if (R(DX) < R(CX)) return;
    } else if (op == 0xf1f6) { // DIV CL
        if (R(AH) < R(CL)) return;
    } else if (op == 0x36f7 && word(pc+2) == 0xe35e) {
        if (R(DX) < word(R(DS)*16+0xe35e)) return;
    } else if (op == 0xfbf7 || op == 0xf9f7 || op == 0xfaf6) {
        int byte = op == 0xfaf6;
        int divisor = byte ? (int8_t)R(DL) : (int16_t)(op == 0xfbf7 ? R(BX) : R(CX));
        int64_t dividend = byte ? (int16_t)R(AX) : (int32_t)((R(DX)<<16) | R(AX));
        int limit = byte ? 128 : 32768;
        if (divisor && dividend/divisor >= -limit && dividend/divisor < limit) return;
    } else return;

    if (word(2) != PSP || word(0) != (pc == BASE+0x1ce ? 0x1d1 : 0x1c7)) {
        fail("unexpected divide vector");
        return;
    }
    if (pc != BASE+0x1ce) {
        fprintf(stderr, "SF2 %u ms  Handling INT 00 at %04x:%04x SI=%04x -> guest %04x:%04x\n",
                guest.milliseconds, PSP, R(IP), R(SI), word(2), word(0));
        ReplayLog("divide ip=%04x si=%04x ax=%04x bx=%04x dx=%04x",R(IP),R(SI),R(AX),R(BX),R(DX));
        if (trace) diagnostics();
        if (replaying && pc == BASE+0x11f0) awaiting_umod = 1;
    }
    W(IP, R(IP)+size);
    vector(0);
}

// Check the actual result after the guest IRET and before U/MOD pushes it.
static void umod_return(uc_engine *uc, uint64_t pc, uint32_t size, void *unused)
{
    if (!awaiting_umod) return;
    awaiting_umod = 0;
    ReplayLog("divide-return ax=%04x dx=%04x", R(AX), R(DX));
}

static void install_divisions(void)
{
    static const unsigned offsets[] = {
        0x1ce, 0xf51, 0xf65, 0x11f0, 0x7144, 0x7164, 0x716d, 0x75f7,
        0x92e4, 0x92fd, 0xde5c, 0xe194, 0xe1a5, 0xe6b1
    };
    uc_hook hook;
    for (unsigned i = 0; i < SDL_arraysize(offsets); i++) {
        unsigned pc = BASE+offsets[i];
        check(uc_hook_add(cpu, &hook, UC_HOOK_CODE, division, NULL, pc, pc));
    }
}

// INT 10h/AH=06. SCROLLUP writes directly to the 80x25 text page
// between calls, so move both the characters and their attributes.
static void scroll_text(void)
{
    unsigned top = R(CH), left = R(CL), bottom = R(DH), right = R(DL);
    unsigned lines = R(AL), attr = R(BH);
    if (top > bottom || left > right || bottom >= 25 || right >= 80) return;
    unsigned width = right - left + 1;
    for (unsigned y = top; y <= bottom; y++)
    {
        unsigned dst = 0xb8000 + 2 * (80 * y + left);
        if (lines && y + lines <= bottom)
            memcpy(ram + dst, ram + dst + 160 * lines, 2 * width);
        else
            for (unsigned x = 0; x < width; x++)
                store(dst + 2 * x, (attr << 8) | ' ');
    }
}

// R2 uses word OUTs to the sequencer and graphics controller. Each
// aperture read loads all four latches, even on a single-plane read.
static struct {
    unsigned char plane[4][65536], latch[4], gc[9], mask;
} ega;
static unsigned char cga[4];

static void ega_access(uc_engine *uc, uc_mem_type type, uint64_t address,
                       int size, int64_t value, void *unused)
{
    if (mode != 0x0d) return;
    for (int i = 0; i < size && address+i < 0xb0000; i++) {
        unsigned offset = address+i-0xa0000;
        if (type == UC_MEM_READ) {
            for (int p = 0; p < 4; p++) ega.latch[p] = ega.plane[p][offset];
            ram[address+i] = ega.latch[ega.gc[4]&3];
            continue;
        }
        unsigned byte = (uint64_t)value >> (8*i) & 255;
        unsigned op = ega.gc[5]&3, bits = ega.gc[8];
        for (int p = 0; p < 4; p++) {
            if (!(ega.mask & (1<<p))) continue;
            unsigned old = ega.latch[p], data = byte;
            if (op == 1) { ega.plane[p][offset] = old; continue; }
            if (op == 2) data = byte & (1<<p) ? 255 : 0;
            else if (ega.gc[1] & (1<<p)) data = ega.gc[0] & (1<<p) ? 255 : 0;
            switch (ega.gc[3]&24) {
            case 8: data &= old; break;
            case 16: data |= old; break;
            case 24: data ^= old; break;
            }
            ega.plane[p][offset] = (data & bits) | (old & ~bits);
        }
    }
}

static void interrupt(uc_engine *uc, uint32_t n, void *unused)
{
    switch (n)
    {
    case 0x10:
        switch (R(AH))
        {
        case 0:
            mode = R(AL) & 127;
            if (trace) fprintf(stderr, "mode %x\n", mode);
            ram[0x449] = mode;
            GraphicsMode(mode != 3);
            if (mode == 0x0d) {
                memset(&ega,0,sizeof ega);
                ega.mask = 15;
                ega.gc[8] = 255;
            }
            if (mode == 4 || mode == 5) {
                memset(ram+0xb8000,0,16384);
                cga[0]=0; cga[1]=3; cga[2]=mode == 5 ? 4 : 5; cga[3]=7;
            }
            memset(ram + 0xa0000, 0, 64000);
            return;
        case 0xb:
            if (!R(BH)) {
                cga[0] = R(BL)&15;
                for (unsigned i=1; i<4; i++)
                    cga[i] = (cga[i]&7) | ((R(BL)&16)>>1);
            } else if (mode == 4) {
                for (unsigned i=1; i<4; i++)
                    cga[i] = (cga[i]&8) | (2*i + (R(BL)&1));
            }
            return;
        case 0xf:
            W(AX, (mode != 3 ? 0x2800 : 0x5000) | mode);
            W(BH, 0);
            return;
        case 0x1a:
            W(AL, 0x1a);
            W(BX, 8);
            return;
        case 0x10:
            if (R(AL) == 0x12 && R(BX) + R(CX) <= 256)
                memcpy(palette + 3 * R(BX), ram + 16 * R(ES) + R(DX), 3 * R(CX));
            return;
        case 6:
            if (mode == 3) scroll_text();
            return;
        case 2:
        case 3:
        case 0xe:
            return;
        default:
            fail("unhandled video service");
        }
        break;
    case 0x11:
        W(AX, 0xd426);
        return;
    case 0x12:
        W(AX, 640);
        return;
    case 0x16:
        if (R(AH) == 2)
        {
            W(AL, 0);
            return;
        }
        {
            trace_game_over();
            int peek = R(AH) & 1;
            unsigned code = key;
            if (!code)
            {
                unsigned live = GraphicsReadKey(peek);
                code = live > 255 ? (live - 256) << 8 : live;
            }
            if (!code)
            {
                W(EFLAGS, R(EFLAGS) | 64);
                return;
            }
            W(AX, code);
            W(EFLAGS, R(EFLAGS) & ~64u);
            if (!peek)
            {
                if (replaying && getenv("SF_VGA_TRACE") && mode == 0x0d)
                    for (int p=0; p<4; p++) ReplayLog("ega-before-key %08x",ReplayHash(ega.plane[p],8000));
                if (replaying && getenv("SF_VGA_TRACE") && (mode == 4 || mode == 5))
                    ReplayLog("cga-before-key %08x",ReplayHash(ram+0xb8000,16384));
                if (replaying && mode == 0x13 && getenv("SF_VGA_TRACE")) {
                    ReplayLog("vga-before-key %08x", ReplayHash(ram+0xa0000, 64000));
                    ReplayLog("panel %04x button=%u", word(BASE+0x5e32), word(BASE+0x5d3d));
                }
                ReplayLog("consume %u", code > 255 ? 256 + (code >> 8) : code);
                key = 0;
            }
        }
        return;
    case 0x20:
        fprintf(stderr, "SF2 %u ms  DOS exit INT 20h\n", guest.milliseconds);
        cpu_status = SF2_EXIT;
        uc_emu_stop(cpu);
        return;
    case 0x21:
        dos();
        return;
    case 0x63:
        vector(n);
        return; // The loaded R2.OVL driver
    default:
        fprintf(stderr, "INT %02x\n", n);
        fail("unhandled interrupt");
    }
}

// Approximate VGA retrace, timer channels 0 and 2, and speaker gating.
static unsigned retrace, gate, pitch, phase, dac;
static uint16_t latched;
static uint32_t port_in(uc_engine *uc, uint32_t port, int size, void *unused)
{
    // Bit 3 follows vertical retrace. Horizontal display enable is approximate.
    if (port == 0x3da) return (RetraceEdge(guest.milliseconds) ? 8 : 0) | (++retrace & 1);
    if (port == 0x61) return gate;
    if (port == 0x40)
    {
        return (latched >> ((phase++ & 1) * 8)) & 255;
    }
    return 0;
}

static void port_out(uc_engine *uc, uint32_t port, int size, uint32_t val, void *unused)
{
    static int high;
    if (mode == 0x0d && (port == 0x3ce || port == 0x3c4) && size == 2) {
        unsigned reg = val & 255;
        if (port == 0x3ce && reg < sizeof ega.gc) ega.gc[reg] = val >> 8;
        if (port == 0x3c4 && reg == 2) ega.mask = (val >> 8) & 15;
        return;
    }
    switch (port)
    {
    case 0x3c8:
        dac = (val & 255) * 3;
        break;
    case 0x3c9:
        palette[dac++ % 768] = val & 63;
        break;
    case 0x43:
        if ((val & 0xf0) == 0) latched = PitCounter(&guest.pit);
        phase = 0;
        if ((val & 192) == 128) high = 0;
        break;
    case 0x42:
        if (high)
            SpeakerTone(pitch | (val << 8));
        else
            pitch = val;
        high = !high;
        break;
    case 0x61:
        gate = val;
        SpeakerEnable((gate & 3) == 3);
        break;
    }
}

// BLT calls the installed graphics driver. Sample before the far call.
static void blt_probe(uc_engine *uc, uint64_t pc, uint32_t size, void *unused)
{
    if (R(DS) == PSP) ReplayWalker(ram + BASE, PSP);
}

static void resume_probe(uc_engine *uc, uint64_t pc, uint32_t size, void *unused)
{
    if (R(CS) == PSP && word(BASE+0x570d) == 0x3c64) {
        resumed = 1;
        ReplayLog("resume si=%04x bp=%04x",R(SI),R(BP));
    }
}

static void benchmark_probe(uc_engine *uc, uint64_t pc, uint32_t size, void *unused)
{
    if (R(SI) == 0xf00b && word(BASE + R(SP) + 2) == 7150)
        ReplayLog("benchmark %u", word(BASE + R(SP)));
}

Sf2Status Sf2RunInstructions(unsigned budget)
{
    unsigned pc = 16 * R(CS) + R(IP);
    uc_err err = uc_emu_start(cpu, pc, RAM_SIZE, 0, budget);
    if (err) fail(uc_strerror(err));
    return cpu_status;
}

int Sf2TryTimerTick(void)
{
    if (!(R(EFLAGS) & 512)) return 0;
    // The default BIOS handler is a no-op. A guest hook runs via IRET.
    if (word(0x72) != 0xf000) vector(0x1c);
    return 1;
}

int main(int argc, char **argv)
{
    SaveOptions opts;
    if (!SaveArguments(&opts,2,argc,argv) || !SessionPrepare(&opts) || (opts.script && !ReplayOpen(opts.script))) return 2;
    int smoke = opts.smoke;
    trace = getenv("SF_TRACE") != NULL;
    int success = 0, video = 0;
    if (!load_files(PROGRAM,FIRST_ASSET,opts.video)) goto cleanup;
    if (!SaveMount(&opts,files[PROGRAM].data,files[DISK_A].data,files[DISK_B].data)) goto cleanup;
    if (opts.list) { success = 1; goto cleanup; }
    // R2 reverts to the saved driver during (RESTORE). Select matching
    // assets before opening the window, even on a default launch.
    const unsigned char *a = files[DISK_A].data;
    if (a[4088] == 1) {
        const unsigned offset = 76800 + 0x59fe - 0x3a48; // saved DS MONITOR
        unsigned saved = a[offset] | a[offset+1]<<8;
        if (saved == 3) opts.video = VIDEO_CGA;
        else if (saved == 5) opts.video = VIDEO_EGA;
        else if (saved == 6) opts.video = VIDEO_VGA;
    }
    const char *driver = opts.video == VIDEO_EGA ? "EGA" : opts.video == VIDEO_CGA ? "CGA" : "VGA";
    fprintf(stderr,"SF2 %s driver%s\n",driver,a[4088] == 1 ? " (resumed game)" : "");
    ReplayLog("profile sf2 %s ram=%u step_ms=1 instructions=%u", driver, RAM_SIZE, SF2_INSTRUCTIONS_PER_MS);
    if (!load_files(FIRST_ASSET,FIRST_SAVE,opts.video)) goto cleanup;
    video = GraphicsInit();
    if (!video) goto cleanup;
    uc_err err = uc_open(UC_ARCH_X86, UC_MODE_16, &cpu);
    if (err != UC_ERR_OK) {
        fprintf(stderr,"SF2 CPU initialization failed: %s\n",uc_strerror(err));
        goto cleanup;
    }
    ram = calloc(1,RAM_SIZE);
    if (!ram) { fprintf(stderr,"Cannot allocate SF2 guest RAM\n"); goto cleanup; }
    err = uc_mem_map_ptr(cpu,0,RAM_SIZE,UC_PROT_ALL,ram);
    if (err != UC_ERR_OK) {
        fprintf(stderr,"SF2 memory initialization failed: %s\n",uc_strerror(err));
        goto cleanup;
    }
    if (!smoke && !replaying) SaveAttachWindow(GraphicsWindow());
    if (!smoke && !opts.playback) SpeakerInit(256);
    uc_hook hook;
    if (opts.video == VIDEO_EGA)
        check(uc_hook_add(cpu,&hook,UC_HOOK_MEM_READ | UC_HOOK_MEM_WRITE,ega_access,NULL,0xa0000,0xaffff));
    install_divisions();
    if (replaying && (!opts.temporary || files[DISK_A].data[4088] == 1))
        check(uc_hook_add(cpu, &hook, UC_HOOK_CODE, resume_probe, NULL, BASE+0xec73, BASE+0xec73));
    if (replaying)
        check(uc_hook_add(cpu, &hook, UC_HOOK_CODE, umod_return, NULL, BASE+0x11f2, BASE+0x11f2));
    check(uc_hook_add(cpu, &hook, UC_HOOK_MEM_WRITE, state_write, NULL, BASE+0x570d, BASE+0x570d));
    check(uc_hook_add(cpu, &hook, UC_HOOK_MEM_WRITE, state_write, NULL, BASE+0x5c2c, BASE+0x5c2c));
    comm_trace = getenv("SF_COMM_TRACE") != NULL;
    if (comm_trace) {
        const unsigned fields[] = {0x5220,0x5654,0x5c1a,0x5fbb,0x62c1,0x6453,0xd929};
        for (unsigned i = 0; i < sizeof(fields)/sizeof(*fields); i++)
            check(uc_hook_add(cpu,&hook,UC_HOOK_MEM_WRITE,comm_write,NULL,
                              BASE+fields[i],BASE+fields[i]));
    }
    if (trace)
        check(uc_hook_add(cpu, &hook, UC_HOOK_CODE, data_probe, NULL,
                          BASE+CODELOADDATA, BASE+CODELOADDATA));
    if (replaying) {
        if (getenv("SF_PLANET_TRACE")) {
            const unsigned sites[] = {0xf0db,0xf133,0xf164,0xf166,0xf2ab,0xf2ad,0xf2af,0xf2b1};
            for (size_t i = 0; i < SDL_arraysize(sites); i++)
                check(uc_hook_add(cpu,&hook,UC_HOOK_MEM_READ,planet_read,NULL,
                                  BASE+sites[i],BASE+sites[i]));
        }
        if (getenv("SF_SURFACE_TRACE"))
            check(uc_hook_add(cpu,&hook,UC_HOOK_MEM_READ,actor_read,NULL,BASE+0x65ea,BASE+0x65ea));
        check(uc_hook_add(cpu,&hook,UC_HOOK_MEM_WRITE,environment_write,NULL,BASE+0xdbcc,BASE+0xdbcc));
        check(uc_hook_add(cpu,&hook,UC_HOOK_MEM_WRITE,environment_write,NULL,BASE+0x6129,BASE+0x6129));
    }
    if (replaying)
        check(uc_hook_add(cpu, &hook, UC_HOOK_CODE, blt_probe, NULL, BASE + 0x8bbf, BASE + 0x8bbf));
    if (replaying)
        check(uc_hook_add(cpu, &hook, UC_HOOK_CODE, benchmark_probe, NULL, BASE + 0xf4e, BASE + 0xf4e));
    check(uc_hook_add(cpu, &hook, UC_HOOK_INTR, interrupt, NULL, 1, 0));
    check(uc_hook_add(cpu, &hook, UC_HOOK_INSN, port_in, NULL, 1, 0, UC_X86_INS_IN));
    check(uc_hook_add(cpu, &hook, UC_HOOK_INSN, port_out, NULL, 1, 0, UC_X86_INS_OUT));
    memcpy(ram + BASE + 256, files[PROGRAM].data, files[PROGRAM].size);
    store(BASE, 0x20cd);
    store(BASE + 2, 0xa000);
    snprintf((char *)ram + BASE + 128,7,"\004 %s\r",driver);
    store(0x413, 640);
    store(0x44a, 80);
    ram[0x449] = 3;
    store(0x1c * 4 + 2, 0xf000);
    ram[0xf0000] = 0xcf;
    W(CS, PSP);
    W(DS, PSP);
    W(SS, PSP);
    W(ES, PSP);
    W(IP, 256);
    W(SP, 0xfffe);
    if (!SessionBegin(&opts,files[DISK_A].data,files[DISK_B].data)) goto cleanup;
    unsigned start = SDL_GetTicks();
    int logged_text = 0;
    while (guest.status == SF2_RUNNING)
    {
        if (replaying) replay_ms = guest.milliseconds;
        if (guest.milliseconds && !smoke) SpeakerMillisecond();
        if (replaying)
        {
            if (guest.milliseconds >= replay_limit) break;
            GraphicsReplayInput(guest.milliseconds);
            if (!key)
            {
                unsigned code = ReplayKey();
                key = code > 255 ? (code - 256) << 8 : code;
            }
            if (guest.milliseconds % 250 == 0)
                ReplayCheckpoint(16 * R(CS) + R(IP), R(SI), R(SP), ram + BASE, GraphicsFingerprint());
        }
        else if (!smoke && !SessionPoll(guest.milliseconds,ram+BASE)) break;
        if (smoke && guest.milliseconds && guest.milliseconds % 500 == 0)
        {
            // Send exactly two intro keys. Repeating Space can activate a port door.
            if (guest.milliseconds == 5000 || guest.milliseconds == 6000)
                key = 32;
            else if (guest.milliseconds > 6000 && guest.milliseconds < 18000)
                key = 0x4d00;
            else if (guest.milliseconds == 18000)
                key = 27;
            else if (guest.milliseconds == 21000)
                key = '2';
            else if (guest.milliseconds > 23000)
                key = 32;
        }
        if (smoke && guest.milliseconds >= 30000) break;
        if (smoke && getenv("SF_FRAMES") && guest.milliseconds % 3000 == 0)
        {
            char path[128];
            snprintf(path, sizeof path, "build/sf2-%u.bmp", guest.milliseconds);
            GraphicsSnapshot(path);
        }
        if (Sf2StepMillisecond(&guest) != SF2_RUNNING) break;
        if (replaying && !logged_text && mode == 0x13)
        {
            // Capture the last three rows left by startup for the replay test.
            for (unsigned row = 22; row < 25; row++)
            {
                char line[81] = {0};
                for (unsigned x = 0; x < 80; x++)
                    line[x] = ram[0xb8000 + 2 * (80 * row + x)];
                ReplayLog("startup-row %u %.80s", row, line);
            }
            logged_text = 1;
        }
        if (guest.milliseconds % 20 == 0)
            GraphicsVGA(mode == 0x0d ? (const unsigned char *)ega.plane :
                        ram + (mode == 0x13 ? 0xa0000 : 0xb8000),
                        mode == 4 || mode == 5 ? cga : palette, mode);
        if (trace && guest.milliseconds % 1000 == 0)
            fprintf(stderr, "%u %04x:%04x SI=%04x SP=%04x\n", guest.milliseconds, R(CS), R(IP), R(SI),
                    R(SP));
        if (!smoke && !replaying && !opts.playback) {
            unsigned now = SDL_GetTicks();
            int wait = (int)(guest.milliseconds - (now - start));
            if (wait > 0) SDL_Delay(wait);
            // A paused host or a save error dialog must not fast-forward play.
            if (wait < -100) start = now - guest.milliseconds;
        }
    }
    int done = guest.status == SF2_EXIT;
    success = guest.status != SF2_ERROR;
    if (smoke || replaying)
    {
        // A cold-loaded bridge never loads the PORT.RAW starport picture.
        success = done && (saw_port || resumed) && files[DISK_A].data[4088] == 1;
        for (int i = 0; i < 2; i++)
        {
            File *disk = files + DISK_A + i, *save = files + FIRST_SAVE + i;
            if (replaying)
                ReplayLog("archive %s %u %08x", save->name, save->size, ReplayHash(save->data, save->size));
            if (save->size != disk->size || memcmp(disk->data, save->data, disk->size)) success = 0;
        }
        // MODGAME stores the selected digit in OPTIO. Option 7 and
        // combat death can leave a previous Save & Resume archive intact
        // while the working files have advanced. Neither requests a save.
        int quit = word(BASE+0x570d) == 0x3c64 && word(BASE+0xf219) == 7;
        if (replaying)
        {
            ReplayCheckpoint(16 * R(CS) + R(IP), R(SI), R(SP), ram + BASE, GraphicsFingerprint());
            if (done && (quit || game_over)) {
                success = !copying && !copied_a;
                ReplayLog("stop %s", !success ? "incomplete" : game_over ? "game-over" : "exit");
            } else {
                ReplayLog("stop %s", success ? "saved" : done ? "incomplete" :
                          guest.status == SF2_ERROR ? "error" : "timeout");
            }
        }
        fprintf(stderr, "SF2 %s check %s\n", replaying ? "replay" : "Save & Quit",
                success ? "passed" : "failed");
    }
    success = SessionFinish(success,ram+BASE);
cleanup:
    SaveClose();
    if (cpu) uc_close(cpu);
    free(ram);
    for (unsigned i = 0; i < SDL_arraysize(files); i++)
        free(files[i].data);
    if (video) GraphicsQuit();
    return success ? 0 : 1;
}
