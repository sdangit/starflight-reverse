#undef NDEBUG
#include <assert.h>
#include "../src/emul/call.h"
#include "../src/emul/graphics.h"
#include "../src/cpu/cpu.h"

static void word(unsigned op)
{
    assert(Call(op, op-2) == OK);
    assert(regsp == 0xf6f4);
}

static void console(void)
{
    // The startup banner begins on the last row and scrolls twice.
    const unsigned seg = 0xb800, di = 0x78c;
    Write16(di+0x18,seg);
    Write16(di+0x1e,0x4f18);
    Write16(di+0x20,0x0700);
    Write8(0x1000,'A');
    Write8(0x1001,'B');
    Write8(0x1002,'C');
    Push(0x1000); Push(24*160); Push(3); word(0x27f8);
    assert(Read16Long(seg,24*160+4)==0x0743);
    Push(1); word(0x2973);
    Push(0x0744); Push(24*160); word(0x29fc);
    Push(1); word(0x2973);
    const uint32_t *pixels = GraphicsFrame().pixels;
    unsigned ink[25] = {0};
    for (unsigned i=0; i<640*200; i++)
        if (pixels[i]) ink[i/(640*8)]++;
    for (int i=0; i<25; i++)
        assert(!!ink[i] == (i==22 || i==23));
    assert(Read16Long(seg,22*160+4)==0x0743);
    assert(Read16Long(seg,23*160)==0x0744);
    assert(Read16Long(seg,24*160)==0x0720);
    GraphicsMode(1);
}

static void maps(void)
{
    Write16(0x55f2,7);
    Push(6); Push(11); word(0x9097);
    assert(GraphicsReadPixel(6,11)==7 && GraphicsReadPixel(6,10)==7);
    Push(6); Push(11); word(0x9017);
    assert(GraphicsReadPixel(6,11)==0 && GraphicsReadPixel(6,10)==7);

    Write16(0x58cd,0x800);
    Write16(0x800,3);
    Push(16); Push(20); Push(4); Push(4); word(0x9081);
    assert(GraphicsReadPixel(16,20)==3 && GraphicsReadPixel(19,17)==3);
    assert(GraphicsReadPixel(20,20)==0 && GraphicsReadPixel(16,16)==0);

    Write16(0x5a65,80); Write16(0x5a6e,100); Write16(0x5a79,10);
    Write16(0x5a86,9); Write16(0x5a93,15);
    Write16(0x5745,159); Write16(0x575f,199);
    Write16(0x57d9,0x1000);
    Write16(0x90ec,0xbe7);
    assert(Call(0x90c3,0x90c1)==OK);
    assert(Pop()==110 && Pop()==86 && Pop()==90 && Pop()==74);
    word(0x90f9);
    assert(GraphicsReadPixel(86,100)==7 && GraphicsReadPixel(80,110)==7);
    assert(GraphicsReadPixel(80,100)==0 && GraphicsReadPixel(87,100)==0);
    Write16(0x5aa0,0xbe7);
    Write16(0x57ec,90); Write16(0x57f7,110);
    word(0x90f9); word(0x9055);
    assert(GraphicsReadPixel(80,100)==7 && GraphicsReadPixel(80,89)==0);

    // Maneuver past a planet on both sides of the 72 by 120 viewport.
    Write16(0x5745,71); Write16(0x575f,119);
    Write16(0x5a6e,60); Write16(0x5a79,48);
    Write16(0x57ec,12); Write16(0x57f7,108);
    for (int right=0; right<2; right++) {
        GraphicsClear(0);
        Write16(0x5a65,right ? 95 : -24);
        word(0x90f9); word(0x9055);
        assert(Read16(0x1000+2*12)==(right ? 0x4748 : 0xff00));
        for (int x=0; x<160; x++) {
            assert(!GraphicsReadPixel(x,12) && !GraphicsReadPixel(x,108));
            int visible = right ? (x>=67 && x<=71) : x<=4;
            assert(GraphicsReadPixel(x,60)==(visible ? 7 : 0));
        }
    }
    GraphicsClear(0);
    Write16(0x5745,159); Write16(0x575f,199);

    // Nonrectangular polygon, ascending left edge and descending right edge.
    Write16(0x569b,0x2000);
    Write16(0x5686,3);
    int points[] = {30,30,50,40,30,50};
    for (int i=0; i<6; i++) Write16(0x2000+2*i,points[i]);
    word(0x8891); word(0x9055);
    assert(GraphicsReadPixel(40,40)==7 && GraphicsReadPixel(31,40)==0);
    assert(GraphicsReadPixel(30,30)==7 && GraphicsReadPixel(50,30)==7);
}

