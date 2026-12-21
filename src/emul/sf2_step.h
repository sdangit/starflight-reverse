#ifndef SF2_STEP_H
#define SF2_STEP_H

#include "guest_time.h"

// Provisional calibration. Unicorn instructions and DOSBox cycles differ.
enum { SF2_INSTRUCTIONS_PER_MS = 3090 };
typedef enum { SF2_RUNNING, SF2_EXIT, SF2_ERROR } Sf2Status;

typedef struct {
    unsigned milliseconds, pending_ticks;
    GuestPit pit;
    Sf2Status status;
} Sf2Scheduler;

// Zero-initialize once. Suspend by withholding steps. A terminal CPU
// slice does not advance the PIT or inject an interrupt into a stopped CPU.
Sf2Status Sf2StepMillisecond(Sf2Scheduler *guest);

// Supplied by the CPU backend. A masked tick remains pending.
Sf2Status Sf2RunInstructions(unsigned budget);
int Sf2TryTimerTick(void);

#endif
