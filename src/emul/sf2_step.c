#include "sf2_step.h"

Sf2Status Sf2StepMillisecond(Sf2Scheduler *guest)
{
    if (guest->status != SF2_RUNNING) return guest->status;
    guest->status = Sf2RunInstructions(SF2_INSTRUCTIONS_PER_MS);
    if (guest->status != SF2_RUNNING) return guest->status;

    guest->milliseconds++;
    guest->pending_ticks += PitMillisecond(&guest->pit);
    if (guest->pending_ticks && Sf2TryTimerTick()) guest->pending_ticks--;
    return SF2_RUNNING;
}
