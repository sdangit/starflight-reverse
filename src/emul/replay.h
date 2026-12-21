#ifndef REPLAY_H
#define REPLAY_H

#include <stddef.h>

extern int replaying;
extern unsigned replay_ms, replay_limit;
int ReplayOpen(const char *path);
unsigned ReplayKey(void);
int ReplayDirection(void);
void ReplayLog(const char *format, ...);
unsigned ReplayHash(const void *data, size_t length);
void ReplayWalker(const unsigned char *ds, unsigned segment);
void ReplayCheckpoint(unsigned pc, unsigned si, unsigned sp, const unsigned char *ds, unsigned frame);

#endif
