#undef NDEBUG
#include <assert.h>
#include <string.h>
#include "../src/emul/guest_audio.h"
#include "../src/emul/guest_time.h"

static void click(void)
{
    GuestAudio a = {0}, silent = {0};
    GuestAudioTone(&a, 43, 1000);
    GuestAudioEnable(&a, 43, 1);
    GuestAudioEnable(&a, 43, 0);
    for (int ms = 0; ms < 3; ms++) {
        const int16_t *out = GuestAudioFinish(&a);
        const int16_t *other = GuestAudioFinish(&silent);
        for (int i = 0; i < 48; i++) {
            int n = 48 * ms + i;
            assert((out[i] != 0) == (n >= 43 && n < 73));
            assert(other[i] == 0);
        }
    }
}

static void pitch(void)
{
    GuestAudio a = {0};
    GuestAudioTone(&a, 24, 1000);
    GuestAudioEnable(&a, 24, 1);
    // Check every sample against elapsed PIT cycles, including a divisor
    // change and the 65536-count period represented by zero.
    for (int ms = 0; ms < 200; ms++) {
        if (ms == 100) GuestAudioTone(&a, 0, 0);
        const int16_t *out = GuestAudioFinish(&a);
        for (int i = 0; i < 48; i++) {
            int n = ms < 100 ? ms*48+i-24 : (ms-100)*48+i;
            uint64_t period = (ms < 100 ? 1000u : 65536u) * 48000u;
            uint64_t phase = (uint64_t)(n+1) * PIT_RATE % period;
            assert(out[i] == (n < 0 ? 0 : phase < period/2 ? 2600 : -2600));
        }
    }
}

static void snapshot(void)
{
    GuestAudio a = {0};
    unsigned char song[MUSIC_SIZE] = {
        [5] = 0x90, [7] = 0xa0, [9] = 1,
        [0x24] = 0xe8, [0x25] = 3,
        [0xa0] = 1, [0xa1] = 0xff, [0xa2] = 1, [0xa3] = 0
    };
    GuestAudioMusic(&a, 0, song);
    memset(song, 0, sizeof song);
    for (int ms = 0; ms < 120; ms++) {
        const int16_t *out = GuestAudioFinish(&a);
        for (int i = 0; i < 48; i++) {
            uint64_t clocks = (uint64_t)(ms*48+i+1) * PIT_RATE;
            assert((out[i] != 0) == (clocks / (48000u*65536u) == 1));
        }
    }
}

int main(void)
{
    click();
    pitch();
    snapshot();
}
