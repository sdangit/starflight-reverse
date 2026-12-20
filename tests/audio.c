#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <SDL.h>
#include "../src/emul/speaker.h"

int main(void)
{
    const char *path = getenv("SDL_DISKAUDIOFILE");
    assert(path && SDL_getenv("SDL_AUDIODRIVER"));
    assert(SDL_strcmp(SDL_getenv("SDL_AUDIODRIVER"), "disk") == 0);
    assert(SDL_Init(0) == 0);
    SpeakerInit();

    // One phrase with a pitched note, a rest and a terminator.
    unsigned char song[MUSIC_SIZE] = {
        [5] = 0x90, [7] = 0xa0, [9] = 1,
        [0x24] = 0x98, [0x25] = 0x0a,
        [0x90] = 1, [0x91] = 0xa0,
        [0xa0] = 2, [0xa1] = 0, [0xa2] = 2, [0xa3] = 0xff
    };
    SpeakerMusic(song);
    SDL_Delay(300);
    SpeakerMusic(NULL);
    // Starport footstep with no delay between enable and disable.
    SpeakerTone(1);
    SpeakerEnable(1);
    SpeakerTone(1000);
    SpeakerEnable(0);
    SDL_Delay(100);
    SDL_Quit();

    FILE *file = fopen(path, "rb");
    assert(file);
    Sint16 sample;
    int bursts = 0, quiet = 0, active = 0;
    while (fread(&sample, sizeof sample, 1, file) == 1)
    {
        if (sample)
        {
            if (!active) bursts++;
            active = 1;
            quiet = 0;
        }
        else if (++quiet > 100) active = 0;
    }
    fclose(file);
    assert(bursts == 2 && !active);
    return 0;
}
