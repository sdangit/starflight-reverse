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
#include "disk_trace.h"
#include <strings.h>

enum
{
    PSP = 0x193,
    BASE = PSP * 16,
    RAM_SIZE = 0x200000
};
static uc_engine *cpu;
static unsigned char *ram;
static int trace, done, mode = 3, saw_port;
static unsigned dta = BASE + 0x80, key, milliseconds;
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

static void fail(const char *reason)
{
    fprintf(stderr, "SF2 %s at %04x:%04x SI=%04x AX=%04x BX=%04x CX=%04x DX=%04x\n", reason, R(CS),
            R(IP), R(SI), R(AX), R(BX), R(CX), R(DX));
    exit(1);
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
    FIRST_SAVE = 12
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
                       [FIRST_SAVE] = {"LASTSAVE.SVA", 0},
                       {"LASTSAVE.SVB", 0}};

static void load_files(void)
{
    const char *dirs[] = {"starflt2-in", "starflt2-in/gog", "starflt2-in/exodos",
                          "starflt2-in/tdc"};
    for (unsigned i = 0; files[i].size; i++)
    {
        File *f = &files[i];
        char path[256];
        FILE *fp = NULL;
        for (unsigned j = 0; j < (i < FIRST_ASSET ? 1 : SDL_arraysize(dirs)); j++)
        {
            snprintf(path, sizeof path, "%s/%s", dirs[j], f->name);
            fp = fopen(path, "rb");
            if (fp) break;
        }
        f->data = malloc(f->size);
        if (!fp || !f->data || fread(f->data, 1, f->size, fp) != f->size || fgetc(fp) != EOF)
        {
            fprintf(stderr, "Missing or wrong size: %s (expected %u bytes in starflt2-in%s)\n",
                    f->name, f->size,
                    i < FIRST_ASSET ? "" : " or its gog, exodos or tdc directory");
            exit(1);
        }
        fclose(fp);
    }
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

// Only the subset used by the supplied VGA build. File requests outside
// the fixed table cannot read or write host paths.
static void dos(void)
{
    unsigned f = 16 * R(DS) + R(DX), op = R(AH);
    W(EFLAGS, R(EFLAGS) & ~1u);
    switch (op)
    {
    case 0:
    case 0x4c:
        done = 1;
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
            if (!strncasecmp((char *)ram + f, file->name, strlen(file->name) + 1))
            {
                if (!strcmp(file->name, "PORT.RAW")) saw_port = 1;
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

// SET0/ intentionally divides by zero each time it installs the vectors.
// Model the 8086 return address and run the guest handler. Repeated fault
// injection through Unicorn's exception path would cause a double fault.
static void divide_probe(uc_engine *uc, uint64_t pc, uint32_t size, void *unused)
{
    W(IP, 0x1d0);
    vector(0);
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
            GraphicsMode(mode == 0x13);
            memset(ram + 0xa0000, 0, 64000);
            return;
        case 0xf:
            W(AX, (mode == 0x13 ? 0x2800 : 0x5000) | mode);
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
        case 2:
        case 3:
        case 6:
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
        if (key)
        {
            int peek = R(AH) & 1;
            W(AX, key);
            W(EFLAGS, R(EFLAGS) & ~64u);
            if (!peek) key = 0;
        }
        else
            W(EFLAGS, R(EFLAGS) | 64);
        return;
    case 0x20:
        done = 1;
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
static uint32_t port_in(uc_engine *uc, uint32_t port, int size, void *unused)
{
    if (port == 0x3da) return (++retrace & 1) ? 9 : 0;
    if (port == 0x61) return gate;
    if (port == 0x40)
    {
        unsigned count = -(unsigned)((uint64_t)milliseconds * 1193182 / 1000);
        return (count >> ((phase++ & 1) * 8)) & 255;
    }
    return 0;
}

static void port_out(uc_engine *uc, uint32_t port, int size, uint32_t val, void *unused)
{
    static int high;
    switch (port)
    {
    case 0x3c8:
        dac = (val & 255) * 3;
        break;
    case 0x3c9:
        palette[dac++ % 768] = val & 63;
        break;
    case 0x43:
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

static void events(void)
{
    SDL_Event e;
    while (SDL_PollEvent(&e))
    {
        if (e.type == SDL_QUIT) done = 1;
        if (e.type != SDL_KEYDOWN || key) continue;
        int sym = e.key.keysym.sym;
        switch (sym)
        {
        case SDLK_RIGHT:
            key = 0x4d00;
            break;
        case SDLK_LEFT:
            key = 0x4b00;
            break;
        case SDLK_UP:
            key = 0x4800;
            break;
        case SDLK_DOWN:
            key = 0x5000;
            break;
        case SDLK_KP_ENTER:
            key = 13;
            break;
        default:
            if (sym >= SDLK_F1 && sym <= SDLK_F10)
                key = (59 + sym - SDLK_F1) << 8;
            else if (sym > 0 && sym < 128)
            {
                key = sym;
                if ((e.key.keysym.mod & KMOD_SHIFT) && isalpha(sym)) key = toupper(sym);
                if ((e.key.keysym.mod & KMOD_CTRL) && isalpha(sym)) key = sym & 31;
            }
        }
    }
}

int main(int argc, char **argv)
{
    int smoke = argc == 2 && !strcmp(argv[1], "--smoke");
    if (argc > 1 && !smoke)
    {
        fprintf(stderr, "Usage: %s [--smoke]\n", argv[0]);
        return 2;
    }
    fprintf(stderr,
            "Starflight 2 SDL reference: all changes including LASTSAVE are in RAM only.\n");
    trace = getenv("SF_TRACE") != NULL;
    load_files();
    GraphicsInit();
    SpeakerInit();
    check(uc_open(UC_ARCH_X86, UC_MODE_16, &cpu));
    ram = calloc(1, RAM_SIZE);
    if (!ram) return 1;
    check(uc_mem_map_ptr(cpu, 0, RAM_SIZE, UC_PROT_ALL, ram));
    uc_hook hook;
    check(uc_hook_add(cpu, &hook, UC_HOOK_CODE, divide_probe, NULL, BASE + 0x1ce, BASE + 0x1ce));
    check(uc_hook_add(cpu, &hook, UC_HOOK_INTR, interrupt, NULL, 1, 0));
    check(uc_hook_add(cpu, &hook, UC_HOOK_INSN, port_in, NULL, 1, 0, UC_X86_INS_IN));
    check(uc_hook_add(cpu, &hook, UC_HOOK_INSN, port_out, NULL, 1, 0, UC_X86_INS_OUT));
    memcpy(ram + BASE + 256, files[PROGRAM].data, files[PROGRAM].size);
    store(BASE, 0x20cd);
    store(BASE + 2, 0xa000);
    memcpy(ram + BASE + 128, "\004 VGA\r", 6);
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
    unsigned start = SDL_GetTicks();
    uint64_t tick = 0;
    while (!done)
    {
        events();
        if (smoke && milliseconds && milliseconds % 500 == 0)
        {
            if (milliseconds <= 6000)
                key = 32;
            else if (milliseconds < 18000)
                key = 0x4d00;
            else if (milliseconds == 18000)
                key = 27;
            else if (milliseconds == 21000)
                key = '2';
            else if (milliseconds > 23000)
                key = 32;
        }
        if (smoke && milliseconds >= 30000) break;
        if (smoke && getenv("SF_FRAMES") && milliseconds % 3000 == 0)
        {
            char path[128];
            snprintf(path, sizeof path, "build/sf2-%u.bmp", milliseconds);
            GraphicsSnapshot(path);
        }
        // Provisional instruction budget. DOSBox cycles and Unicorn
        // instructions have different costs. Deliver BIOS ticks to the
        // current guest handler, including the original music routine.
        unsigned pc = 16 * R(CS) + R(IP);
        uc_err err = uc_emu_start(cpu, pc, RAM_SIZE, 0, 15000);
        if (err) fail(uc_strerror(err));
        if (done) break;
        milliseconds += 5;
        if ((uint64_t)milliseconds * 1193182 / 65536000 > tick && (R(EFLAGS) & 512))
        {
            tick++;
            if (word(0x72) != 0xf000) vector(0x1c);
        }
        if (milliseconds % 20 == 0)
            GraphicsVGA(ram + (mode == 0x13 ? 0xa0000 : 0xb8000), palette, mode);
        if (trace && milliseconds % 1000 == 0)
            fprintf(stderr, "%u %04x:%04x SI=%04x SP=%04x\n", milliseconds, R(CS), R(IP), R(SI),
                    R(SP));
        int wait = milliseconds - (SDL_GetTicks() - start);
        if (!smoke && wait > 0) SDL_Delay(wait);
    }
    int success = 1;
    if (smoke)
    {
        success = done && saw_port && files[DISK_A].data[4088] == 1;
        for (int i = 0; i < 2; i++)
        {
            File *disk = files + DISK_A + i, *save = files + FIRST_SAVE + i;
            if (save->size != disk->size || memcmp(disk->data, save->data, disk->size)) success = 0;
        }
        fprintf(stderr, "SF2 starport and Save & Quit smoke test %s\n",
                success ? "passed" : "failed");
    }
    uc_close(cpu);
    free(ram);
    for (unsigned i = 0; i < SDL_arraysize(files); i++)
        free(files[i].data);
    GraphicsQuit();
    return success ? 0 : 1;
}
