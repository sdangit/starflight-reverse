#ifndef GRAPHICS_H
#define GRAPHICS_H

#include <stdint.h>

// Borrow the visible rows on the emulation thread until the next guest
// step, draw or shutdown. Packed 0x00RRGGBB words, top row first. Ignore
// the high byte when presenting. Both modes use a 4:3 display rectangle.
typedef struct {
    const uint32_t *pixels;
    unsigned width, height, bytesPerRow;
} GuestFrame;

GuestFrame GraphicsFrame(void);

    extern int colortable[16];

#ifdef STARFLT2
    void GraphicsSnapshot(const char *path);
    void GraphicsVGA(const unsigned char *screen, const unsigned char *dac, int mode);
#endif
    unsigned GraphicsFingerprint(void);
    int GraphicsInit(void);
#ifdef SDL
    struct SDL_Window *GraphicsWindow(void);
    void GraphicsDeferPresentation(void);
    int GraphicsPresentFrame(void);
    void GraphicsObserveInput(void (*observer)(unsigned, int));
    void GraphicsInput(unsigned milliseconds, int code);
    void GraphicsXKey(int installed);
    void GraphicsReplayInput(unsigned milliseconds);
#endif
    void GraphicsUpdate();
    void GraphicsWait();
    void GraphicsQuit();

    void GraphicsMode(int mode); // 0 = text, 1 = graphics
    void GraphicsPacked(unsigned monitor, unsigned char *memory);
    void GraphicsClear(int color);
    void GraphicsClearBuffer(int color);
    void GraphicsHiddenPage(unsigned segment);
    void GraphicsSelectView(int enabled);
    void GraphicsShowView(void);
    void GraphicsFlushPlots(void);
    void GraphicsTextCells(const unsigned char *page, unsigned first, unsigned count);
    void GraphicsLine(int x1, int y1, int x2, int y2, int color, int xormode);
    int GraphicsReadPixel(int x, int y);
    void GraphicsPlot(int x, int y, int color, int xormode);
    void GraphicsPixel(int x, int y, int color);
    void GraphicsBLT(int x1, int y1, int h, int w, const unsigned char *image, int color, int xormode);
    void GraphicsFillRect(int left, int bottom, int right, int top, int color);
    void GraphicsPageCopy(unsigned display, unsigned from, unsigned src,
                          unsigned to, unsigned dst, unsigned length);
    void GraphicsPortWrite(unsigned port, unsigned value);
    unsigned GraphicsPortRead(unsigned port);
    void GraphicsCopyBlock(int left, int top, int right, int bottom, int dstX, int dstY);
    int GraphicsPollInput(unsigned milliseconds);
    unsigned short GraphicsReadKey(int peek);
    int GraphicsCharsInBuffer();
    void GraphicsSave(char *filename);


#endif
