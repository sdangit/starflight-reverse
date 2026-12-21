#ifndef DISK_TRACE_H
#define DISK_TRACE_H
#include <stdio.h>
#include <stdlib.h>
#ifdef SDL
#include "replay.h"
#endif

// One record per successful guest transfer. List the half-open changed
// ranges separately so an identical rewrite doesn't look like a mutation.
static inline void TraceDiskWrite(const char *name, unsigned start, unsigned length,
                                  const unsigned char *before, const unsigned char *after)
{
#ifdef SDL
    if (replaying)
        ReplayLog("write %s %u %u %08x", name, start, length, ReplayHash(after, length));
#endif
    if (!getenv("SF_TRACE")) return;
    fprintf(stderr, "disk-write %s %u %u", name, start, length);
    unsigned i = 0;
    while (i < length)
    {
        if (before && before[i] == after[i]) { i++; continue; }
        unsigned first = i++;
        while (i < length && (!before || before[i] != after[i])) i++;
        fprintf(stderr, " %u-%u", start + first, start + i);
    }
    fputc('\n', stderr);
}
#endif
