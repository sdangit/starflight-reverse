#include "speaker.h"
#include "replay.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>

enum { RATE = GUEST_AUDIO_RATE, PER_MS = GUEST_AUDIO_SAMPLES };
static SDL_AudioDeviceID device;
static GuestAudio mixer;
static unsigned prebuffer;

// All synthesis happens on the guest thread. SDL only drains completed PCM.
// SF1 can resolve commands within a millisecond by their Forth word index.
// SF2 currently reports port writes at instruction-batch precision.
static unsigned offset, filled;
static Sint16 samples[RATE / 4];

void SpeakerPosition(unsigned index, unsigned budget)
{
    offset = index * PER_MS / budget;
}

static void queueBlock(const Sint16 *block, unsigned bytes)
{
    static int started;
    unsigned queued = SDL_GetQueuedAudioSize(device);
    if (started && !queued)
    {
        SDL_PauseAudioDevice(device, 1);
        if (getenv("SF_TRACE")) fprintf(stderr, "speaker underrun\n");
        started = 0;
    }
    // Bound latency if the host device stalls.
    if (queued >= RATE * sizeof(Sint16) / 10) return;
    if (SDL_QueueAudio(device, block, bytes) < 0)
    {
        fprintf(stderr, "Speaker queue failed: %s\n", SDL_GetError());
        SDL_CloseAudioDevice(device);
        device = 0;
        return;
    }
    if (!started && queued + bytes >= prebuffer)
    {
        SDL_PauseAudioDevice(device, 0);
        started = 1;
    }
}

void SpeakerMillisecond(void)
{
    if (!device && !replaying) return;
    memcpy(samples + filled, GuestAudioFinish(&mixer), PER_MS * sizeof(*samples));
    offset = 0;
    filled += PER_MS;
    enum { BLOCK = 5 * PER_MS };
    if (device && filled % BLOCK == 0)
        queueBlock(samples + filled - BLOCK, BLOCK * sizeof(*samples));
    if (filled == RATE / 4)
    {
        if (replaying) ReplayLog("pcm %08x", ReplayHash(samples, sizeof samples));
        filled = 0;
    }
}

void SpeakerInit(unsigned frames)
{
    if (replaying) return;
    // Keep two callback periods plus one queue block available. A 1024
    // frame device consumes more than the former 20 ms minimum at once.
    prebuffer = SDL_max(RATE/50u, 2*frames + 5*PER_MS) * sizeof(Sint16);
    SDL_AudioSpec spec = { .freq = RATE, .format = AUDIO_S16SYS, .channels = 1,
                           .samples = frames };
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0)
        device = SDL_OpenAudioDevice(NULL, 0, &spec, NULL, 0);
    if (!device)
    {
        fprintf(stderr, "PC speaker audio unavailable: %s\n", SDL_GetError());
        return;
    }
}

void SpeakerTone(unsigned short value)
{
    ReplayLog("audio tone %u sample=%u", (unsigned)value, offset);
    if (!device && !replaying) return;
    GuestAudioTone(&mixer, offset, value);
}

void SpeakerEnable(int on)
{
    ReplayLog("audio gate %u sample=%u", (unsigned)on, offset);
    if (!device && !replaying) return;
    GuestAudioEnable(&mixer, offset, on);
}

void SpeakerMusic(const unsigned char *segment)
{
    ReplayLog("audio music %u", (unsigned)(segment != NULL));
    if (!device && !replaying) return;
    GuestAudioMusic(&mixer, offset, segment);
}
