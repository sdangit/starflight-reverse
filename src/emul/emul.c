#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#include"../cpu/cpu.h"
#include"call.h"
#include"findword.h"
#include"graphics.h"
#include "speaker.h"
#include"../patch/patch.h"

void Continue()
{
    while(1)
    {
       enum RETURNCODE ret = Step();
       if (ret == ERROR) exit(1);
       if (ret != OK) return;
    }
}


#ifdef SDL
#include "replay.h"
#include "sf1_step.h"
#include "guest_time.h"
#include "saves.h"
#include "session.h"
#include <SDL.h>

static int run_sdl(int playback)
{
    Sf1Scheduler guest = {0};
    GraphicsDeferPresentation();
    Uint32 deadline = SDL_GetTicks();
    ReplayLog("profile sf1 EGA ram=%u step_ms=1 words=%u", (unsigned)sizeof m, SF1_WORDS_PER_MS);
    for (unsigned ms = 0; !replaying || ms < replay_limit; ms++)
    {
        if (replaying) replay_ms = ms;
        if (ms) SpeakerMillisecond();
        if (replaying)
        {
            GraphicsReplayInput(ms);
            if (!KeyboardPending())
            {
                unsigned key = ReplayKey();
                if (key) FillKeyboardBufferKey(key);
            }
            if (ms % 250 == 0)
                ReplayCheckpoint(Read16(regsi), regsi, regsp, mem, GraphicsFingerprint());
        }
        else
        {
            Sint32 wait = (Sint32)(deadline - SDL_GetTicks());
            if (!playback && wait > 0) SDL_Delay(wait);
            if (wait < -100) deadline = SDL_GetTicks();
            deadline++;
            if (!SessionPoll(ms,mem)) return 0;
        }
        if (guest.status == INPUT && !KeyboardPending() && GraphicsCharsInBuffer())
            FillKeyboardBufferKey(GraphicsReadKey(0));
        enum RETURNCODE status = Sf1StepMillisecond(&guest);
        if (!replaying && RetraceEdge(ms)) GraphicsPresentFrame();
        if (status == EXIT || status == ERROR)
        {
            if (replaying)
            {
                ReplayCheckpoint(Read16(regsi), regsi, regsp, mem, GraphicsFingerprint());
                ReplayLog("stop %s", status == EXIT ? "exit" : "error");
            }
            return status == EXIT ? 0 : 1;
        }
    }
    ReplayLog("stop timeout");
    return 1;
}
#endif

int main(int argc, char **argv)
{
#ifdef SDL
    SaveOptions opts;
    if (!SaveArguments(&opts,1,argc,argv) || !SessionPrepare(&opts) || (opts.script && !ReplayOpen(opts.script))) return 2;
#endif
    InitCPU();
    if (!InitEmulator()) return 1;
#ifdef SDL
    int mounted = SaveMount(&opts,mem+0x100,STARA,STARB);
    if (!mounted || opts.list) { SaveClose(); return !mounted; }
    Sf1SaveComplete = SavePublish;
#endif
    if (!GraphicsInit()) {
#ifdef SDL
        SaveClose();
#endif
        return 1;
    }
#ifdef SDL
    if (!SessionBegin(&opts,STARA,STARB)) { GraphicsQuit(); SaveClose(); return 2; }
    if (!replaying) SaveAttachWindow(GraphicsWindow());
    if (!opts.playback) SpeakerInit(256);
    int result = !SessionFinish(run_sdl(opts.playback != NULL) == 0,mem);
    SaveClose();
    GraphicsQuit();
    return result;
#else
    //setvbuf(stdout, NULL, _IONBF, 0);
    printf("Try the following commands:\n");
    printf("'2 3 + .'\n");
    printf("'mountb bank-ov d@balance d.'\n");
    printf("'mounta PM-OV PORT-PIC'\n");
    printf("'mounta music-OV 141 cscr>ega'\n");
    printf("'mounta u-b'\n");
    printf("'mountb\n 1234 mercator-gen'\n");
    printf("'SCI-OV 32 .READINGS'\n"); // 32 is the planet class
    printf("-----------------------------\n");

    EnableInterpreter();
    SaveSTARFLT();
    //FillKeyboardBufferString("STARTER\nMOUNTA\nLDFONTS\nMOUNTB\n?EGA ON\nSET.COLORS\nLOAD-CO\nSETDBUF\n>DISPLAY\n");
    FillKeyboardBufferString("STARTER\n");
    Continue();
    //FillKeyboardBufferString("RELAXTIME ON\n");
    //Continue();

    FillKeyboardBufferString("MOUNTA\nLDFONTS\n");
    Continue();

    //FillKeyboardBufferString("RELAXTIME OFF\n");
    //Continue();
    FillKeyboardBufferString("GAME-OV\nMOUNTB\n?EGA ON\nGDE\n");
    Continue();

// Load Compound
/*
FillKeyboardBufferString("130 FILE# ! 40 RECORD# !\n");
Continue();
FillKeyboardBufferString("SCI-OV WE696 @ .\n");
Continue();
*/
/*
FillKeyboardBufferString("SCI-OV WE696 @ .\n");
Continue();
*/
/*
// planet data earth
FillKeyboardBufferString("32 FILE# ! 18 RECORD# !\n");
Continue();

// Load mass
FillKeyboardBufferString("SCI-OV WE676 @ .\n");
Continue();
*/
/*
FillKeyboardBufferString("(SYSTEM) 1.5@ >C+S @INST-SPECIES\n");
Continue();
*/
/*
// Load one element from a starsystem
FillKeyboardBufferString("4195 0 >C+S @INST-SPECIES\n");
Continue();
*/

    /*
    // default interrupt vector
    Write16Long(0, 0x1C*4+2, 0xF000);
    Write16Long(0, 0x1C*4+0, 0x1280);
    */
    enum RETURNCODE ret;
    do
    {
       ret = Step();
       if (ret == INPUT)
       {
            // 1. either low byte ascii, high byte 0
            // 2. or low byte scancode, high byte 1
            char input[256];
            input[0] = 0;
            printf("input: ");
            fflush(stdout);
            int n = 0;
            int c;
            do {
                c = getchar();
                input[n] = c;
                input[n+1] = 0;
                n++;
            } while(c != '\n');
            input[n+1] = 0;
            FillKeyboardBufferString(input);
        }

    } while (ret == OK || ret == INPUT);

    //GraphicsWait();
    GraphicsQuit();
    return 0;
#endif
}
