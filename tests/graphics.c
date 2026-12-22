#undef NDEBUG
#include <assert.h>
#include <stdint.h>
#include <SDL.h>
#include "../src/emul/graphics.h"



static void keyEvent(Uint32 type, SDL_Keycode sym, int repeat)
{
    SDL_Event event = {0};
    event.type = type;
    event.key.keysym.sym = sym;
    event.key.repeat = repeat;
    assert(SDL_PushEvent(&event) == 1);
}

static void inputTest(void)
{
    SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
    SDL_Event sound = {0};
    sound.type = SDL_KEYDOWN;
    sound.key.keysym.sym = SDLK_s;
    sound.key.keysym.mod = KMOD_LCTRL;
    assert(SDL_PushEvent(&sound) == 1);
    assert(GraphicsPollInput(0) && GraphicsReadKey(0) == 0x13);
    keyEvent(SDL_KEYDOWN, SDLK_RIGHT, 0);
    assert(GraphicsPollInput(0));
    assert(GraphicsReadKey(1) == 333 && GraphicsReadKey(0) == 333);
    for (int i = 0; i < 1000; i++) keyEvent(SDL_KEYDOWN, SDLK_RIGHT, 1);
    const unsigned first = 500;
    assert(GraphicsPollInput(first - 1));
    assert(!GraphicsCharsInBuffer());
    assert(GraphicsPollInput(first));
    assert(GraphicsReadKey(0) == 333 && !GraphicsCharsInBuffer());
    // Even after a long animation only one repeat is due.
    assert(GraphicsPollInput(2000));
    assert(GraphicsReadKey(0) == 333 && !GraphicsCharsInBuffer());
    // 500 + 46*33 = 2018, even though the last read was at 2000.
    assert(GraphicsPollInput(2017) && !GraphicsCharsInBuffer());
    assert(GraphicsPollInput(2018));
    assert(GraphicsReadKey(1) == 333);
    for (int i = 0; i < 1000; i++) keyEvent(SDL_KEYDOWN, SDLK_RIGHT, 1);
    keyEvent(SDL_KEYUP, SDLK_RIGHT, 0);
    keyEvent(SDL_KEYDOWN, SDLK_RIGHT, 1);
    assert(GraphicsPollInput(2200));
    assert(!GraphicsCharsInBuffer());
    assert(GraphicsPollInput(5000) && !GraphicsCharsInBuffer());

    GraphicsXKey(1);
    for (int i=0; i<4; i++) {
        keyEvent(SDL_KEYDOWN, SDLK_RIGHT, 0);
        keyEvent(SDL_KEYUP, SDLK_RIGHT, 0);
    }
    assert(GraphicsPollInput(5010));
    assert(GraphicsReadKey(0) == 333 && !GraphicsCharsInBuffer());
    keyEvent(SDL_KEYDOWN, SDLK_LEFT, 0);
    keyEvent(SDL_KEYDOWN, SDLK_UP, 0);
    keyEvent(SDL_KEYUP, SDLK_UP, 0);
    assert(GraphicsPollInput(5020));
    assert(GraphicsReadKey(0) == 328 && !GraphicsCharsInBuffer());
    GraphicsXKey(0);
    keyEvent(SDL_KEYDOWN, SDLK_LEFT, 0);
    keyEvent(SDL_KEYDOWN, SDLK_UP, 0);
    keyEvent(SDL_KEYUP, SDLK_UP, 0);
    assert(GraphicsPollInput(5030));
    assert(GraphicsReadKey(0) == 331 && GraphicsReadKey(0) == 328);
    GraphicsXKey(1);

    // Taps shorter than a guest step remain single, ordered actions.
    keyEvent(SDL_KEYDOWN, SDLK_LEFT, 0);
    keyEvent(SDL_KEYUP, SDLK_LEFT, 0);
    keyEvent(SDL_KEYDOWN, SDLK_RETURN, 0);
    keyEvent(SDL_KEYDOWN, SDLK_DOWN, 0);
    assert(GraphicsPollInput(5100));
    assert(GraphicsReadKey(0) == 331);
    assert(GraphicsReadKey(0) == 13);
    assert(GraphicsReadKey(0) == 336);
    keyEvent(SDL_KEYDOWN, SDLK_UP, 0);
    keyEvent(SDL_KEYUP, SDLK_DOWN, 0);
    assert(GraphicsPollInput(5500) && GraphicsReadKey(0) == 328);
    assert(GraphicsPollInput(5500 + first) && GraphicsReadKey(0) == 328);

    SDL_Event focus = {0};
    focus.type = SDL_WINDOWEVENT;
    focus.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
    assert(SDL_PushEvent(&focus) == 1);
    assert(GraphicsPollInput(6200) && !GraphicsCharsInBuffer());
}

