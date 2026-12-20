#include "speaker.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>

enum { RATE = 48000, PIT_HZ = 1193182, TICK = 65536 };
static SDL_AudioDeviceID device;
static unsigned divisor, phase, tickPhase, remaining;
static int enabled, playing;

// The callback owns a snapshot, never a pointer into live emulator memory.
// Offsets match the MUSIC overlay's timer interrupt and SONG in starflt.c.
static unsigned char music[MUSIC_SIZE];
static unsigned phrase, note, repeats, duration, rest, musicDivisor;

static unsigned word(unsigned offset)
{
    return music[offset] | (music[offset + 1] << 8);
}

static void musicTick(void)
{
    if (duration) { duration--; return; }
    musicDivisor = 0;
    if (rest) { rest--; return; }
    // A phrase ends with a zero duration. A zero repeat count ends the song.
    for (unsigned i = 0; i < MUSIC_SIZE; i++)
    {
        if (note + 1 >= MUSIC_SIZE) break;
        unsigned length = music[note++] & 0x7f;
        if (length)
        {
            unsigned pitch = music[note++];
            rest = (length & 0x40) != 0;
            length &= 0x3f;
            if (length <= rest) break;
            duration = length - rest - 1;
            if (pitch < 96) musicDivisor = word(0x24 + pitch * 2);
            else if (pitch != 0xff) break;
            return;
        }
        if (repeats <= 1)
        {
            phrase += 3;
            if (phrase + 2 >= MUSIC_SIZE || !music[phrase]) break;
            repeats = music[phrase];
        }
        else repeats--;
        note = word(phrase + 1);
    }
    playing = 0;
}

static void SDLCALL render(void *userdata, Uint8 *stream, int bytes)
{
    (void)userdata;
    Sint16 *out = (Sint16 *)stream;
    for (int i = 0; i < bytes / (int)sizeof(*out); i++)
    {
        if (playing)
        {
            tickPhase += PIT_HZ;
            if (tickPhase >= RATE * 65536u)
            {
                tickPhase -= RATE * 65536u;
                musicTick();
            }
        }
        unsigned d = (enabled || remaining) ? divisor : musicDivisor;
        if (remaining) remaining--;
        // Silence ultrasonic timer settings instead of aliasing them into audio.
        if (d <= PIT_HZ * 2 / RATE) { out[i] = 0; continue; }
        unsigned period = RATE * d;
        phase = (phase + PIT_HZ) % period;
        out[i] = phase < period / 2 ? 2600 : -2600;
    }
}

void SpeakerInit(void)
{
    SDL_AudioSpec spec = { .freq = RATE, .format = AUDIO_S16SYS, .channels = 1,
                           .samples = 256, .callback = render };
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0)
        device = SDL_OpenAudioDevice(NULL, 0, &spec, NULL, 0);
    if (!device)
    {
        fprintf(stderr, "PC speaker audio unavailable: %s\n", SDL_GetError());
        return;
    }
    SDL_PauseAudioDevice(device, 0);
}

void SpeakerTone(unsigned short value)
{
    if (!device) return;
    SDL_LockAudioDevice(device);
    divisor = value ? value : TICK;
    phase = 0;
    SDL_UnlockAudioDevice(device);
}

void SpeakerEnable(int on)
{
    if (!device) return;
    SDL_LockAudioDevice(device);
    enabled = on;
    // Starport footsteps issue an on/off pair with a zero-millisecond wait.
    // Keep the pulse audible even if both commands arrive between callbacks.
    if (on) remaining = RATE / 100;
    SDL_UnlockAudioDevice(device);
}

void SpeakerMusic(const unsigned char *segment)
{
    if (!device) return;
    SDL_LockAudioDevice(device);
    playing = segment != NULL;
    musicDivisor = 0;
    if (playing)
    {
        memcpy(music, segment, MUSIC_SIZE);
        phrase = word(5);
        note = word(7);
        repeats = music[9];
        duration = rest = tickPhase = 0;
        musicTick();
    }
    SDL_UnlockAudioDevice(device);
}
