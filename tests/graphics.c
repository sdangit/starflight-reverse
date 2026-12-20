#undef NDEBUG
#include <assert.h>
#include <stdint.h>
#include <SDL.h>
#include "../src/emul/graphics.h"

extern uint32_t *pixels;

static void checkPixel(int x, int y, int color)
{
    int offset = (199 - y) * 2 * 640 + x * 4;
    for (int row = 0; row < 2; row++)
        for (int col = 0; col < 4; col++)
            assert(pixels[offset + row * 640 + col] == (uint32_t)colortable[color]);
}

int main(void)
{
    GraphicsInit();
    GraphicsMode(1);
    GraphicsFillRect(-1, -1, 160, 200, 6);
    checkPixel(0, 0, 6);
    checkPixel(159, 199, 6);

    GraphicsLine(0, 0, 3, 3, 15, 1);
    checkPixel(0, 0, 9);
    checkPixel(3, 3, 9);
    checkPixel(2, 3, 6);
    GraphicsLine(0, 0, 3, 3, 15, 1);
    checkPixel(3, 3, 6);

    // A clipped first row still consumes its bits in the packed glyph.
    const unsigned char glyph[] = {0, 0x90};
    GraphicsBLT(3, 200, 2, 2, glyph, 4, 0);
    checkPixel(3, 199, 6);
    checkPixel(4, 199, 4);

    // The next step changes WEBFC before the old sprite is erased.
    GraphicsPixel(20, 100, 3);
    GraphicsPortRegion(103, 0);
    GraphicsFillRect(20, 89, 28, 100, 15);
    GraphicsPixel(4, 85, 9); // outside the 18-line band
    GraphicsPortRegion(106, 1);
    checkPixel(20, 100, 3);
    checkPixel(28, 89, 6);
    checkPixel(4, 85, 9);
    GraphicsPortRegion(106, 0);
    GraphicsFillRect(22, 92, 30, 103, 15);
    GraphicsPortRegion(103, 1);
    checkPixel(30, 103, 6);

    for (int i = 0; i < 5; i++) GraphicsPixel(5, i, i);
    GraphicsCopyBlock(5, 3, 5, 0, 5, 4);
    for (int i = 1; i <= 4; i++) checkPixel(5, i, i - 1);
    GraphicsCopyBlock(5, 4, 5, 1, 5, 3);
    for (int i = 0; i < 4; i++) checkPixel(5, i, i);

    SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
    assert(!GraphicsCharsInBuffer());
    SDL_Event event = {0};
    event.type = SDL_KEYDOWN;
    event.key.keysym.sym = SDLK_LEFT;
    int pushed = SDL_PushEvent(&event);
    assert(pushed == 1);
    assert(GraphicsCharsInBuffer());
    assert(GraphicsCharsInBuffer());
    assert(GraphicsGetChar() == 331);
    checkPixel(0, 199, 6);
    GraphicsQuit();
    return 0;
}
