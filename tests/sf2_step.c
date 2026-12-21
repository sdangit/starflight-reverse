#undef NDEBUG
#include <assert.h>
#include "../src/emul/sf2_step.h"

static unsigned calls, attempts, delivered;
static int masked;
static Sf2Status result;

Sf2Status Sf2RunInstructions(unsigned budget)
{
    assert(budget == 3090);
    calls++;
    return result;
}

int Sf2TryTimerTick(void)
{
    attempts++;
    if (masked) return 0;
    delivered++;
    return 1;
}

int main(void)
{
    Sf2Scheduler guest = {0};
    masked = 1;
    for (int i = 0; i < 54; i++) assert(Sf2StepMillisecond(&guest) == SF2_RUNNING);
    assert(attempts == 0);
    for (int i = 54; i < 110; i++) assert(Sf2StepMillisecond(&guest) == SF2_RUNNING);
    assert(guest.pending_ticks == 2 && delivered == 0);
    masked = 0;
    assert(Sf2StepMillisecond(&guest) == SF2_RUNNING);
    assert(guest.pending_ticks == 1 && delivered == 1);
    assert(Sf2StepMillisecond(&guest) == SF2_RUNNING);
    assert(guest.pending_ticks == 0 && delivered == 2);
    while (guest.milliseconds < 1000) assert(Sf2StepMillisecond(&guest) == SF2_RUNNING);
    assert(delivered == 18 && calls == 1000);
    guest.pending_ticks = 1;
    unsigned phase = guest.pit.phase;
    result = SF2_EXIT;
    assert(Sf2StepMillisecond(&guest) == SF2_EXIT);
    assert(Sf2StepMillisecond(&guest) == SF2_EXIT);
    assert(guest.milliseconds == 1000 && calls == 1001 && guest.pit.phase == phase);
    assert(guest.pending_ticks == 1 && delivered == 18);
    guest = (Sf2Scheduler){0};
    result = SF2_ERROR;
    assert(Sf2StepMillisecond(&guest) == SF2_ERROR);
    assert(Sf2StepMillisecond(&guest) == SF2_ERROR);
    assert(!guest.milliseconds && calls == 1002);
}
