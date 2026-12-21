#ifndef GUEST_AUDIO_H
#define GUEST_AUDIO_H

#include <stdint.h>

enum {
    MUSIC_SIZE = 0x320, // HIMUS copies this many bytes into MUSSEG.
    GUEST_AUDIO_RATE = 48000,
    GUEST_AUDIO_SAMPLES = GUEST_AUDIO_RATE / 1000
};

// Zero-initialize per session. Commands take effect at a sample offset in
// the current millisecond. The guest thread owns both synthesis and output.
typedef struct {
    unsigned divisor, phase, tickPhase, remaining;
    int enabled, playing;
    unsigned char music[MUSIC_SIZE];
    unsigned phrase, note, repeats, duration, rest, musicDivisor;
    unsigned rendered;
    int16_t samples[GUEST_AUDIO_SAMPLES];
} GuestAudio;

void GuestAudioTone(GuestAudio *a, unsigned offset, uint16_t divisor);
void GuestAudioEnable(GuestAudio *a, unsigned offset, int enabled);
void GuestAudioMusic(GuestAudio *a, unsigned offset, const unsigned char *segment);
// Returns 48 mono signed samples, borrowed until the next mixer call.
const int16_t *GuestAudioFinish(GuestAudio *a);

#endif
