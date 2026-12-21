// Exercise the host-independent scheduler without SDL or game inputs.
#include <assert.h>
#include "../src/emul/sf1_step.h"

static unsigned ticks, flushes, positions, calls;
static int pending, flux;
unsigned Sf1PlanetWords(void) { return 0; }
int Sf1FluxActive(void) { return flux; }
static enum RETURNCODE result;

int KeyboardPending(void) { return pending; }
void GraphicsFlushPlots(void) { flushes++; }
void Sf1Millisecond(void) { ticks++; positions = 0; }
void SpeakerPosition(unsigned n, unsigned budget)
{
    assert(n == positions && budget == (flux ? SF1_FLUX_WORDS_PER_MS : SF1_WORDS_PER_MS));
    positions++;
}
enum RETURNCODE Step(void)
{
    calls++;
    return result;
}

int main(void)
{
    Sf1Scheduler guest = {0};
    assert(Sf1StepMillisecond(&guest) == OK);
    assert(calls == 384 && flushes == 1);
    result = INPUT;
    assert(Sf1StepMillisecond(&guest) == INPUT);
    assert(Sf1StepMillisecond(&guest) == INPUT);
    assert(calls == 385 && ticks == 3 && positions == 0);
    pending = 1;
    result = WAIT_RETRACE;
    assert(Sf1StepMillisecond(&guest) == WAIT_RETRACE);
    result = EXIT;
    while (guest.milliseconds < 15)
        assert(Sf1StepMillisecond(&guest) == WAIT_RETRACE);
    assert(calls == 386 && flushes == 1);
    assert(Sf1StepMillisecond(&guest) == EXIT);
    assert(Sf1StepMillisecond(&guest) == EXIT);
    assert(calls == 387 && flushes == 2 && ticks == 16 && guest.milliseconds == 16);
    guest = (Sf1Scheduler){0};
    result = ERROR;
    assert(Sf1StepMillisecond(&guest) == ERROR);
    assert(Sf1StepMillisecond(&guest) == ERROR);
    assert(calls == 388 && ticks == 17 && guest.milliseconds == 1);
    // A view charges guest work once. During it, interrupts still tick
    // and no further Forth words execute.
    const enum RETURNCODE views[] = {SYSTEM_VIEW, INTERSTELLAR_VIEW, SURFACE_VIEW};
    const unsigned work[] = {7, 13, 30};
    for (int i=0; i<3; i++) {
        guest = (Sf1Scheduler){0};
        result = views[i];
        unsigned before = calls, start = ticks;
        assert(Sf1StepMillisecond(&guest) == OK);
        result = EXIT;
        for (unsigned ms=0; ms<work[i]; ms++)
            assert(Sf1StepMillisecond(&guest) == OK);
        assert(calls == before+1 && ticks == start+1+work[i]);
        assert(Sf1StepMillisecond(&guest) == EXIT && calls == before+2);
    }
    flux = 1;
    result = OK;
    guest = (Sf1Scheduler){0};
    assert(Sf1StepMillisecond(&guest) == OK && positions == 176);
}