static void regions(void)
{
    GraphicsClear(5);
    Write16(0x55e6,0xa000); Write16(0x55d8,0xa200);
    Write16(0x563a,0x2000); Write16(0x2000+2*197,80);
    Push(0); word(0xf0c1);
    GraphicsClear(3);
    Push(1); word(0xf0c1);
    assert(GraphicsReadPixel(0,197)==5 && GraphicsReadPixel(159,133)==5);
    assert(GraphicsReadPixel(0,198)==3 && GraphicsReadPixel(0,132)==3);
    Push(0xa000); Push(0); Push(0xa200); Push(0); word(0x8e4f);
    GraphicsClear(1);
    Push(0xa200); Push(0); Push(0xa000); Push(0); word(0x8e4f);
    assert(GraphicsReadPixel(0,197)==5 && GraphicsReadPixel(159,0)==3);

    // PORTMENU |EGA copies 18 rows. On load the guest has reconstructed
    // HBUF even if there has been no save-strip call in this process.
    Write16(0xebfc,100);
    Write16(0x2000+2*103,(199-103)*40);
    GraphicsPixel(20,100,9);
    Push(0); word(0xec7d);
    GraphicsFillRect(20,86,28,103,15);
    GraphicsPixel(4,85,9);
    Push(1); word(0xec7d);
    assert(GraphicsReadPixel(20,100)==9 && GraphicsReadPixel(28,86)==3);
    assert(GraphicsReadPixel(4,85)==9);

    // Draw on >HIDDEN, switch back to >DISPLAY, then SCR-RES.
    Write8(0x5da3,1);
    Push(0xa200); Push(0x5648); word(0x0be1);
    GraphicsClear(3);
    GraphicsPixel(8,197,9);
    GraphicsCopyBlock(8,197,10,197,9,197);
    assert(GraphicsReadPixel(9,197)==9 && GraphicsReadPixel(10,197)==3);
    Push(0xa000); Push(0x5648); word(0x0be1);
    assert(GraphicsReadPixel(9,197)==5);
    Push(0xa200); Push(0); Push(0xa000); Push(0); word(0x8e4f);
    assert(GraphicsReadPixel(9,197)==9 && GraphicsReadPixel(10,197)==3);

    Write16(0x586e,10); Write16(0x5863,20);
    Write16(0x5892,4); Write16(0x5887,2);
    Write16Long(0x8000,0,3);
    Write8Long(0x8000,2,2); Write8Long(0x8000,3,3); Write8Long(0x8000,4,3);
    Push(0x8000); Push(0); word(0xf220);
    assert(GraphicsReadPixel(11,20)==7 && GraphicsReadPixel(12,20)==3);
    assert(GraphicsReadPixel(10,19)==3 && GraphicsReadPixel(11,19)==7);
    Push(0x8000); Push(0); word(0xec0c);
    GraphicsClear(0);
    Push(0x8000); Push(1); word(0xf050);
    assert(GraphicsReadPixel(11,20)==7 && GraphicsReadPixel(12,20)==3);
    assert(GraphicsReadPixel(10,18)==0);
}

int main(void)
{
    InitCPU();
    regsp = 0xf6f4;
    assert(GraphicsInit());
    console();
    Push(0x1234); word(0x8d66);
    Push(0x11); word(0x16d9);
    assert(Read16(0x16b6)==0x1234);
    Push(0x192); Push(0xb40e); Push(9); word(0x138);
    Push(9); assert(Call(0x160,0x15e)==OK);
    assert(Pop()==0xb40e && Pop()==0x192);
    Push(2); Push(0x3ce); word(0xd56);
    Push(0x103); Push(0x3cf); word(0xd56);
    Push(0x3cf); assert(Call(0xd65,0xd63)==OK && Pop()==3);
    word(0x92ef);
    assert(GraphicsPortRead(0x3ce)==1 && GraphicsPortRead(0x3cf)==15);
    Write16(0x55f2,6); word(0x937b);
    assert(GraphicsPortRead(0x3ce)==0 && GraphicsPortRead(0x3cf)==6);
    Write8(0x92d1,0x30);
    Write16(0x55f2,4); Push(1); Push(1); word(0x9367);
    assert(GraphicsPortRead(0x3cf)==4 && GraphicsReadPixel(1,1)==4);
    GraphicsPortWrite(0x3ce,8);
    assert(GraphicsPortRead(0x3cf)==0x30);
    maps();
    regions();
    // Faults must unwind through the scheduler without terminating the host.
    Push(0xff);
    assert(Call(0x16d9,0x16d7)==ERROR);
    Write16(0x16b6,0x2200);
    Write16(0x16bc,0x2000);
    Write16(0x200e,0);
    Push(0x21);
    assert(Call(0x16d9,0x16d7)==ERROR);
    GraphicsQuit();
    return 0;
}
