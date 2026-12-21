#include "session.h"
#include "graphics.h"
#include "replay.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>

// One stream per process. Keep a single line of lookahead even on long runs.
static FILE *stream;
static int playback, failed;
static unsigned tick;
static const unsigned char *diskA, *diskB;
static char line[160];

static int advance(void)
{
    if (!fgets(line,sizeof line,stream) || !strchr(line,'\n')) {
        fprintf(stderr,"Incomplete recording near %u ms.\n",tick);
        failed = 1;
        return 0;
    }
    return 1;
}

int SessionPrepare(SaveOptions *o)
{
    if (!o->playback) return 1;
    stream = fopen(o->playback,"r");
    if (!stream) { perror(o->playback); return 0; }
    playback = 1;
    int game, credits;
    char end;
    if (!advance()) return 0;
    // SFR1 predates alternate SF2 drivers. SFR2 records the PSP choice.
    int modern = !strncmp(line,"SFR2 ",5);
    if (modern ? (o->game != 2 ||
                  sscanf(line,"SFR2 %1d %2d %18lld %1d %1d%c",&game,&o->slot,
                         &o->generation,&credits,&o->video,&end) != 6 || o->video > VIDEO_CGA)
               : sscanf(line,"SFR1 %1d %2d %18lld %1d%c",&game,&o->slot,
                         &o->generation,&credits,&end) != 5) return 0;
    if (!modern) o->video = VIDEO_VGA;
    if (end != '\n' ||
        game != o->game || o->slot < 1 || o->generation < 0 || credits > 2) {
        fprintf(stderr,"Invalid recording or wrong game.\n");
        return 0;
    }
    // Legacy 0 boosted only new games, 1 preserved the mounted balance.
    o->dev = credits == 2 || (credits == 0 && !o->generation);
    return advance();
}

static void emit(const char *s)
{
    if (!failed && (fputs(s,stream) == EOF || fflush(stream))) {
        perror("Recording stopped");
        failed = 1;
    }
}

static void input(unsigned ms, int code)
{
    char event[64];
    snprintf(event,sizeof event,"%u key %d\n",ms,code);
    emit(event);
}

// Check the initial disk pair, periodic guest state and final disk pair.
// These fingerprints detect divergence. SaveMount validates the actual media.
static int match(const char *event, unsigned a, unsigned b, int last)
{
    char expected[96];
    snprintf(expected,sizeof expected,"%u %s %08x %08x\n",tick,event,a,b);
    if (!playback) {
        emit(expected);
        return 1;
    }
    if (strcmp(line,expected)) {
        fprintf(stderr,"Playback diverged at %u ms. Recorded %sObserved %s",tick,line,expected);
        failed = 1;
        return 0;
    }
    return last || advance();
}

int SessionBegin(const SaveOptions *o, const unsigned char *a, const unsigned char *b)
{
    if (!playback && !o->record) return 1;
    if (!playback) {
        stream = fopen(o->record,"wx");
        if (!stream) { perror(o->record); return 0; }
        char header[96];
        if (o->video)
            snprintf(header,sizeof header,"SFR2 %d %d %lld %d %d\n",o->game,o->slot,
                     SaveGeneration(),o->dev ? 2 : 1,o->video);
        else snprintf(header,sizeof header,"SFR1 %d %d %lld %d\n",o->game,o->slot,SaveGeneration(),o->dev ? 2 : 1);
        emit(header);
        GraphicsObserveInput(input);
    }
    diskA = a;
    diskB = b;
    return match("start",ReplayHash(a,SAVE_A),ReplayHash(b,SAVE_B),0) && !failed;
}

int SessionPoll(unsigned ms, const unsigned char *ds)
{
    if (!stream) return GraphicsPollInput(ms);
    tick = ms;
    if (ms % 1000 == 0 && !match("state",ReplayHash(ds,65536),GraphicsFingerprint(),0)) return 0;
    if (!playback) {
        if (GraphicsPollInput(ms)) return 1;
        input(ms,-1);
        return 0;
    }
    // Advance held-arrow timing even on milliseconds with no input.
    GraphicsReplayInput(ms);
    if (ms % 20 == 0 && SDL_QuitRequested()) { failed = 1; return 0; }
    for (;;) {
        unsigned at;
        int code;
        char end;
        if (sscanf(line,"%9u key %6d%c",&at,&code,&end) != 3 || at > ms) return 1;
        if (at == ms && code == -1 && end == '\n') { advance(); return 0; }
        if (at != ms || end != '\n' || code > 65535 ||
            (code < 0 && code != -328 && code != -331 && code != -333 && code != -336)) {
            fprintf(stderr,"Invalid input at %u ms.\n",ms);
            failed = 1;
            return 0;
        }
        GraphicsInput(ms,code);
        if (!advance()) return 0;
    }
}

int SessionFinish(int success, const unsigned char *ds)
{
    if (!stream) return success;
    if (!failed && match("final",ReplayHash(ds,65536),GraphicsFingerprint(),0)) {
        match(success ? "end" : "error",ReplayHash(diskA,SAVE_A),ReplayHash(diskB,SAVE_B),1);
        if (playback && fgetc(stream) != EOF) failed = 1;
    }
    if (fclose(stream)) failed = 1;
    if (!failed) fprintf(stderr,"%s through %u ms.\n",playback ? "Playback verified" : "Recorded",tick);
    return success && !(playback && failed);
}
