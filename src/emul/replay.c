// One replay per process. The host advances replay_ms at guest work boundaries.
#include "replay.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int replaying;
unsigned replay_ms, replay_limit = 30000;
static struct { unsigned ms, key; int direction; } events[4096];
static unsigned next, count;

int ReplayOpen(const char *path)
{
    FILE *fp = fopen(path, "r");
    if (!fp) { perror(path); return 0; }
    char line[128];
    while (fgets(line, sizeof line, fp))
    {
        char *end;
        unsigned long ms = strtoul(line, &end, 10);
        if (end == line || *end != ' ' || ms >= 90000 || ms % 5 ||
            (count && ms <= events[count-1].ms) || count >= 4096) goto bad;
        char *start = end + 1;
        int direction = *start == '+' ? 1 : *start == '-' ? -1 : 0;
        if (direction) start++;
        unsigned long key = strtoul(start, &end, 10);
        if (direction && key != 328 && key != 331 && key != 333 && key != 336) goto bad;
        events[count].direction = direction;
        if (end == start || !key || key == 256 || key > 511 || strcmp(end, "\n")) goto bad;
        events[count].ms = ms;
        events[count++].key = key;
    }
    if (ferror(fp) || !count) goto bad;
    fclose(fp);
    if (events[count-1].ms >= 30000) replay_limit = events[count-1].ms + 5000;
    replaying = 1;
    return 1;
bad:
    fprintf(stderr, "Invalid replay %s at line %u\n", path, count + 1);
    fclose(fp);
    return 0;
}

// Physical releases are delivered on time even while the guest is busy.
int ReplayDirection(void)
{
    if (next == count || events[next].ms > replay_ms || !events[next].direction) return 0;
    int code = events[next].direction * (int)events[next].key;
    ReplayLog("direction %d",code);
    next++;
    return code;
}

unsigned ReplayKey(void)
{
    if (next == count || events[next].ms > replay_ms || events[next].direction) return 0;
    unsigned key = events[next++].key;
    ReplayLog("input %u scheduled=%u", key, events[next-1].ms);
    return key;
}

void ReplayLog(const char *format, ...)
{
    if (!replaying) return;
    va_list args;
    va_start(args, format);
    fprintf(stderr, "replay %05u ", replay_ms);
    vfprintf(stderr, format, args);
    fputc('\n', stderr);
    va_end(args);
}

// Compact regression fingerprints. Source identity is checked separately by SHA-256.
unsigned ReplayHash(const void *data, size_t length)
{
    const unsigned char *p = data;
    unsigned hash = 2166136261u;
    while (length--) hash = (hash ^ *p++) * 16777619u;
    return hash;
}

static unsigned word(const unsigned char *ds, unsigned p)
{
    return ds[p] | ds[p + 1] << 8;
}