static void checkPixel(int x, int y, int color)
{
    int offset = (199 - y) * 2 * 640 + x * 4;
    for (int row = 0; row < 2; row++)
        for (int col = 0; col < 4; col++)
            assert(GraphicsFrame().pixels[offset + row * 640 + col] == (uint32_t)colortable[color]);
}

int main(void)
{
    assert(!GraphicsFrame().pixels);
    assert(GraphicsInit());
    GraphicsMode(0);
    GuestFrame frame = GraphicsFrame();
    assert(frame.pixels && frame.width == 640 && frame.height == 200);
    assert(frame.bytesPerRow == 640 * sizeof(uint32_t));
    inputTest();
    GraphicsMode(1);
    assert(GraphicsFrame().height == 400);
#ifdef STARFLT2
    static unsigned char vga[320*200], dac[768];
    vga[31999] = 1;
    dac[3] = 63;
    dac[5] = 21;
    GraphicsVGA(vga,dac,0x13);
    frame = GraphicsFrame();
    assert(frame.pixels[198*640+638] == 0xff0055 && frame.pixels[199*640+639] == 0xff0055);
    static unsigned char planes[4][65536];
    planes[0][0] = 0x80;
    planes[2][0] = 0x80;
    planes[1][7999] = 1;
    GraphicsVGA((unsigned char *)planes,NULL,0x0d);
    frame = GraphicsFrame();
    assert(frame.pixels[0] == 0xaa00aa && frame.pixels[399*640+639] == 0x00aa00);
    const unsigned char cga[] = {0,11,12,15};
    vga[0] = 0x1b;
    vga[8192] = 0xc0;
    GraphicsVGA(vga,cga,5);
    frame = GraphicsFrame();
    assert(frame.pixels[2] == 0x55ffff && frame.pixels[5] == 0xff5555);
    assert(frame.pixels[2*640] == 0xffffff);
#else
    static unsigned char memory[1048576];
    GraphicsPacked(1,memory);
    GraphicsPixel(0,199,8);
    GraphicsPixel(1,199,3);
    assert(memory[0xb8000] == 0x83);
    frame = GraphicsFrame();
    assert(frame.pixels[0] == 0xaaaaaa && !frame.pixels[1]);
    GraphicsPacked(2,memory);
    GraphicsPixel(0,198,6);
    assert(memory[0xba000] == 0x60);
    frame = GraphicsFrame();
    assert(frame.pixels[1280] == 0x00aaaa && frame.pixels[1282] == 0xaa00aa);
    GraphicsPacked(3,memory);
    assert(GraphicsFrame().pixels[1280] == 0xaa00aa);
    GraphicsHiddenPage(0x7000);
    GraphicsPixel(0,0,12);
    assert(memory[0x70000] == 0xc0);
    GraphicsHiddenPage(0);
    GraphicsPacked(4,memory);
    GraphicsPixel(0,199,8);
    frame = GraphicsFrame();
    assert(frame.width == 720 && frame.height == 348);
    assert(frame.pixels[74*720+40] == 0xffffff && !frame.pixels[74*720+41]);

    // Alternate single dots across the active image. The blank Hercules
    // border must stay outside the viewport, even after a resize.
    for (unsigned y=74; y<274; y++)
        memset(memory+0xb0000+y%4*8192+y/4*90+5,0xaa,80);
    unsigned before = GraphicsFingerprint();
    SDL_Window *window = GraphicsWindow();
    SDL_Renderer *renderer = SDL_GetRenderer(window);
    for (int w=640; w<=800; w+=160) {
        SDL_SetWindowSize(window,w,480);
        assert(GraphicsPresentFrame());
        int left = (w-640)/2;
        for (int y=0; y<480; y+=479) {
            SDL_Rect line = {0,y,w,1};
            uint32_t dots[800];
            assert(!SDL_RenderReadPixels(renderer,&line,SDL_PIXELFORMAT_RGB888,dots,sizeof dots));
            for (int x=0; x<w; x++)
                assert((dots[x]&0xffffff) == (x>=left && x<left+640 && !(x%2) ? 0xffffff : 0));
        }
    }
    // Ten source rows should occupy 24 output rows at 640x480.
    for (unsigned y=74; y<84; y++)
        memset(memory+0xb0000+y%4*8192+y/4*90+5,0xff,80);
    assert(GraphicsPresentFrame());
    SDL_Rect column = {81,0,1,480};
    uint32_t dots[480];
    assert(!SDL_RenderReadPixels(renderer,&column,SDL_PIXELFORMAT_RGB888,dots,sizeof(*dots)));
    for (int y=0; y<480; y++) assert((dots[y]&0xffffff) == (y<24 ? 0xffffff : 0));
    for (unsigned y=74; y<84; y++)
        memset(memory+0xb0000+y%4*8192+y/4*90+5,0xaa,80);
    assert(GraphicsFingerprint() == before);
    GraphicsMode(1);
#endif
    GraphicsClear(6);
    GraphicsSelectView(1);
    GraphicsClear(8);
    GraphicsPixel(0, 0, 2);
    GraphicsPixel(71, 119, 4);
    GraphicsPixel(72, 0, 7);
    GraphicsPixel(0, 120, 7);
    assert(GraphicsReadPixel(0, 0) == 2 && GraphicsReadPixel(71, 119) == 4);
    GraphicsSelectView(0);
    checkPixel(4, 72, 6);
    GraphicsShowView();
    checkPixel(4, 72, 2);
    checkPixel(75, 191, 4);
    checkPixel(50, 100, 8);
    checkPixel(3, 72, 6);
    checkPixel(76, 191, 6);
    checkPixel(4, 71, 6);
    checkPixel(75, 192, 6);
    for (int i = 0; i < 16; i++)
    {
        GraphicsPixel(i, 199, i);
        assert(GraphicsReadPixel(i, 199) == i);
    }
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
    assert(GraphicsPollInput(0));
    assert(GraphicsCharsInBuffer());
    assert(GraphicsCharsInBuffer());
    assert(GraphicsReadKey(0) == 331);
    checkPixel(0, 199, 6);
    GraphicsDeferPresentation();
    GraphicsClear(6);
    for (int i = 0; i < 500; i++) GraphicsUpdate();
    assert(GraphicsPresentFrame() == 1);
    assert(GraphicsPresentFrame() == 0);
    // Rendering at different host rates must leave guest pixels unchanged.
    unsigned fingerprint = 0;
    for (unsigned hz = 30; hz <= 120; hz *= 2) {
        GraphicsClear(0);
        unsigned presents = 0;
        for (unsigned ms = 0; ms < 1000; ms++) {
            GraphicsPlot(ms % 160, ms % 200, ms & 15, 1);
            GraphicsFlushPlots();
            if ((ms+1)*hz/1000 != ms*hz/1000) presents += GraphicsPresentFrame();
        }
        assert(presents == hz);
        if (hz == 30) fingerprint = GraphicsFingerprint();
        assert(fingerprint == GraphicsFingerprint());
    }
    GraphicsQuit();
    assert(!GraphicsFrame().pixels);
    return 0;
}
