// Only the test recorder supplies synthetic SDL events. Playback uses the
// shipping executable. Each row is a guest millisecond and a DOS key.
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <SDL.h>
#include "../src/emul/graphics.h"

int ScriptPollInput(unsigned ms)
{
    static unsigned at;
    static int code, next = 1;
    while (next) {
        if (next == 1) {
            if (scanf("%u%d",&at,&code) != 2) { next = 0; break; }
            next = 2;
        }
        assert(at >= ms);
        if (at > ms) break;
        next = 1;
        SDL_Event e = {0};
        e.type = code ? code < 0 ? SDL_KEYUP : SDL_KEYDOWN : SDL_QUIT;
        if (code == 999) {
            e.type = SDL_WINDOWEVENT;
            e.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
        } else if (code) {
            e.key.keysym.sym = abs(code) == 333 ? SDLK_RIGHT : code;
        }
        assert(SDL_PushEvent(&e) == 1);
    }
    return GraphicsPollInput(ms);
}