void ReplayCheckpoint(unsigned pc, unsigned si, unsigned sp, const unsigned char *ds, unsigned frame)
{
#ifdef STARFLT1
    enum { OV = 0x55a5, CTX = 0x5a5c, KEY = 0x5f09, CLEANUP = 0x5efb, SEED = 0x4ab0, MPS = 0x5245 };
#else
    enum { OV = 0x570d, CTX = 0x5c2c, KEY = 0x60a0, CLEANUP = 0x6092, SEED = 0x4b9c, MPS = 0x53a9 };
#endif
    ReplayLog("state pc=%05x si=%04x sp=%04x ov=%04x ctx=%u key=%04x cleanup=%04x "
              "time=%04x%04x seed=%04x mps=%u ds=%08x frame=%08x", pc, si, sp, word(ds, OV), word(ds, CTX),
              word(ds, KEY), word(ds, CLEANUP), word(ds, 0x188), word(ds, 0x18a),
              word(ds, SEED), word(ds, MPS), ReplayHash(ds, 65536), frame);
#ifdef STARFLT1
    enum { SURFACE=0x5c3a, CURSOR=0x5bae, X=0x5dae, Y=0x5db9, DATE=0x5e74, HOUR=0x5e66,
           STORM=0x5ab7, INDEX=0x5f92, LOCAL=0x59f5, COUNT=0x5af4, PERIOD=0x61f1, LAST=0x6201 };
    if (word(ds, CTX) == 4 && word(ds, KEY) == 0xf3bc)
        ReplayLog("combat x=%u y=%u vessels=%u",word(ds,X),word(ds,Y),word(ds,0x579c));
    if (word(ds, CTX) == 3 && word(ds, KEY) == 0xef37)
        ReplayLog("interstellar x=%u y=%u nav=%04x%04x",word(ds,X),word(ds,Y),word(ds,0x6136),word(ds,0x6138));
    if (word(ds, CTX) == 2 && word(ds, KEY) == 0xef37)
        ReplayLog("maneuver x=%u y=%u", word(ds, 0x5dae), word(ds, 0x5db9));
    // CONFIG-OV keeps SHIP open while awaiting input. Sample the fields
    // used by SHIPGRPH-OV (.MASS) before and after purchasing pods.
    if (word(ds, OV) == 0x7474)
        ReplayLog("config pods=%04x mass=%u", word(ds, 0x63ef + 0x1f), word(ds, 0x63ef + 0x27));
    if (word(ds, OV) == 0x7660)
        ReplayLog("port-blt %u %u", word(ds, 0x586e), word(ds, 0x5863));
#else
    enum { SURFACE=0x5dd4, CURSOR=0x5d48, X=0x5f31, Y=0x5f3c, DATE=0x6002, HOUR=0x5ff4,
           STORM=0x5c43, INDEX=0x6129, LOCAL=0x5bc5, COUNT=0x5c80, PERIOD=0x6402, LAST=0x6412 };
    if (word(ds, KEY) == 0xefaf)
        ReplayLog("maneuver x=%u y=%u", word(ds, 0x5f31), word(ds, 0x5f3c));
    if (word(ds, OV) == 0x779d)
        ReplayLog("port-blt %u %u", word(ds, 0x5a48), word(ds, 0x5a3d));
#endif
    if (word(ds, CTX) == 0 && word(ds, SURFACE))
        ReplayLog("surface x=%u y=%u date=%u hour=%u storm=%u count=%u period=%04x%04x last=%04x%04x cursor=%u index=%u local=%u",
                  word(ds,X),word(ds,Y),word(ds,DATE),word(ds,HOUR),word(ds,STORM),word(ds,COUNT),
                  word(ds,PERIOD),word(ds,PERIOD+2),word(ds,LAST),word(ds,LAST+2),word(ds,CURSOR),word(ds,INDEX),word(ds,LOCAL));
}

// The two pristine PORTMENU overlays use the same 11 packed 9x12 masks.
// The first mask can change during idle animation, so record its live bytes.
void ReplayWalker(const unsigned char *ds, unsigned segment)
{
#ifdef STARFLT1
    enum { OV = 0x55a5, PORT = 0x7660, STRIP = 0xf0b5, ABLT = 0x589d, SEG = 0x58aa,
           W = 0x5892, H = 0x5887, X = 0x586e, Y = 0x5863 };
#else
    enum { OV = 0x570d, PORT = 0x779d, STRIP = 0xf1d4, ABLT = 0x5a77, SEG = 0x5a84,
           W = 0x5a6c, H = 0x5a61, X = 0x5a48, Y = 0x5a3d };
#endif
    unsigned addr = word(ds, ABLT);
    if (word(ds, OV) != PORT || word(ds, SEG) != segment || word(ds, W) != 9 ||
        word(ds, H) != 12 || addr < STRIP || addr >= STRIP + 154 || (addr - STRIP) % 14) return;
    ReplayLog("walker %u %u slot=%u mask=%08x", word(ds, X), word(ds, Y),
              (addr - STRIP) / 14, ReplayHash(ds + addr, 14));
}
