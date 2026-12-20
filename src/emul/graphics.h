#ifndef GRAPHICS_H
#define GRAPHICS_H

    extern int colortable[16];

#ifdef STARFLT2
    void GraphicsSnapshot(const char *path);
    void GraphicsVGA(const unsigned char *screen, const unsigned char *dac, int mode);
#endif
    void GraphicsInit();
    void GraphicsUpdate();
    void GraphicsWait();
    void GraphicsQuit();

    void GraphicsMode(int mode); // 0 = text, 1 = ega graphics
    void GraphicsClear(int color);
    void GraphicsText(char *s, int n);
    void GraphicsCarriageReturn();
    void GraphicsSetCursor(int x, int y);
    void GraphicsChar(unsigned char s);
    void GraphicsLine(int x1, int y1, int x2, int y2, int color, int xormode);
    void GraphicsPixel(int x, int y, int color);
    void GraphicsBLT(int x1, int y1, int h, int w, const unsigned char *image, int color, int xormode);
    void GraphicsFillRect(int left, int bottom, int right, int top, int color);
    void GraphicsPortRegion(int top, int restore);
    void GraphicsCopyBlock(int left, int top, int right, int bottom, int dstX, int dstY);
    unsigned short GraphicsGetChar();
    int GraphicsCharsInBuffer();
    void GraphicsSave(char *filename);


#endif
