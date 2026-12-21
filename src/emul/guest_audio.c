#include "guest_audio.h"
#include "guest_time.h"
#include <string.h>

static unsigned word(const GuestAudio *a, unsigned offset)
{
    return a->music[offset] | (a->music[offset + 1] << 8);
}

static void musicTick(GuestAudio *a)
{
    if (a->duration) { a->duration--; return; }
    a->musicDivisor = 0;
    if (a->rest) { a->rest--; return; }
    // A phrase ends with a zero duration. A zero repeat count ends the song.
    for (unsigned i = 0; i < MUSIC_SIZE; i++)
    {
        if (a->note + 1 >= MUSIC_SIZE) break;
        unsigned length = a->music[a->note++] & 0x7f;
        if (length)
        {
            unsigned pitch = a->music[a->note++];
            a->rest = (length & 0x40) != 0;
            length &= 0x3f;
            if (length <= a->rest) break;
            a->duration = length - a->rest - 1;
            if (pitch < 96) a->musicDivisor = word(a, 0x24 + pitch * 2);
            else if (pitch != 0xff) break;
            return;
        }
        if (a->repeats <= 1)
        {
            a->phrase += 3;
            if (a->phrase + 2 >= MUSIC_SIZE || !a->music[a->phrase]) break;
            a->repeats = a->music[a->phrase];
        }
        else a->repeats--;
        a->note = word(a, a->phrase + 1);
    }
    a->playing = 0;
}

static void renderTo(GuestAudio *a, unsigned end)
{
    if (end > GUEST_AUDIO_SAMPLES) end = GUEST_AUDIO_SAMPLES;
    while (a->rendered < end)
    {
        unsigned i = a->rendered++;
        if (a->playing)
        {
            a->tickPhase += PIT_RATE;
            if (a->tickPhase >= GUEST_AUDIO_RATE * 65536u)
            {
                a->tickPhase -= GUEST_AUDIO_RATE * 65536u;
                musicTick(a);
            }
        }
        unsigned d = (a->enabled || a->remaining) ? a->divisor : a->musicDivisor;
        if (a->remaining) a->remaining--;
        // Silence ultrasonic timer settings instead of aliasing them into audio.
        if (d <= PIT_RATE * 2 / GUEST_AUDIO_RATE) { a->samples[i] = 0; continue; }
        unsigned period = GUEST_AUDIO_RATE * d;
        a->phase = (a->phase + PIT_RATE) % period;
        a->samples[i] = a->phase < period / 2 ? 2600 : -2600;
    }
}

const int16_t *GuestAudioFinish(GuestAudio *a)
{
    renderTo(a, GUEST_AUDIO_SAMPLES);
    a->rendered = 0;
    return a->samples;
}

void GuestAudioTone(GuestAudio *a, unsigned offset, uint16_t value)
{
    renderTo(a, offset);
    a->divisor = value ? value : PIT_PERIOD;
    a->phase = 0;
}

void GuestAudioEnable(GuestAudio *a, unsigned offset, int on)
{
    renderTo(a, offset);
    a->enabled = on;
    // Starport footsteps issue an on/off pair with a zero-millisecond wait.
    // The strong part of the DOSBox impulse lasts about 0.5-0.7 ms.
    if (on) a->remaining = 30;
}

void GuestAudioMusic(GuestAudio *a, unsigned offset, const unsigned char *segment)
{
    renderTo(a, offset);
    a->playing = segment != NULL;
    a->musicDivisor = 0;
    if (a->playing)
    {
        memcpy(a->music, segment, MUSIC_SIZE);
        a->phrase = word(a, 5);
        a->note = word(a, 7);
        a->repeats = a->music[9];
        a->duration = a->rest = a->tickPhase = 0;
        musicTick(a);
    }
}
