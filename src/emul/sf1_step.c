#include "sf1_step.h"
#include "guest_time.h"
#include "graphics.h"
#include "speaker.h"

enum RETURNCODE Sf1StepMillisecond(Sf1Scheduler *guest)
{
    if (guest->status == EXIT || guest->status == ERROR)
        return guest->status;

    int retrace = RetraceEdge(guest->milliseconds++);
    if (retrace) GraphicsFlushPlots();
    Sf1Millisecond();
    if (guest->viewWorkMs) {
        guest->viewWorkMs--;
        return OK;
    }
    if (guest->status == INPUT && !KeyboardPending()) return INPUT;
    if (guest->status == WAIT_RETRACE && !retrace) return WAIT_RETRACE;

    // FLUX-EFFECT runs 150 CPU-bound frames without a timer wait.
    // Match DOSBox 3000's 769–796 ms while keeping tone writes in step.
    unsigned budget = Sf1PlanetWords();
    if (!budget) budget = Sf1FluxActive() ? SF1_FLUX_WORDS_PER_MS : SF1_WORDS_PER_MS;
    for (unsigned n = 0; n < budget; n++)
    {
        SpeakerPosition(n, budget);
        guest->status = Step();
        // Charge the remaining movement redraw work missing from the word
        // budget. Keep guest TIME and input running during this work.
        switch (guest->status) {
            case SYSTEM_VIEW: guest->viewWorkMs = 7; break;
            case INTERSTELLAR_VIEW: guest->viewWorkMs = 13; break;
            case SURFACE_VIEW: guest->viewWorkMs = 30; break;
            default: break;
        }
        if (guest->viewWorkMs) {
            guest->status = OK;
            break;
        }
        if (guest->status != OK) break;
    }
    return guest->status;
}
