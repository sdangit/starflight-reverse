#ifndef SF1_STEP_H
#define SF1_STEP_H

#include <stdint.h>
#include "call.h"

enum { SF1_WORDS_PER_MS = 384, SF1_FLUX_WORDS_PER_MS = 176 };

// Zero-initialize after guest setup. The interpreter still owns global RAM,
// so only one guest may be active. Hosts queue keys before each step.
typedef struct {
    uint64_t milliseconds;
    unsigned viewWorkMs;
    enum RETURNCODE status;
} Sf1Scheduler;

// Advance one guest millisecond, including while waiting for input or retrace.
// Stop calling during suspension. EXIT and ERROR are terminal.
enum RETURNCODE Sf1StepMillisecond(Sf1Scheduler *guest);

#endif
