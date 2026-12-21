#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <SDL.h>
#include "../src/emul/speaker.h"

static void advance(unsigned milliseconds)
{
    Uint32 start = SDL_GetTicks();
    for (unsigned i = 1; i <= milliseconds; i++)
    {
        SpeakerMillisecond();
        int wait = i - (SDL_GetTicks() - start);
        if (wait > 0) SDL_Delay(wait);
    }
}

int main(int argc, char **argv)
{
    const char *path = getenv("SDL_DISKAUDIOFILE");
    assert(path && SDL_getenv("SDL_AUDIODRIVER"));
    assert(SDL_strcmp(SDL_getenv("SDL_AUDIODRIVER"), "disk") == 0);
    assert(SDL_Init(0) == 0);
    SpeakerInit(argc == 2 ? atoi(argv[1]) : 256);

    // One phrase with a pitched note, a rest and a terminator.
    unsigned char song[MUSIC_SIZE] = {
        [5] = 0x90, [7] = 0xa0, [9] = 1,
        [0x24] = 0x98, [0x25] = 0x0a,
        [0x90] = 1, [0x91] = 0xa0,
        [0xa0] = 2, [0xa1] = 0, [0xa2] = 2, [0xa3] = 0xff
    };
    SpeakerMusic(song);
    advance(300);
    SpeakerMusic(NULL);
    // Starport footstep with no delay between enable and disable.
    SpeakerTone(1);
    SpeakerEnable(1);
    SpeakerTone(1000);
    SpeakerEnable(0);
    advance(100);
    // Hold a known divisor for 100 ms, starting halfway through a slice.
    SpeakerPosition(1, 2);
    SpeakerTone(1000);
    SpeakerEnable(1);
    advance(100);
    SpeakerPosition(1, 2);
    SpeakerEnable(0);
    advance(100);
    SDL_Delay(60);
    SDL_Quit();

    FILE *file = fopen(path, "rb");
    assert(file);
    Sint16 sample;
    int bursts = 0, quiet = 0, active = 0;
    int width[4] = {0}, changes = 0, previous = 0;
    while (fread(&sample, sizeof sample, 1, file) == 1)
    {
        if (sample)
        {
            if (!active) bursts++;
            assert(bursts <= 3);
            width[bursts]++;
            if (bursts == 3 && previous && (sample < 0) != (previous < 0)) changes++;
            previous = sample;
            active = 1;
            quiet = 0;
        }
        else if (++quiet > 100) active = 0;
    }
    fclose(file);
    assert(bursts == 3 && !active);
    // The disk backend can duplicate mono samples across output channels.
    assert(width[2] == 30 || width[2] == 60);
    assert(width[3] == width[2] * 160);
    assert(changes == 238 || changes == 239); // 1193.182 Hz, two edges per cycle
    return 0;
}
