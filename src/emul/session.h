#ifndef SESSION_H
#define SESSION_H

#include "saves.h"

// A live input stream is separate from the synthetic guest command scripts.
int SessionPrepare(SaveOptions *options);
int SessionBegin(const SaveOptions *options, const unsigned char *a, const unsigned char *b);
int SessionPoll(unsigned ms, const unsigned char *ds);
int SessionFinish(int success, const unsigned char *ds);

#endif
