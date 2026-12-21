#include "../reference_input.h"
#include<stdio.h>
#include<stdint.h>
#include<stdlib.h>
#include<string.h>

#include<time.h>
#include<sys/time.h>

#include"call.h"
#include "sf1_stack.h"
#include "sf1_geometry.h"
#include "sf1_divide.h"
#include "disk_trace.h"
#include"../cpu/cpu.h"
#include"fract.h"
#include"graphics.h"
#include "speaker.h"
#include"callstack.h"
#include"findword.h"
#include"../disasOV/global.h"

#ifdef SDL
#include "guest_time.h"
static GuestPit pit;
static int scheduled;
static unsigned planetWords;

unsigned Sf1PlanetWords(void) { return planetWords; }

// Only the two ORBIT-OV transitions. Normal rotation, the landing-site
// selector and the launch countdown keep the regular scheduler budget.
static void planetPhase(unsigned si, unsigned word)
{
    if (Read16(0x55a5) != 0x8186) return;
    const char *phase;
    if (si == 0xc3a9 && word == 0xf1b5) {
        phase = "descent"; planetWords = 34;
    } else if (si == 0xc3bc && word == 0xf385) {
        phase = "ascent"; planetWords = 147;
    } else if (!planetWords) return;
    else if (si == 0xf20f && word == 0xe725) {
        phase = "site"; planetWords = 35;
    } else if (si == 0xf211 && word == 0xeecf) {
        phase = "approach"; planetWords = 149;
    } else if (si == 0xf240 && word == 0xf19b) {
        phase = "landing"; planetWords = 156;
    } else if (si == 0xf389 && word == 0xf2b2) {
        phase = "climb"; planetWords = 149;
    } else if (si == 0xf38b && word == 0xf312) {
        phase = "globe"; planetWords = 44;
    } else if ((si == 0xc3ab || si == 0xc3be) && word == 0x83a8) {
        phase = "complete"; planetWords = 0;
    } else return;
    if (replaying) ReplayLog("planet-phase %s",phase);
}

int Sf1FluxActive(void) { return Read16(0x55a5) == 0x89fc; }

void Sf1Millisecond(void)
{
    scheduled = 1;
    // The intro music handler chains the original INT 1Ch handler.
    // Start delivering ticks only after (!SET) installs it.
    static int installed;
    unsigned vector = Read16Long(0, 0x70);
    unsigned segment = Read16Long(0, 0x72);
    if (segment == 0x192 && vector == 0x18e) installed = 1;
    if (segment == 0 || segment == 0xf000) installed = 0;
    if (PitMillisecond(&pit) && installed) ClockInterrupt(mem);
}
#endif

static void textCells(unsigned seg, unsigned first, unsigned count)
{
    if (seg == 0xb800 || seg == 0xb000)
        GraphicsTextCells(m + 16*seg, first, count);
}

unsigned int debuglevel = 0;

const unsigned short cs = 0x192;
const unsigned short ds = 0x192;

unsigned short int regdi = REGDI; // points to word "OPERATOR"
unsigned short int cx = 0x0;
unsigned short int dx = 0x0;


// ------------------------------------------------

unsigned short int inputbuffer[256];

void FillKeyboardBufferString(char *str)
{
  //printf("Interpret '%s'\n", str);
    int n = strlen(str);
    memset(inputbuffer, 0, sizeof(inputbuffer));
    for(int i=0; i<n; i++)
    {
        int c = str[i];
        if (c == 0xa) c = 0xd;
        inputbuffer[i] = c;
    }
    inputbuffer[n] = 0;
}

int KeyboardPending(void) { return inputbuffer[0] != 0; }

void FillKeyboardBufferKey(unsigned short c)
{
    memset(inputbuffer, 0, sizeof(inputbuffer));
    if (c == 0xa) c = 0xd;
    inputbuffer[0] = c;
    inputbuffer[1] = 0;
}

// ------------------------------------------------

void PrintCStack()
{
  int cxsp = Read16(0x54B0);
  int n = ((0x6398 - cxsp)&0xFF)/3;
  printf("=== CSTACK ===\n");
  for(int i=0; i<n+2; i++)
  {
    cxsp += 3;
    printf(" %i: 0x%06x\n", n-i-1, (Read8(cxsp+2)<<16) | Read16(cxsp));
  }
  printf("==============\n");
}
// ------------------------------------------------
void PrintCache()
{
  /*
  : .BUFSTUFF ( SEG -- )
    >R  I 0 L@ 6 .R
        I 2 LC@ 5 .R
        I 3 LC@ 5 .R
        R> 6 L@ OFFSET @ - 5 .R ;

  : .CACHE
    CR ."  C#   SEG   UPDATE  MT   BLK "
    CR ." LPREV:" LPREV @ .BUFSTUFF
    CR ." PREV :" PREV  @ .BUFSTUFF
    CR ." USE  :" USE   @ .BUFSTUFF
    #CACHE @ 0 DO CR I 5 .R  I 'CACHE ! [SEGCACHE] L@
                  .BUFSTUFF KEY DROP LOOP ;
  */
  // Logic from word .CACHE in disys.txt
  printf("C#     SEG    UPDATE MT   BLK\n");
  unsigned short seg = Read16(0x2c6c);
  printf("LPREV: 0x%04x 0x%02x   0x%02x 0x%04x\n", Read16Long(seg, 0), Read8Long(seg, 2), Read8Long(seg, 3), (unsigned short int)Read16Long(seg, 6)-Read16(0x2c79));
  seg = Read16(0x2c84);
  printf("PREV : 0x%04x 0x%02x   0x%02x 0x%04x\n", Read16Long(seg, 0), Read8Long(seg, 2), Read8Long(seg, 3), (unsigned short int)Read16Long(seg, 6)-Read16(0x2c79));
  seg = Read16(0x2cbe);
  printf("USE  : 0x%04x 0x%02x   0x%02x 0x%04x\n", Read16Long(seg, 0), Read8Long(seg, 2), Read8Long(seg, 3), (unsigned short int)Read16Long(seg, 6)-Read16(0x2c79));
  int ncache = Read16(0x09ef);
  for(int i=0; i<ncache; i++)
  {
    seg = Read16Long(Read16(0x2c9d), 2*i); // SEGCACHE:2*i
    printf("%5i  ", i);
    printf("0x%04x 0x%02x   0x%02x 0x%04x\n", Read16Long(seg, 0), Read8Long(seg, 2), Read8Long(seg, 3), (unsigned short int)Read16Long(seg, 6)-Read16(0x2c79));
  }

}


// ------------------------------------------------

int (*Sf1SaveComplete)(const unsigned char *, const unsigned char *);
unsigned char STARA[256000];
unsigned char STARB[362496];

static enum RETURNCODE HandleInterrupt(void)
{
    static int disktransferaddress_segment = -1;
    static int disktransferaddress_offset = -1;

    int i = 0;
    int interrupt = Pop();
    mem[0x16C9] = interrupt;
    int flags = Read16(0x16b4);
    int ax = Read16(0x16b6);
    int bx = Read16(0x16b8);
    cx = Read16(0x16ba);
    dx = Read16(0x16bc);
    int ds = Read16(0x16c4);
    int es = Read16(0x16c6);
    int tempdi = Read16(0x16c0);
    int tempsi = Read16(0x16c2);

    //printf("interrupt 0x%x with ax=0x%04x bx=0x%04x flags=%x es=0x%04x\n", interrupt, ax, bx, flags, es);

    if ((interrupt == 0x10) && ((ax>>8) == 0xF))
    {
        // get current video mode
        ax = 0x3;
    } else
    if (interrupt == 0x11)
    {
        // BIOS equipment word updated by W8D66
        ax = Read16Long(0, 0x410);
    } else
    if ((interrupt == 0x21) && ((ax>>8) == 0x0D))
    {
        // drive reset
    } else
    if ((interrupt == 0x21) && ((ax>>8) == 0x0F))
    {
        // open file
        ax = 0x0;
        Write8(tempdi, 0x3); // drive number
    } else
    if ((interrupt == 0x21) && ((ax>>8) == 0x10))
    {
        // close file
        ax = 0x0;
    } else
    if ((interrupt == 0x21) && ((ax>>8) == 0x1a))
    {
        // set disk transfer address
        //printf("  set disk transfer to 0x%04x:0x%04x\n", ds, dx);
        disktransferaddress_segment = ds;
        disktransferaddress_offset = dx;
        // set to 0x117B:0x0008
    } else
    if ((interrupt == 0x21) && ((ax>>8) == 0x19)) // get default drive
    {
        ax = 0x2;
    } else
    if (interrupt == 0x21 && ((ax >> 8) == 0x22 || (ax >> 8) == 0x21))
    {
        unsigned size = Read16(dx + 0x0e);
        unsigned block = Read16(dx + 0x21) | (Read8(dx + 0x23) << 16);
        unsigned disk = Read8(dx + 5);
        unsigned char *image = disk == 'A' ? STARA : STARB;
        unsigned limit = disk == 'A' ? sizeof STARA : sizeof STARB;
        unsigned address = (unsigned)disktransferaddress_segment * 16 + disktransferaddress_offset;
        if ((disk != 'A' && disk != 'B') || !size || block > (limit - size) / size ||
            disktransferaddress_segment < 0 || address > sizeof m - size)
        {
            fprintf(stderr, "Invalid DOS transfer disk=%02x block=%u size=%u DTA=%x\n",
                    disk, block, size, address);
            return ERROR;
        }
        unsigned offset = block * size;
        if ((ax >> 8) == 0x22)
        {
            TraceDiskWrite(disk == 'A' ? "STARA.COM" : "STARB.COM", offset, size,
                           image + offset, m + address);
            memcpy(image + offset, m + address, size);
        }
        else memcpy(m + address, image + offset, size);
        ax = 0;
    } else
    if ((interrupt == 0x21) && ((ax>>8) == 0x11)) // find first file
    {
        // Search for first entry using FCB
        //printf("  Load ");
        //for(i=0; i<11; i++) printf("%c", mem[dx+1+i]);
        //printf("\n");

        // file found
        ax = 0x0;
    } else
    if ((interrupt == 0x21) && ((ax>>8) == 0x4A))
    {
        // modify allocated memory block
        //printf("modify allocated memory block: segment=0x%04x new size=0x%04x\n", es, bx);
        ax = 0x1FE;
        bx = bx;
        //for(i=0xFFD0; i<0x10000; i++) mem[i] = 0x0;
    } else
    if ((interrupt == 0x21) && ((ax>>8) == 0x29))
    {
        // Parse a Filename for FCB
        //printf("  ds:si 0x%x:0x%x\n", ds, tempsi);
        //printf("  es:di 0x%x:0x%x\n", es, tempdi);
        //printf("  Load ");
        //for(i=0; i<11; i++) printf("%c", mem[tempsi+i]);
        //printf("\n");
        for(i=0; i<5; i++) mem[tempdi+i+1] = mem[tempsi+i]; // STARA or STARB
        mem[tempdi+0x0] = 0x0; // drive number
        // filesize
        if (mem[tempsi+4] == 'B')
        {
            // 354 kB
            mem[tempdi+0x10] = 0x00;
            mem[tempdi+0x11] = 0x88;
            mem[tempdi+0x12] = 0x05;
            mem[tempdi+0x13] = 0x00;

        } else
        {
            // 256 kB
            mem[tempdi+0x10] = 0x00;
            mem[tempdi+0x11] = 0xE8;
            mem[tempdi+0x12] = 0x03;
            mem[tempdi+0x13] = 0x00;
        }

        ax = 0;
        bx = 0;
    } else
    {
        fprintf(stderr, "Unsupported INT %02x AX=%04x SI=%04x\n", interrupt, ax, regsi);
        return ERROR;
    }
    Write16(0x16b4, flags); //flags
    Write16(0x16b6, ax);
    Write16(0x16b8, bx);
    Write16(0x16ba, cx);
    Write16(0x16bc, dx);
    Write16(0x16c0, tempdi);
    Write16(0x16c4, ds);
    Write16(0x16c6, es);
    return OK;
}

void XCHG(unsigned short *a, unsigned short *b)
{
    unsigned short temp = *a;
    *a = *b;
    *b = temp;
}

void ParameterCall(unsigned short bx, unsigned short addr)
{
    // call word 0x1649;
    //printf("Parametercall addr=%04x, si=%04x bx=%04x content=0x%04x\n", addr, regsi, bx+2, Read16(bx+2));

    regbp -= 2;
    Write16(regbp, regsi);
    DefineCallStack(regbp, 1);

    // next address after the call contains forth code, so change pointer
    Push(addr+3);
    regsi = Pop();

    bx += 2; // push address of variable in the overlays
    Push(bx);
}


void LXCHG16(unsigned short es, unsigned short bx, unsigned short ax) //  "{LXCHG}"
{
    unsigned short cx = Read16Long(es, bx);
    unsigned short temp = Read16Long(es, ax);
    Write16Long(es, ax, cx);
    Write16Long(es, bx, temp);
// 0x2f36: push   cx
// 0x2f38: mov    cx,es:[bx]
// 0x2f3a: xchg   ax,bx
// 0x2f3d: xchg   es:[bx],cx
// 0x2f3f: xchg   ax,bx
// 0x2f42: mov    es:[bx],cx
// 0x2f44: pop    cx
// 0x2f45: ret
}

void LXCHG8(unsigned short es, unsigned short bx, unsigned short ax)
{
    unsigned short cx = Read8Long(es, bx);
    unsigned short temp = Read8Long(es, ax);
    Write8Long(es, ax, cx&0xFF);
    Write8Long(es, bx, temp&0xFF);
// 0x49cc: mov    cl,es:[bx]
// 0x49ce: xchg   ax,bx
// 0x49d1: xchg   es:[bx],cl
// 0x49d3: xchg   ax,bx
// 0x49d6: mov    es:[bx],cl
}


static int useToolNames;

void EnableToolNames(void)
{
    useToolNames = 1;
}

void Find() // "(FIND)"
{
    unsigned short bx = Pop(); // first name field in the live vocabulary
    unsigned short cx = Pop(); // counted search string
    if (useToolNames) {
        // The patched developer prompt uses aliases for stripped names.
        int n = Read8(cx);
        int word = n ? FindWordByName((char*)&mem[cx+1], n) : 0x253e;
        if (word) {
            Push(word);
            Push(n ? 0x80 + n : 0xc0);
            Push(1);
            return;
        }
    }

    Push(regsi);
    Push(regdi);
    unsigned char al, ah;
    unsigned char dl, dh;
    dl = 0x3F;
    dh = 0x7F;
    //printf("first vocabulary entry address=%x\n  word to search at address=%x\n", bx, cx);

    while(1)
    {
        //printf("0x%04x\n",bx);
        if (bx == 0) // word is not found, return 0
        {
            //printf("  word not found\n");
            //x1859:
            regdi = Pop();
            regsi = Pop();
            Push(0);
            return;
        }

        // x182A:
        regsi = cx;
        regdi = bx;
        al = Read8(regsi);  // get number of letters of word to search
        regsi++;
        ah = Read8(regdi) & dl; // get number of letters in word

        if (ah != al) // length don't match, go to next word entry
        {
            //1822:
            bx -= 2;
            bx = Read16(bx);
            continue;
        }
        x1837:
        do
        {
            regdi++;
            al = Read8(regsi);
            regsi++;
            ah = Read8(regdi);
            //printf("find %c at 0x%04x\n", (ah)&0x7F, di);
            ah = ah ^ al;

        } while(ah == 0);

        ah = ah & dh;
        if (ah != 0) // doesn't match, go to next word entry
        {
            bx -= 2;
            bx = Read16(bx);
            continue;
        }
        //0x1843:
        unsigned short ax = regdi;
        regdi = Pop();
        regsi = Pop();
        ax += 3;
        Push(ax);
        dl = Read8(bx);
        dh = ah;
        Push(dl);
        Push(1);
        //printf("  word found at bx=0x%04x ax=0x%04x dl=0x%04x\n", bx, ax, (dh<<8)|dl);
        return;
    }
}


enum RETURNCODE Call(unsigned short addr, unsigned short bx)
{
    unsigned short i;
    enum RETURNCODE ret;

    // bx contains pointer to WORD
    if ((regsp < FILESTAR0SIZE+0x100) || (regsp > (0xF6F4)))
    {
        fprintf(stderr, "Error: stack pointer in invalid area: sp=0x%04x\n", regsp);
        PrintCallstacktrace(bx);
        return ERROR;
    }
    switch(addr)
    {
        // DOES> words. Each body starts immediately after CALL 1649.
        case 0x1ab5: // vocabularies
        case 0xb869: // behavior / communication modifiers
        case 0xe211: // combat coordinates
        case 0xe2db: // HP-OV
        case 0xe312: // cards
        case 0xe90b: // atmosphere
        case 0xe963: // possibilities
        case 0xee6d: // damage
            ParameterCall(bx, addr);
            break;

        case 0x0ed8: Push(regbp); break; // RP@
        case 0x1047: Push(Pop() << 2); break;
        case 0x1548: regsi = Read16(regsi) + 2; break; // (;VIA)
        case 0x4910: // 2^N via RCL with carry set
        {
            int count = ((Pop() + 1) & 31) % 17;
            Push(count ? 1 << (count - 1) : 0);
            break;
        }
        case 0x95be: // SHL-BIT
        {
            int bit = Pop() & 1;
            Push((Pop() << 1) | bit);
            break;
        }
        case 0x8d66: Write16Long(0, 0x410, Pop()); break; // BIOS equipment
        case 0x0bbf: // @L
        case 0x0bf1: // !L
        case 0x0c71: // C!L
        case 0x0ca7: // C@L
        {
            unsigned seg = (Pop() & 15) << 12;
            unsigned offset = Pop();
            if (addr == 0x0bbf || addr == 0x0ca7)
                Push(FarRead(seg, offset, addr == 0x0bbf));
            else
                FarWrite(seg, offset, addr == 0x0bf1, Pop());
            break;
        }
        case 0x4bd9: // L1.5@
        {
            unsigned offset = Pop();
            unsigned seg = Pop();
            Push(FarRead(seg, offset, 1));
            Push(FarRead(seg, offset + 2, 0));
            break;
        }
        case 0x0ce4: // CMOVE>
        case 0x48dc: // <LCMOVE
        {
            unsigned n = Pop();
            uint16_t dst = Pop();
            unsigned to = addr == 0x48dc ? Pop() : (mem-m) >> 4;
            uint16_t src = Pop();
            unsigned from = addr == 0x48dc ? Pop() : (mem-m) >> 4;
            if (addr == 0x48dc) Write16(0x48c6, regsi);
            while (n) {
                --n;
                FarWrite(to, dst+n, 0, FarRead(from, src+n, 0));
            }
            break;
        }
        case 0x29e1: Push(FarRead(Read16(regdi+0x18), Pop(), 0)); break;
        case 0x2a18: // VFILL
        case 0x2a36: // VMOVE
        case 0x2a5f: // VMOVE- starts at the supplied end addresses
        {
            unsigned seg = Read16(regdi+0x18);
            int step = addr == 0x2a5f ? -2 : 2;
            unsigned value = addr == 0x2a18 ? Pop() : 0;
            unsigned n = Pop();
            uint16_t dst = Pop();
            uint16_t src = addr == 0x2a18 ? 0 : Pop();
            for (; n; n--, dst += step, src += step)
                FarWrite(seg, dst, 1, addr == 0x2a18 ? value : FarRead(seg, src, 1));
            textCells(seg,0,80*25);
            break;
        }
        case 0x39ee: // MATCH resumes after the mismatching byte
        {
            unsigned len = Pop();
            unsigned pattern = Pop();
            unsigned size = Pop();
            unsigned start = Pop(), pos = 0;
            while (len && size - pos >= len) {
                unsigned j = 0;
                while (j < len && Read8(start+pos+j) == Read8(pattern+j)) ++j;
                if (j == len) break;
                pos += j+1;
            }
            int found = len && size - pos >= len;
            Push(found);
            Push(found ? pos+len-1 : size);
            break;
        }

        // FRACT-OV uses SP for its local frame and temporary array.
        case 0xead1: Write16(0xeacd, regsp); break;
        case 0xeadc: regsp += 14; Write16(0xeacd, regsp); break;
        case 0xeaea: Push(Read16(Read16(0xeacd) + Pop())); break;
        case 0xeaf8:
            bx = Read16(0xeacd) + Pop();
            Write16(bx, Pop());
            break;
        case 0xed34:
            Write16(0xed30, regsp);
            bx = Pop();
            regsp -= 2*bx;
            break;
        case 0xed44:
            bx = Pop();
            regsp += 2*bx;
            break;
        case 0xed50: Push(Read16(Read16(0xed30) - 2*Pop())); break;
        case 0xed62:
            bx = Read16(0xed30) - 2*Pop();
            Write16(bx, Pop());
            break;
        case 0xee65: // PUSH-POLY
        {
            unsigned seg = Read16(Read16(0x5da3) & 1 ? 0x52b3 : 0x55d8);
            bx = Pop();
            Push(FarRead(seg, bx+1, 1));
            Push(FarRead(seg, bx+3, 1));
            Push(FarRead(seg, bx, 0));
            break;
        }
        case 0xee96: // POP-POLY
        {
            unsigned seg = Read16(0x5144);
            bx = Read16(0xed7d);
            FarWrite(seg, bx, 0, Pop());
            FarWrite(seg, bx+3, 1, Pop());
            FarWrite(seg, bx+1, 1, Pop());
            Write16(0xed7d, bx+5);
            break;
        }
        case 0xeec2: regsp += 6; break;
        case 0xeecc: Push(Read16(regsp) == Read16(0xed81)); break;
        case 0xeee5: Push(0); Push(0x404); Push(Read16(0xed81)); break;

        // ORBIT-OV
        case 0xdf02: Write16(0xdc20, regsp); break;
        case 0xdd2c:
        {
            unsigned v = Pop();
            unsigned u = Pop();
            Write16(0xdc24, v);
            Write16(0xdc28, u);
            if (u > 4 || v > 4) return ERROR;
            bx = Read16(0xdc20);
            Push(Quarter(Quarter(Read16(bx+14), Read16(bx+10), u),
                         Quarter(Read16(bx+2), Read16(bx+6), u), v));
            Push(Quarter(Quarter(Read16(bx+12), Read16(bx), v),
                         Quarter(Read16(bx+8), Read16(bx+4), v), u));
            break;
        }
        case 0xdf13: // C*/ signed byte product and quotient
        {
            int d = (int8_t)Pop();
            int b = (int8_t)Pop();
            int a = (int8_t)Pop();
            Push(Sf1Divide(a*b, d, INT8_MIN, INT8_MAX).quotient);
            break;
        }
        case 0xe16b: // translate, rotate, project
        case 0xe1b6:
        case 0xe228:
            TransformPoints(addr);
            break;
        case 0xe48c:
            for (int j = 12; j >= 0; j -= 4) {
                Write16(0xdc38+j, Pop());
                Write16(0xdc3a+j, Pop());
            }
            break;
        case 0xe4aa: regsp += 16; break;

        case 0x0d56: // P! (GAME-OV programs the Tandy palette)
            bx = Pop();
            GraphicsPortWrite(bx, Pop());
            break;
        case 0x0d65: Push(GraphicsPortRead(Pop())); break;
        case 0x92ef: // S/RON
            GraphicsPortWrite(0x3ce,1);
            GraphicsPortWrite(0x3cf,15);
            break;
        case 0x9841: // BUFFERXY
        {
            unsigned sy = Pop() & 31;
            unsigned sx = Pop() & 31;
            unsigned y = (uint16_t)(Pop()-Read16(0x4e53)+1);
            unsigned x = (uint16_t)(Pop()-Read16(0x4e49));
            Push((x << sx)+Read16(0x595d));
            Push((y << sy)+Read16(0x596b)-1);
            break;
        }
        case 0xe8f3: // CBLTP (MOVE-OV)
        case 0xefd9: // CBLTP (MAPS-OV)
            Write16(0x5863, Pop()+3);
            Write16(0x586e, Pop()+6);
            Write16(0x5892, 4);
            Write16(0x5887, 6);
            Write16(0x589d, addr-14);
            Write16(0x58aa, ds);
            break;
        case 0x9017: // LXPLOT always uses XOR
        case 0x9097: // SQLPLOT draws a vertical pair
        {
            int y = (int16_t)Pop();
            int x = (int16_t)Pop();
            GraphicsPlot(x,y,Read16(0x55f2),addr == 0x9017);
            if (addr == 0x9097) GraphicsPlot(x,y-1,Read16(0x55f2),0);
            break;
        }
        case 0x9081: // TILEFILL
        {
            int width = Pop();
            int height = Pop();
            int y = (int16_t)Pop();
            int x = Pop() & (width == 8 ? 0xfffc : 0xfe);
            int bottom = y-height+1;
            Write16(0x57ce, bottom);
            if (width != 8) {
                Write16(0x57b7,x);
                Write16(0x57c2,x+width-1);
                Write16(0x57ce,y+1);
            }
            GraphicsFillRect(x,bottom,x+width-1,y,Read8(Read16(0x58cd)));
            break;
        }
        case 0xf220: // .RUNBIT
        {
            unsigned offset = Pop();
            unsigned seg = Pop();
            unsigned count = FarRead(seg,offset,1);
            int width = Read16(0x5892);
            int start = (int16_t)Read16(0x586e), x = start, y = (int16_t)Read16(0x5863);
            Write16(0x58aa,seg);
            Write16(0x562e,offset+2);
            Write16(0x5625,start+width);
            if (!width) return ERROR;
            for (unsigned j = 0; j < count; j++) {
                unsigned run = FarRead(seg,offset+2+j,0);
                if (!(j & 1))
                    for (unsigned k = 0; k < run; k++) {
                        int pos = x-start+k;
                        GraphicsPixel(start+pos%width,y-pos/width,Read16(0x55f2));
                    }
                x += run;
                y -= (x-start)/width;
                x = start+(x-start)%width;
            }
            Write16(0x561c,x);
            Write16(0x5613,y);
            GraphicsUpdate();
            break;
        }
        case 0xec0c: // packed (|REGION) in PORTMENU-OV
        case 0xf050: // and SITE-OV
        {
            unsigned restore = Pop();
            unsigned seg = Pop();
            Write16(0x561c,restore);
            unsigned w = 4*(Read16(0x5892)/4+2);
            int h = Read16(0x5887);
            int left = Read16(0x586e) & ~1;
            int bottom = (int16_t)Read16(0x5863)-h+1;
            if (w*h > 131072u) return ERROR;
            for (int j = 0; j < h; j++)
                for (unsigned k = 0; k < w; k+=2) {
                    int x = left+k, y = bottom+j;
                    unsigned off = (j*w+k)/2;
                    if (restore) {
                        unsigned pair = FarRead(seg,off,0);
                        GraphicsPixel(x,y,pair>>4);
                        GraphicsPixel(x+1,y,pair&15);
                    } else {
                        unsigned pair = GraphicsReadPixel(x,y)*16+GraphicsReadPixel(x+1,y);
                        FarWrite(seg,off,0,pair);
                    }
                }
            break;
        }
        case 0xf0c1: // |EGA saves the 65 rows under the site crosshair
        {
            int restore = Pop() & 1;
            unsigned offset = Read16(Read16(0x563a)+2*197);
            unsigned display = Read16(0x55e6), hidden = Read16(0x55d8);
            GraphicsPageCopy(display, restore ? hidden : display, offset,
                             restore ? display : hidden, offset, 0xa28);
            break;
        }
        case 0x8e4f:
        {
            unsigned dst = Pop();
            unsigned to = Pop();
            unsigned src = Pop();
            unsigned from = Pop();
            GraphicsPageCopy(Read16(0x55e6),from,src,to,dst,0x2000);
            break;
        }

        // --- call functions ---

        case 0x224c: // call
#ifdef SDL
            if (scheduled && (planetWords || bx == 0xf1b5 || bx == 0xf385))
                planetPhase(regsi - 2, bx);
#endif
            // GAME-OV SAVEGAME calls WEB21 after flushing and unmounting
            // both disks. Publish before showing GAME SAVE COMPLETE.
            if (bx == 0xeb1f && regsi == 0xee5f && Read16(0x55a5) == 0x8f71 &&
                Sf1SaveComplete && !Sf1SaveComplete(STARA, STARB)) return ERROR;
            bx += 2;
            regbp -= 2;
            Write16(regbp, regsi);
            regsi = bx;
            DefineCallStack(regbp, 1);
        break;

        case 0x1692: // "EXIT"
            regsi = Read16(regbp);
            regbp += 2;
        break;

        // --- branching ---
        case 0x1662: regsi += Read16(regsi); break; // BRANCH
        case 0x15FC: if (Pop() == 0) regsi += Read16(regsi); else regsi+=2; break; // 0BRANCH


        // --- callstack operations mainly for loops ---

        case 0x0E52: Push(Read16(regbp+0)); break; // "I"
        case 0x0E62: Push(Read16(regbp+2)); break; // "I'"
        case 0x0E70: Push(Read16(regbp+4)); break; // "J"

        // ---- call stack operations ---

        case 0x0EA4: Push(Read16(regbp+0)); break; // "R@"
        case 0x0E92: // "R>" pop variables from the callstack
            Push(Read16(regbp));
            regbp += 2;
        break;

        case 0xDB6: // ">R" push variables on the callstack
            bx = Pop();
            regbp -= 2;
            Write16(regbp, bx);
            DefineCallStack(regbp, 0);
        break;

        // ------------------------------

        case 0x3A39: // "@EXECUTE"
            bx = Read16(Pop()) - 2;
            //printf("jump to %x\n", bx);
            ret = Call(Read16(bx), bx);
            if (ret != OK) return ret;
        break;

        case 0x1675: // "CFAEXEC"
            bx = Pop();
            //printf("jump to %x\n", bx);
            ret = Call(Read16(bx), bx);
            if (ret != OK) return ret;
            break;

        case 0x1684: // "EXECUTE"
            bx = Pop() - 2;
            //printf("execute %s\n", FindWord(bx+2, -1));
            ret = Call(Read16(bx), bx);
            if (ret != OK) return ret;
        break;

        case 0x17B7: // Exec function pointers "CREATE" "TYPE", "CALL", "ABORT" "PAGE", ...
        {
            // FORTHOUGHT resolves the current user vector at execution time.
            // Newly defined words need no entry in the disassembler dictionary.
            uint16_t slot = Read16(bx + 2);
            uint16_t target = Read16(regdi + slot);
            bx = target - 2;
            if (slot == 0x6e) { // TYPE
                unsigned n = Read16(regsp);
                unsigned offset = Read16(regsp+2);
                for (unsigned i = 0; i < n; i++) putchar(Read8(offset+i));
            }
            // Terminal echo only. Render the guest's video writes below.
            if (target == 0x26ee) { // (CR)
                putchar('\n');
            } else if (target == 0x2731) { // (EMIT)
                putchar(Read16(regsp));
            } else if (target == 0x25d7 && !inputbuffer[0]) { // (KEY)
                regsi -= 2;
                return INPUT;
            }
            ret = Call(Read16(bx), bx);
            if (ret != OK) return ret;
        }
        break;

        case 0x21c9: // Check the OPERATOR stack bounds, including signed overflow.
        {
            int space = (int16_t)Read16(0xa0b) + (int16_t)Read16(regdi+4);
            if (space < INT16_MIN || space > INT16_MAX ||
                (uint16_t)space > regsp || regsp > Read16(regdi))
                return Call(0x224c, 0xb10); // original empty/full stack path
            break;
        }

        case 0x16a3: // "GO"
            bx = Pop();
            printf("jump to %x. Either stop (0x0) or restart (0x100)\n", bx);
            return EXIT;
        break;

        case 0x174C: Write16(regbp+2, Read16(regbp)); break; // "(LEAVE)"
        case 0x0EC8: regbp = Read16(regdi+2); break; // RP!

        case 0x83f8: // all overlays
            printf("Load overlay '%s'\n", FindWord(bx+2, -1));
            ParameterCall(bx, 0x83f8);
            break;
        case 0x5275: ParameterCall(bx, 0x5275); break; // "OVT" "IARRAYS"
        case 0x4ef5: ParameterCall(bx, 0x4ef5); break; // "BLACK DK-BLUE DL-GREE GREEN RED VIOLET BROWN ... WHITE"
        case 0x6ec1: ParameterCall(bx, 0x6ec1); break; // ":TIMEST :SIGNAT :CKSUM :SAVE :VERSIO"
        case 0x3aec: ParameterCall(bx, 0x3aec); break; // D@ V= C= <OFF> <ON> <BLOCK>
        case 0x3b68: ParameterCall(bx, 0x3b68); break; // "(2C:) NULL 0. VANEWSP IROOT .... *EOL"
        case 0x4a96: ParameterCall(bx, 0x4a96); break; // "CASE:"
        case 0x4a4f: ParameterCall(bx, 0x4a4f); break; // "CASE"
        case 0xeca2: ParameterCall(bx, 0xeca2); break; // in PL-SET Overlay
        case 0xe114: ParameterCall(bx, 0xe114); break; // in LP Overlay
        case 0xe2cf: ParameterCall(bx, 0xe2cf); break; // in LP Overlay
        case 0xe4f0: ParameterCall(bx, 0xe4f0); break; // in LP Overlay
        case 0xf0cc: ParameterCall(bx, 0xf0cc); break; // in STORM-OV
        case 0xe940: ParameterCall(bx, 0xe940); break; // in VITA-OV
        case 0xe555: ParameterCall(bx, 0xe555); break; // in HP-OV
        case 0xe420: ParameterCall(bx, 0xe420); break; // in HP-OV
        case 0xea73: ParameterCall(bx, 0xea73); break; // in SENT-OV
        case 0x4e00: ParameterCall(bx, 0x4e00); break; // Arrays
        case 0x744d: ParameterCall(bx, 0x744d); break; // "INST-SI" "INST-PR" "%NAME" "PHR-CNT" "TEXT-CO" "PHRASE$" ...
        //case 0x1AB5: ParameterCall(bx, 0x1AB5); break; // "FORTH MUSIC IT-VOC MISC-"
        case 0x7227: // FILE-NAME and related parameter words
        case 0x73ea: // field load
        {
            // Directory names are diagnostic metadata. The guest body
            // performs its own field/file checks using live guest memory.
            unsigned file = Read16(addr == 0x7227 ? regsp : 0x548f);
            const char *name = FindDirectoryName(file);
            printf("Load data '%s' file=%u record=%u SI=%04x\n",
                   name ? name : "unknown", file, Read16(0x549d), regsi);
            ParameterCall(bx, addr);
            break;
        }

        case 0x8A2D: // calculate memory offset for given coordinates. Interleaved CGA rows.
        {
            unsigned short ax = Pop() >> 1;
            bx = 199 - Pop();
            if (bx & 1)
            {
                ax += 0x2000;
                bx &= 0x00FE; // remove lower bit
            }
            Push(bx * 40 + ax);
        }
        break;

        case 0x25D7: // "KEY" read keyboard endless loop, executed by "0x17B7"
        {
            //printf("key %i\n", inputbuffer[0]);
            // 1. either low byte ascii, high byte 0
            // 2. or low byte scancode, high byte 1
            if (inputbuffer[0] == 0)
            {
                //regsi -= 2;
                Push(0);
                return INPUT;
            }
#ifdef SDL
            if (replaying && getenv("SF_VIDEO_TRACE") && !Read8(0x5da3)) {
                int herc = Read16(0x584a) == 4;
                ReplayLog("packed-before-key %08x",ReplayHash(m+(herc ? 0xb0000 : 0xb8000),
                                                               herc ? 32768 : 16384));
            }
            ReplayLog("consume %u", inputbuffer[0]);
#endif
            Push(inputbuffer[0]);
            for(int i = 0; i < 256-1; i++)
                inputbuffer[i] = inputbuffer[i+1];
        }
        break;

        case 0x25bc: // "(?TERMINAL)" keyboard check buffer
            if (inputbuffer[0] != 0)
            {
                Push(1);
            } else
            {
                Push(GraphicsCharsInBuffer());
            }
        break;

        case 0x1D29: Push(bx+2); break; // get pointer to variable or table

        case 0x2214: Push(Read16(bx+2)); break; // get constant

        case 0x175F: // read constant "LIT"
        {
            Push(Read16(regsi));
            regsi += 2;
        }
        break;

        case 0x1618: // read constant "2LIT"
            Push(Read16(regsi));
            regsi += 2;
            Push(Read16(regsi));
            regsi += 2;
        break;

        case 0xC3A: // 2@
            bx = Pop();
            Push(Read16(bx+2));
            Push(Read16(bx));
            //printf("read address %x:%x\n", Read16(bx+2), Read16(bx));
        break;

        case 0xC24: // 2!_2
        {
            bx = Pop();
            unsigned short ax = Pop();
            cx = Pop();
            Write16(bx, ax);
            Write16(bx+2, cx);
        }
        break;

        case 0x30a8: // "ADVANCE>DEF"
        {
            //printf("Advance>def %i\n", Read16(regsp));
            unsigned short ax = Pop();
            if (ax != 0)
            {
                bx = ax - 2;
                LXCHG16(Read16(0x2C04), bx, ax); // BLKCACHE
                LXCHG16(Read16(0x2C9D), bx, ax); // SEGCACHE
            }
        }
        break;

        case 0x4D5C:  // Get segment:offset in array
        {
          unsigned short ax;
          // get Segment
          bx = Pop()+6;
          ax = Read16(bx);

          // get size of array or pointer to pointer array
          bx -= 2;
          cx = Read16(bx);
          bx = cx;

          cx = Pop() << 1;
          bx += cx;
          cx = Read16Long(ax, bx);
          cx += Pop();
          Push(ax);
          Push(cx);

// 0x4d5c: pop    bx
// 0x4d5d: add    bx,06
// 0x4d60: mov    ax,[bx]
// 0x4d62: sub    bx,02
// 0x4d65: mov    cx,[bx]
// 0x4d67: mov    bx,cx

// 0x4d69: pop    cx
// 0x4d6a: shl    cx,1
// 0x4d6c: add    bx,cx

// 0x4d6e: push   ds
// 0x4d6f: mov    ds,ax
// 0x4d71: mov    cx,[bx]
// 0x4d73: pop    ds
// 0x4d74: pop    dx
// 0x4d75: add    cx,dx
// 0x4d77: push   ax
// 0x4d78: push   cx
        }
        break;

        case 0x4DA4: // "!OFFSET" sets 2D array pointers for faster access, like in C
        {
            unsigned short ax;
            bx = Pop();
            int tempsi = Read16(bx);
            int tempcx = Read16(bx+2);
            int tempbp = Read16(bx+4);
            unsigned short es = Read16(bx+6);
            int tempdi = (tempcx<<1)+tempbp;
            do
            {
                ax = tempsi*tempcx;
                Write16Long(es, tempdi, ax);
                tempdi-=2;
                tempcx--;
            } while(tempcx != 0);
            ax = 0;
            Write16Long(es, tempdi, ax);
        }
        break;

        case 0x160:  // "(!OLD)" read interrupt vector table
            bx = Pop();
            Push(Read16Long(0, bx*4+2));
            Push(Read16Long(0, bx*4));
        break;

        case 0x138: // "(!SET)" // write interrupt vector table
        {
            bx = Pop();
            unsigned short ax = Pop();
            cx = Pop();
            Write16Long(0, bx*4+0, ax);
            Write16Long(0, bx*4+2, cx);
#ifdef SDL
            if (bx == 9) GraphicsXKey(cx == cs && ax == 0xb40e);
            if (bx == 9 && replaying) ReplayLog("keyboard-vector %04x:%04x", cx, ax);
#endif
        }
        break;

        case 0x14BD: // "DIGIT"
        {
            uint8_t base = Pop();
            uint16_t ch = Pop();
            unsigned digit = ch & 0xff;
            // The guest subtracts 7 above '9', then rejects the gap before 'A'.
            if (digit < '0' || (digit > '9' && digit < 'A')) {
                Push(0);
                break;
            }
            digit -= digit <= '9' ? '0' : 'A' - 10;
            if (digit >= base) {
                Push(0);
                break;
            }
            Push(digit);
            Push((ch & 0xff00) | 1); // MOV AL,01 preserves AH
        }
        break;

        case 0x22AB: // ENCLOSE
        {
            unsigned short ax = Pop() & 0xFF;
            bx = Pop();
            //printf("enclose at ax:0x%04x bx:0x%04x\n", ax, bx);
            //printf("%c%c%c%c%c\n", mem[bx+0], mem[bx+1], mem[bx+2], mem[bx+3], mem[bx+4], mem[bx+5]);
            Push(bx);
            dx = 0xFFFF;
            bx--;

            // check for spaces
            x22b4:
                bx++;
                dx++;
                if ((ax&0xFF) == Read8(bx)) goto x22b4;

            Push(dx);

            if ((ax>>8) == Read8(bx))
            {
                ax = dx;
                dx++;
                Push(dx);
                Push(ax);
                break;
            }

            x22C9:
            bx++;
            dx++;
            if ((ax&0xFF) == Read8(bx)) goto x22DC;
            if (((ax>>8)&0xFF) != Read8(bx)) goto x22C9;
            ax = dx;
            Push(dx);
            Push(ax);
            break;

            x22DC:
                ax = dx;
                ax++;
                Push(dx);
                Push(ax);
            break;
        }

        case 0x1AC0: // ???
        {
            bx = Pop();
            unsigned short ax = Read8(bx);
            bx++;
            ax = ((ax + Read8(bx)) & 6) + 6;
            Push(ax);
        }
        break;

        case 0x718d: // RECADD
        {
            uint16_t block = Pop(), offset = Pop();
            uint16_t size = Pop(), index = Pop();
            uint16_t fit = Sf1Unsigned((uint16_t)(1024-offset), size).quotient;
            if ((int16_t)fit > (int16_t)index) { // signed JLE at 719f
                offset += (unsigned)index * size;
            } else {
                index -= fit;
                uint16_t per = Sf1Unsigned(1024,size).quotient;
                Sf1Division pos = Sf1Unsigned(index,per);
                block += 1 + pos.quotient;
                offset = (unsigned)pos.remainder * size;
            }
            Push(offset);
            Push(block);
            break;
        }

        case 0x7295: // "BVSA>OFFBLK". Input: offset in file divided by 16, Prepare for "RECADD"
        {
            //printf("BVSA>OFFBLK 0x%04x 0x%04x 0x%04x\n", Read16(regsp), ((Read16(regsp)-0x3e80)& 0x3F)<<4, (Read16(regsp)-0x3e80)>>6);
            unsigned short ax = Pop() - 0x3e80; // BLOVSA
            Push((ax & 0x3F) << 4);
            Push(ax >> 6);
            // 0x7295: pop    ax
            // 0x7296: sub    ax,3E80
            // 0x7299: mov    cx,0006
            // 0x729c: xor    dx,dx
            // 0x729e: shr    ax,1
            // 0x72a0: rcr    dl,1
            // 0x72a2: loop   729E
            // 0x72a4: shl    dx,1
            // 0x72a6: shl    dx,1
            // 0x72a8: push   dx
            // 0x72a9: push   ax
        }
            break;

        case 0x7684: // "PRIORITIZE"
            {
                unsigned short ax = Pop();
                //printf("PRIORITIZE %i\n", ax);
                if (ax == 0)
                {
                    Push(ax);
                } else
                {
                    bx = ax - 2;
                    LXCHG16(Read16(0x54EA), bx, ax); //  LOISEG
                    LXCHG16(Read16(0x54F2), bx, ax); //  LOCSEC
                    bx >>= 1;
                    ax >>= 1;
                    LXCHG8(Read16(0x54EE), bx, ax); // HIISEG
                    Push(bx << 1);
                }
            }
            break;
// 0x7684: pop    ax
// 0x7685: or     ax,ax
// 0x7687: jz     76B0

// 0x7689: mov    bx,ax
// 0x768b: sub    bx,02
// 0x768e: push   es
// 0x768f: push   word ptr [54EA] // LOISEG
// 0x7693: pop    es
// 0x7694: call   2F36  LXCHG
// 0x7697: push   word ptr [54F2] // LOCSEC
// 0x769b: pop    es
// 0x769c: call   2F36 LXCHG
// 0x769f: shr    bx,1
// 0x76a1: shr    ax,1
// 0x76a3: push   word ptr [54EE] // HIISEG
// 0x76a7: pop    es
// 0x76a8: call   49CA
// 0x76ab: pop    es
// 0x76ac: shl    bx,1
// 0x76ae: mov    ax,bx

// 0x76b0: push   ax
// 0x76b1: lodsw
// 0x76b2: mov    bx,ax
// 0x76b4: jmp    word ptr [bx]

        case 0x143A: // ">UPPERCASE"
            cx = Pop();
            bx = Pop();
            dx = 0x617A;
            //printf("Uppercase %i at 0x%04x\n", cx, bx);
            for(i=0; i<cx; i++)
            {
                unsigned short ax = Read8(bx);
                if ((ax >= 0x61) && (ax <= 0x7A)) ax &= 0xDF;
                Write8(bx, ax);
                bx++;
            }
            //printf("\n");
            break;

        case 0x2852: // "CUR>ADDR"
        {
          // 0x270e: mov    bx,[di+1A]
          // 0x2711: mov    al,[di+1C]
          // 0x2714: add    al,bl
          // 0x2716: mov    bl,50
          // 0x2718: mul    bl
          // 0x271a: mov    bl,bh
          // 0x271c: mov    bh,[di+1D]
          // 0x271f: add    bl,bh
          // 0x2721: sub    bh,bh
          // 0x2723: add    ax,bx
          // 0x2725: ret
            bx = Read16(regdi + 0x1A);
            unsigned char bh = (bx >> 8);
            unsigned char bl = (bx & 0xFF);
            unsigned short ax = Read8(regdi + 0x1C);
            ax = (ax + bl) & 0xFF;
            bl = 0x50;
            ax *= 0x50;
            bl = bh;
            bh = Read8(regdi + 0x1D);
            bl += bh;
            bh = 0;
            ax += bl;
            Push(ax << 1);
        }
        break;

        case 0x2836: // ?POSITION
            Push(Read8(regdi + 0x1a));
            Push(Read8(regdi + 0x1b));
        break;

        case 0x0D35: // "FILL"
        {
            unsigned short ax = Pop()&0xFF;
            cx = Pop();
            int tempdi = Pop();
            for(i=0; i<cx; i++)
                Write8(tempdi + i, ax);
        }
        break;

        case 0x16D9: // INTERRUPT
            return HandleInterrupt();

        case 0x2973: // SCROLLUP, BIOS 10h/06 on the active text page
        {
            unsigned rows = Read8(regdi+0x1e)+1, cols = Read8(regdi+0x1f)+1;
            unsigned seg = Read16(regdi+0x18), lines = Pop() & 255;
            unsigned blank = (Read16(regdi+0x20) & 0xff00) | 0x20;
            if (!lines) lines = rows;
            for (unsigned y = 0; y < rows; y++)
                for (unsigned x = 0; x < cols && x < 80; x++) {
                    unsigned pos = 2*(y*80+x);
                    FarWrite(seg,pos,1,y+lines < rows ? FarRead(seg,pos+160*lines,1) : blank);
                }
            textCells(seg,0,80*25);
            break;
        }

        case 0x11ed: // U/MOD
        {
            uint16_t divisor = Pop();
            uint32_t high = Pop();
            Sf1Division result = Sf1Unsigned((high << 16) | Pop(), divisor);
            Push(result.remainder);
            Push(result.quotient);
            break;
        }
        case 0x0f4e: // /
        case 0x0f62: // /MOD
        {
            int16_t divisor = Pop();
            int16_t dividend = Pop();
#ifdef SDL
            if (addr == 0x0f4e && replaying && dividend == 7150 && regsi == 0xf097)
                ReplayLog("benchmark %d", divisor);
#endif
            Sf1Division result = Sf1Signed(dividend, divisor);
            if (addr == 0x0f62) Push(result.remainder);
            Push(result.quotient);
            break;
        }

        case 0x1261: // "="
        {
            if (Pop() == Pop()) Push(1); else Push(0);
        }
        break;

        case 0x127a: // "0<"
            Push((Pop()&0x8000)?1:0);
        break;

        case 0x71DD: // "DOFFBLK" gets the idx from the dictionary in STARX.com
        {
          // 0x71dd: pop    ax
          // 0x71de: cmp    ax,0090
          // 0x71e1: js     71EF
          // 0x71e3: mov    bx,[535E] // DIRBLK
          // 0x71e7: add    bx,03
          // 0x71ea: sub    ax,0090
          // 0x71ed: jmp    7213
          // 0x71ef: cmp    ax,0060
          // 0x71f2: js     7200
          // 0x71f4: mov    bx,[535E] // DIRBLK
          // 0x71f8: add    bx,02
          // 0x71fb: sub    ax,0060
          // 0x71fe: jmp    7213
          // 0x7200: cmp    ax,0030
          // 0x7203: js     720F
          // 0x7205: mov    bx,[535E] // DIRBLK
          // 0x7209: inc    bx
          // 0x720a: sub    ax,0030
          // 0x720d: jmp    7213
          // 0x720f: mov    bx,[535E] // DIRBLK
          // 0x7213: mov    cx,0015
          // 0x7216: imul   cx
          // 0x7218: push   ax
          // 0x7219: push   bx
            unsigned short ax = Pop();
            //printf("DOFFBLK: read idx 0x%x  from STARA.COM or STARB.COM FILE\n", ax);
            if (ax >= 0x90)
            {
                bx = Read16(0x535e) + 3; // DIRBLK
                ax -= 0x90;
            } else
            if (ax >= 0x60)
            {
                bx = Read16(0x535e) + 2;
                ax -= 0x60;
            } else
            if (ax >= 0x30)
            {
                bx = Read16(0x535e) + 1;
                ax -= 0x30;
            } else
            {
                bx = Read16(0x535e) + 0;
            }
            //0x72313:
            ax *= 0x15;
            Push(ax);
            Push(bx);
        }
        break;

        case 0x3672:
            Push(Pop() + Read16(0x2c79)); // OFFSET
            break;

        case 0x4a15: // Helper for "CASE"
        {
            bx = Pop(); // pointer to case struct
            unsigned short ax = Pop(); // switch(ax)....
            //printf("case at 0x%04x: %i\n", bx, ax);
            cx = Read16(bx); // number of case entries
            bx += 2;
            dx = Read16(bx); // default word
            bx += 2;
            for(int i=0; i<cx; i++)
            {
                if (Read16(bx) == ax)
                {
                    dx = Read16(bx+2);
                    break;
                }
                bx += 4;
            }
            Push(dx);
        }
        break;

        case 0x3048: // "(BUFFER)"
        {
          // print CACHE
          //PrintCache();
          // 0x3048: pop    cx
          // 0x3049: mov    dx,es
          // 0x304b: xor    bx,bx
          // 0x304d: xor    ax,ax
          // 0x304f: push   word ptr [2C84] // PREV
          // 0x3053: pop    es

          // 0x3054: es:
          // 0x3055: cmp    [bx+06],cx
          // 0x3058: jnz    3064
          // cmp     byte ptr es:[bx+3], 0
          // jnz     short loc_3062
          // 0x3061: inc    ax
          // 0x3062: jmp    3084

          // 0x3064: push   word ptr [2CBE] // USE
          // 0x3068: pop    es
          // 0x306a: cmp    [es:bx+06],cx
          // 0x306d: jnz    3084
          //         cmp     byte ptr es:[bx+3], 0
          //         jnz     short loc_3084

          // 0x3076: inc    ax
          // 0x3077: push   word ptr [2C84] // PREV
          // 0x307b: push   es
          // 0x307c: pop    word ptr [2C84] // PREV
          // 0x3080: pop    word ptr [2CBE] // USE

          // 0x3084: or     ax,ax
          // 0x3086: jnz    308B

          // 0x3088: push   cx
          // 0x3089: jmp    3094

          // 0x308b: push   es
          // 0x308c: mov    cx,[2C84] // PREV
          // 0x3090: mov    [2C6C],cx // LPREV

          // 0x3094: push   ax
          // 0x3095: mov    es,dx

            cx = Pop();
            //printf("Buffer 0x%04x\n", cx-Read16(0x2c79));

            unsigned short ax = 0;
            unsigned short es = Read16(0x2c84); // "PREV"
            //printf("es : 0x%04x check with 0x%04x\n", es, cx);
            if (Read16Long(es, 6) == cx)
            {
                if (Read8Long(es, 3) == 0) ax++;
                //goto x3084;
            } else
            {
                // 0x3064:
                es = Read16(0x2cbe); // "USE"
                //printf("es : 0x%04x check with 0x%04x\n", es, cx);
                if (Read16Long(es, 6) == cx)
                if (Read8Long(es, 3) == 0)
                {
                    ax++;
                    Write16(0x2CBE, Read16(0x2c84));
                    Write16(0x2C84, es);
                    //printf("change 2cbe to %x\n", Read16(0x2c84));
                }
            }
            //x3084:
            if (ax == 0)
            {
                Push(cx);
            } else
            {
                Push(es);
                Write16(0x2c6c, Read16(0x2c84)); // "LPREV" = "PREV"
            }
            Push(ax);
        }
        break;

            case 0x2F51: // "LWSCAN"
            {
                // search in string for occurence of sign
                // return 1 or 0;
                unsigned short ax = Pop();
                cx = Pop();
                //printf("search for 0x%x (%i words)\n", ax, cx);
                if (cx == 0)
                {
                    regsp += 4;
                    Push(0);
                } else
                {
                    int tempdi = Pop();
                    int es = Pop();
                    //printf("es:di 0x%x:0x%x\n", es, tempdi);
                    // repne scasw
                    do {
                        unsigned short x = Read16Long(es, tempdi);
                        tempdi += 2;
                        cx--;
                        if (x == ax) break;
                    } while(cx != 0);
                    tempdi-=2;
                    if (ax == Read16Long(es, tempdi))
                    {
                        Push(tempdi);
                        Push(1);
                    } else
                    {
                        Push(0);
                    }
                }
            }
            break;

            case 0x367F: // ??? something with file content. Probably traverse directory of STARA.COM or STARB.COM
            {
                unsigned short ax;
                dx = Pop();
                //printf("search %i\n", dx);
                Push(regdi);
                Push(regsi);
                Push(regbp);
                cx = Read16(0x2B3A); // #FILES This is always 4
                regdi = 0x2D74; // OFFSETS
                bx = 0;
                //0x368C:
                for(;cx!=0; cx--)
                {
                    regbp = (cx-1)<<1;
                    regsi = 0x2D74 + regbp;
                    //printf("%i %i %i\n", cx, regbp, Read16(regsi));
                    ax = dx;
                    ax = ax - Read16(regsi);
                    if (ax&0x8000) continue;
                    regsi = 0x2D4C + regbp;
                    if (ax > Read16(regsi)) continue;
                    bx++;
                    break;
                }

                //x36AA:
                regbp >>= 1;
                cx = regbp;
                regbp = Pop();
                regsi = Pop();
                regdi = Pop();
                Push(ax);
                Push(cx);
                Push(bx);

                // 0x368c: mov    bp,cx
                // 0x368e: dec    bp
                // 0x368f: shl    bp,1
                // 0x3691: mov    si,di
                // 0x3693: add    si,bp
                // 0x3695: mov    ax,dx
                // 0x3697: sub    ax,[si]
                // 0x3699: js     36A8
                // 0x369b: mov    si,2D4C
                // 0x369e: add    si,bp
                // 0x36a0: cmp    [si],ax
                // 0x36a2: js     36A8
                // 0x36a4: inc    bx
                // 0x36a5: mov    cx,0001
                // 0x36a8: loop   368C
            }
            break;

        case 0x36bb: // The guest indexes the drive byte table with no four-drive limit.
            cx = Read8(Pop() + 0x2D23); // =DRIVENUMBERS
            if (cx == 0) cx = Read16(0x2C15); // DEFAULTDRV
            cx--;
            Push(cx);
            break;

// ---------------------------------------------

        case 0x1248: // "<"
        {
            signed short int ax = Pop();
            signed short int _dx = Pop();
            //printf("input %x %x\n", ax, dx);
            if (_dx < ax) Push(1); else Push(0);
        }
        break;

        case 0x122F: // ">"
        {
            signed short int ax = Pop();
            signed short int _dx = Pop();
            if (_dx > ax) Push(1); else Push(0);
        }
        break;

        case 0x12a1: // "0>"
            if (((signed short int)Pop()) > 0) Push(1); else Push(0);
        break;
// 0x12a1: pop    ax
// 0x12a2: neg    ax
// 0x12a4: cwd
// 0x12a5: neg    dx
// 0x12a7: push   dx
// 0x12a8: lodsw
// 0x12a9: mov    bx,ax
// 0x12ab: jmp    word ptr [bx]

        case 0x12E1: // "U<"
        {
            unsigned short ax = Pop();
            dx = Pop();
            if (dx < ax) Push(1); else Push(0);
        }
        break;

        case 0x11D8: // "U*"
        {
            unsigned int ax = Pop();
            unsigned int dx = Pop();
            unsigned int x = ax * dx;
            Push(x&0xFFFF);
            Push((x>>16)&0xFFFF);
            break;
        }

        case 0x1fa: // SET0/ installs the divide vector after probing 8086 fault IP
            Write16Long(0,0,0x1c7);
            Write16Long(0,2,ds);
            break;

        /*
        00006D12  pop cx
        00006D13  or cx,cx
        00006D15  jns 0x6d4d

        00006D17  mov bx,[0x54a1]
        00006D1B  mov dx,bx
        00006D1D  add dx,byte +0x7
        00006D20  cmp cx,dx
        00006D22  jng 0x6d4b  (jle)

        00006D24  add dx,0x401
        00006D28  cmp dx,cx
        00006D2A  jng 0x6d32  (jle)
        00006D2C  mov byte [bx+0x2],0xff
        00006D30  jmp short 0x6d4b

        00006D32  mov bx,[0x54a5]
        00006D36  mov dx,bx
        00006D38  add dx,byte +0x7
        00006D3B  cmp cx,dx
        00006D3D  jng 0x6d4b (jle)
        00006D3F  add dx,0x401
        00006D43  cmp dx,cx
        00006D45  jng 0x6d4b (jle)
        00006D47  mov byte [bx+0x2],0xff

        00006D4B  jmp short 0x6d5f

        00006D4D  cmp cx,0x63ef
        00006D51  js 0x6d5f
        00006D53  cmp cx,0x64fd
        00006D57  jns 0x6d5f
        00006D59  mov bx,0x63ee
        00006D5C  mov byte [bx],0xff

        00006D5F  push cx
        00006D60  lodsw
        00006D61  mov bx,ax
        00006D63  jmp word [bx]
        */

        case 0x6D12: // ?UPDATE leaves the address on the stack
        {
            uint16_t address = Pop();
            if (address & 0x8000)
            {
                // Follow the guest's ordered signed comparisons, including
                // the early exit before the second buffer's address check.
                for (unsigned slot = 0x54a1; slot <= 0x54a5; slot += 4)
                {
                    uint16_t buffer = Read16(slot);
                    if ((int16_t)address <= (int16_t)(buffer + 7)) break;
                    if ((int16_t)address < (int16_t)(buffer + 8 + 1024))
                    {
                        Write8(buffer + 2, 0xff);
                        break;
                    }
                }
            }
            else if (address >= 0x63ef && address < 0x64fd)
                Write8(0x63ee, 0xff);
            Push(address);
            break;
        }

        case 0x4c87: // (SLIPPER)
        {
          // 0x4c87: pop    ax
          // 0x4c88: mov    bx,ax
          // 0x4c8a: mov    cx,[4C57] // PEAK
          // 0x4c8e: sub    bx,cx
          // 0x4c90: add    bx,0080
          // 0x4c94: cmp    bh,00
          // 0x4c97: jnz    4CB1

          // 0x4c99: mov    dx,bx
          // 0x4c9b: and    dx,0007
          // 0x4c9f: mov    cl,03
          // 0x4ca1: shr    bx,cl
          // 0x4ca3: mov    cl,[bx+4C5B]
          // 0x4ca7: mov    bx,[4C4C] // FILTER
          // 0x4cab: xchg   dx,cx
          // 0x4cad: shr    bx,cl

          // 0x4caf: jmp    4CB3

          // 0x4cb1: sub    bx,bx

          // 0x4cb3: and    bx,dx

          // 0x4cb5: jz     4CB8
          // 0x4cb7: push   ax
          // 0x4cb8: push   bx

          unsigned short ax = Pop();
          bx = ax;
          cx = Read16(0x4c57); // pp_PEAK
          bx -= cx;
          bx += 0x80;
          if ((bx&0xFF00) == 0)
          {
            dx = bx & 0x7;
            bx >>= 3;
            cx = (cx & 0xFF00) | Read8(bx+0x4C5B); // CURVE
            bx = Read16(0x4c4c); // FILTER
            unsigned short temp;
            temp = dx;
            dx = cx;
            cx = temp;
            bx >>= cx&0xFF;
          } else
          {
            bx = 0;
          }

          bx = bx & dx;
          if (bx != 0)
          {
            Push(ax);
          }
          Push(bx);
          //printf("SLIPPER %i %i\n", ax, bx);
        }
        break;
// ---------------------------------------------
// timer stuff

        case 0x2a9a:  // "TIME"
        {
#ifdef SDL
            if (scheduled)
            {
                ClockSample(mem, PitCounter(&pit));
                Push(0x188);
                break;
            }
#endif
            struct timeval tv;
            gettimeofday(&tv, NULL);
            // MS and the music overlay both use milliseconds.
            unsigned int time_in_mill = tv.tv_sec * 1000ULL + tv.tv_usec / 1000;
#ifndef SDL
            time_in_mill *= 10; // Preserve accelerated timing for extraction tools.
#endif
            Write16(0x18A, time_in_mill);
            Write16(0x188, time_in_mill >> 16);
            Write16(0x193, 0x0);
            Push(0x188);
        }
        break;
// ---------------------------------------------
        // --- sound stuff ---

        case 0x2638: SpeakerEnable(1); break; // BEEPON_2
        case 0x2653: SpeakerEnable(0); break; // "BEEPOFF"
        case 0x2618: SpeakerTone(Pop()); break; // "TONE"

        // --- graphics ---
        case 0x97cc: // COLORMAP. Determine color from given value. For example from landscape height
        {
            bx = Pop();
            if (bx&0x8000) // is negative
            {
                bx = 0;
            } else
            {
                bx = (bx >> 1) & 0x38;
            }
            bx += 0x6a3f; // CMAP
            Write16(0x58cd, bx);
            unsigned short ax = Read8(bx);
            Write16(0x55f2, ax); // COLOR
            bx += 2;
            ax = Read8(bx);
            Write16(0x55ff, ax); // DCOLOR
        }
        break;
// 0x97cc: pop    bx
// 0x97cd: or     bx,bx
// 0x97cf: jns    97D6
// 0x97d1: mov    bx,0000
// 0x97d4: jmp    97DB

// 0x97d6: shr    bx,1
// 0x97d8: and    bx,38

// 0x97db: add    bx,6A3F // CMAP
// 0x97df: mov    [58CD],bx // TILE-PTR
// 0x97e3: xor    ax,ax
// 0x97e5: mov    al,[bx]
// 0x97e7: mov    [55F2],ax // COLOR
// 0x97eb: add    bx,02
// 0x97ee: mov    al,[bx]
// 0x97f0: mov    [55FF],ax // DCOLOR

        case 0x937b: // SETCOLO
            GraphicsPortWrite(0x3ce, 0);
            GraphicsPortWrite(0x3cf, Read8(0x55f2));
            break;

        case 0x9367: // PLOT
        case 0x9002: // LPLOT
        {
            int y = (short)Pop();
            int x = (short)Pop();
            if (addr == 0x9002)
                GraphicsPlot(x, y, Read16(0x55f2), Read16(0x587c));
            else
            {
                GraphicsPortWrite(0x3ce, 8);
                GraphicsPortWrite(0x3cf, Read8(0x92cf + 2*(x & 3)));
                GraphicsPortWrite(0x3ce, 0);
                GraphicsPortWrite(0x3cf, Read8(0x55f2));
                GraphicsPixel(x, y, Read16(0x55f2));
            }
            break;
        }
        // Icon storage is six parallel arrays in guest memory. IX, IY
        // and IL use words. ID, IC and IH use bytes.
        case 0x9a6c: // @IW
        case 0x9a82: // byte fetch
        case 0x9a9e: // !IW
        case 0x9aba: // !IB
        {
            unsigned segment = Pop();
            unsigned index = Read16(0x5a02);
            int wide = addr == 0x9a6c || addr == 0x9a9e;
            unsigned offset = wide ? (uint16_t)(index * 2) : index;
            if (addr == 0x9a6c || addr == 0x9a82)
                Push(FarRead(segment, offset, wide));
            else
                FarWrite(segment, offset, wide, Pop());
            break;
        }

        case 0x9e14: // XCHGICON
        {
            static const unsigned fields[] = {0x59c6, 0x59ca, 0x59da, 0x59be, 0x59c2, 0x59ce};
            unsigned a = Pop(), b = Pop();
            for (unsigned k = 0; k < 6; k++)
            {
                unsigned segment = Read16(fields[k]);
                int wide = k >= 3;
                uint16_t x = a << wide, y = b << wide;
                unsigned tmp = FarRead(segment, x, wide);
                FarWrite(segment, x, wide, FarRead(segment, y, wide));
                FarWrite(segment, y, wide, tmp);
            }
            break;
        }

        case 0x9d18: // ?ILOCUS
        case 0x9eb1: // ?IID
        {
            int count = (int16_t)Pop();
            unsigned first = Pop(), limit = Pop();
            Write16(0x5b04, first);
            if (addr == 0x9d18)
            {
                Write16(0x5b00, limit);
                Write16(0x5afc, Pop());
                Write16(0x5af8, Pop());
            }
            else
            {
                Write16(0x48c8, Pop());
                Write16(0x48c6, ds);
            }
            unsigned matches = 0;
            for (int k = count - 1; k >= 0; k--)
            {
                uint16_t index = first + k;
                if (addr == 0x9d18)
                {
                    uint16_t off = index * 2;
                    int16_t x = FarRead(Read16(0x59be), off, 1) - Read16(0x5af8);
                    int16_t y = FarRead(Read16(0x59c2), off, 1) - Read16(0x5afc);
                    if ((int16_t)abs(x) > (int16_t)limit || (int16_t)abs(y) > (int16_t)limit)
                        continue;
                    index = off >> 1;
                }
                else
                {
                    int id = FarRead(Read16(0x59c6), index, 0);
                    if ((int16_t)(id - limit) >= 0 || id <= (int16_t)Read16(0x48c8))
                        continue;
                }
                Push(index);
                matches++;
            }
            Push(matches);
            break;
        }

        case 0x9970: // WLD>SCR
        {
            int y = (int16_t)(Pop() - Read16(0x5b31));
            int x = (int16_t)(Pop() - Read16(0x5b3c));
            int sx = (int16_t)Read16(0x6213), sy = (int16_t)Read16(0x6223);
            y = Sf1Signed(y * (int16_t)Read16(0x6221), sy).quotient + Read16(0x596b);
            x = Sf1Signed(x * (int16_t)Read16(0x6211), sx).quotient + Read16(0x595d);
            Write16(0x48c6, y);
            Push(x);
            Push(y);
            break;
        }

        case 0x99b4: // SCR>BLT
        {
            int y = Pop(), x = Pop(), adjust = Read16(0x5a4e);
            Push(x - adjust);
            Push(y + 7 - adjust);
            break;
        }

        case 0x90ad: // V>DISPLAY
            GraphicsShowView();
#ifdef SDL
            // WEECE redraws the terrain after a vehicle step. Exclude the
            // second MOVE-OV transfer (returning on foot) and other maps.
            if (scheduled && regsi >= 0xeece && regsi < 0xef1c &&
                Read16(0x55a5) == 0x7fb7 && Read16(0x5f09) == 0xf3a7)
                return SURFACE_VIEW;
            // Only .MVS called by FLY in HYPER-OV during Maneuver. Other callers
            // include the launch, flux and cockpit display paths.
            if (scheduled && regsi == 0xe43a && Read16(regbp) == 0xef01 &&
                Read16(0x55a5) == 0x8747 &&
                Read16(0x5f09) == 0xef37) {
                unsigned ctx = Read16(0x5a5c);
                if (replaying) ReplayLog("flight ctx=%u step=%u x=%u y=%u",
                    ctx, Read16(0xe925), Read16(0x5dae), Read16(0x5db9));
                if (ctx == 2) return SYSTEM_VIEW;
                if (ctx == 3) return INTERSTELLAR_VIEW;
            }
            if (replaying && Sf1FluxActive()) // FLUX-EFFECT
                ReplayLog("starfield %08x", GraphicsFingerprint());
#endif
            break;

        case 0x93B1: // "BEXTENT" Part of Bit Block Image Transfer (BLT)
            //printf("blt xblt=%i yblt=%i lblt=%i wblt=%i\n", Read16(0x586E), Read16(0x5863), Read16(0x5887), Read16(0x5892));
            Push(Read16(0x586E)); // xblt
            Push(Read16(0x5863) - Read16(0x5887) + 1); // yblt - lblt + 1
            Push(Read16(0x586E) + Read16(0x5892) - 1); // xblt + wblt - 1
            Push(Read16(0x5863)); // yblt
        break;

        case 0x9390: // ?EXTENTX
            for (int j = 0; j < 4; j++) Write16(Read16(0x569b)+2*j, Pop());
            Write16(0x5686,2);
            ClassifyVertices();
            break;
        case 0x8783: ClipVertices(); break;

        case 0x902b: // "{BLT}" plot a bit pattern given parameters
            {
            int color = Read16(0x55F2); // COLOR
#ifdef SDL
            if (replaying) ReplayWalker(mem, ds);
#endif
            int bltseg = Read16(0x58aa); // BLTSEG
            int bltoffs = Read16(0x589d);  // ABLT
            int x0 = (short)Read16(0x586E);
            int y0 = (short)Read16(0x5863);
            int height = Read16(0x5887); // LBLT
            int width = Read16(0x5892);  // WBLT
            size_t offset = (bltseg << 4) + bltoffs;
            size_t bytes = ((size_t)height * width + 15) / 16 * 2;
            if (offset <= sizeof(m) && bytes <= sizeof(m) - offset)
                GraphicsBLT(x0, y0, height, width, m + offset, color, Read16(0x587C));
            }
        break;

        case 0x8891: ScanPolygon(); break;
        case 0x9055: FillScans(); break;

        case 0x906b: // LCOPYBLK
        {
            int dstY = (short)Pop();
            int dstX = (short)Pop();
            int y2 = (short)Pop();
            int x2 = (short)Pop();
            int y1 = (short)Pop();
            int x1 = (short)Pop();
            GraphicsCopyBlock(x1, y1, x2, y2, dstX, dstY);
        }
        break;

        case 0x6c86: // C>EGA
        case 0x6cd6: // E>CGA
        {
            // Search backwards like the guest. A miss reads the byte
            // immediately before the destination palette.
            unsigned source = addr == 0x6c86 ? 0x4fbb : 0x4fcd;
            unsigned target = addr == 0x6c86 ? 0x4fcd : 0x4fbb;
            unsigned color = Pop() & 15;
            int i = 15;
            while (i >= 0 && (Read8(source + i) & 15) != color) i--;
            Push(Read8(target + i));
            break;
        }

        case 0x8F8B: // BFILL uses the active display, hidden page or main view.
            GraphicsClear(Read16(0x55f2));
            break;

        case 0x903f: // "LLINE"
        {
            /*
            for(int i=0x9002; i<0x9126; i++)
            {
                if (Read8(i) == 0x9a)
                {
                    int seg = Read16(i+3);
                    int ofs = Read16(i+1);
                printf("%20s 0x%02x, 0x%04x, 0x%04x, 0x%02x : 0x%02x 0x%02x\n", FindWord(i, -1), Read8(i), seg, ofs, Read8(i+5), Read8Long(seg, ofs), Read8Long(seg, ofs+1));
                }
            }
            exit(1);
            */
            int y2 = Pop();
            int x2 = Pop();
            int y1 = Pop();
            int x1 = Pop();
            //printf("lline %i %i %i %i\n", x1, y1, x2, y2);
            GraphicsLine((short)x1, (short)y1, (short)x2, (short)y2, Read16(0x55F2), Read16(0x587C));
        }
        break;

        case 0x90c3: // EEXTENT
        case 0x90f9: // ARC
            Ellipse(addr == 0x90c3);
            break;

        case 0x8D09: // "DISPLAY" wait for vertical retrace
            GraphicsUpdate();
#ifdef SDL
            if (scheduled && Read16(0x5da3)) return WAIT_RETRACE;
#endif
        break;

        case 0x8D8B:
            printf("set video mode monitor=%i ?ega=%i\n", Read16(0x584A), Read16(0x5DA3));
            if (Read16(0x584a) != 4 && Read8(0x5da3)) {
                GraphicsPortWrite(0x3ce, 1);
                GraphicsPortWrite(0x3cf, 15);
            }
            GraphicsMode(1);
            if (!Read8(0x5da3)) GraphicsPacked(Read16(0x584a),m);
        break;

        case 0x8DF0: // set text mode
        {
            printf("set text mode\n");
            GraphicsMode(0);
        }
        break;

        case 0x2767: // "POSITION"
        {
            // set cursor position
            unsigned short ax = Pop();
            bx = Pop();
            Write8(regdi+0x1B, ax&0xFF);
            Write8(regdi+0x1A, bx&0xFF);
            // int10h
            //printf("position %i %i di=0x%04x\n", ax, bx, di);
        }
        break;

        // move u from parm stack to the vector stack. Used as the Overlay call stack
        case 0x7AE7: // ">V"
            //printf("Push 0x%04x\n", Read16(regsp));
            bx = Read16(0x54B4); // VSP
            Write16(bx, Pop());
            Write16(0x54B4, Read16(0x54B4)-2);
        break;

        // move u from vector stack to parm stack
        case 0x7AFE: // "V>"
            //printf("Pop\n");
            Write16(0x54B4, Read16(0x54B4)+2);
            bx = Read16(0x54B4);
            Push(Read16(bx));
        break;

        // move u from vector stack to parm stack
        case 0x7B15: // "VI"
            Push(Read16(Read16(0x54B4)+2));
        break;

        case 0x29FC: // V!
        {
            unsigned seg = Read16(regdi+0x18);
            unsigned offset = Pop();
            FarWrite(seg,offset,1,Pop());
            textCells(seg,offset/2,1);
            break;
        }

        case 0x27F8: // >VMOVE copies CX characters with the current attribute
        {
            unsigned seg = Read16(regdi+0x18);
            unsigned attr = Read16(regdi+0x20) & 0xff00;
            unsigned count = Pop(), dst = Pop(), src = Pop();
            for (unsigned n = 0; n < count; n++)
                FarWrite(seg,(uint16_t)(dst+2*n),1,attr | Read8(src+n));
            textCells(seg,dst/2,count);
            break;
        }

        case 0xf379: // ".EGARUNBIT" from BLT-OV\n
        {
            int color = Read8(0x55F2)&0xF;
            //printf(".EGARUNBIT color=0x%04x\n", color);
            //int bright = Read8(0x535C);
            int XBLT = Read16(0x586E);
            int YBLT = Read16(0x5863);
            int WBLT = Read16(0x5892);
            int offset = Pop();
            int segment = Pop();
            int temp2 = Read16Long(segment, offset); // size of this color segment - 6

            //printf("color=%i xblt=%i yblt=%i wblt=%i 0x%04x:0x%04x 0x%04x temp2=%i\n", color, XBLT, YBLT, WBLT, segment, offset, regsp, temp2);
            int xofs = 0;
            int yofs = 0;
            for(int i=0; i<temp2; i++)
            {
                int al = Read8Long(segment, offset + 2 + i);
                if (al == 0) continue;
                for(int j=0; j<al; j++)
                {
                    if ((i&1) == 0) GraphicsPixel(XBLT+xofs, YBLT-yofs, color);
                    if ((++xofs) >= WBLT)
                    {
                        xofs = 0;
                        yofs++;
                    }
                }
            }
            GraphicsUpdate();
        }
        break;

        case 0xec7d: // "|EGA" in PORTMENU-OV
        {
            cx = Pop();
#ifdef SDL
            ReplayLog("region %u x=%d y=%d", cx & 1, (short)Read16(0x586e), (short)Read16(0x5863));
#endif
            // WEBFC names the strip on both EGA pages. GAME-OV saves and
            // restores the hidden page at the starport, even on cold load.
            unsigned row = Read16(0xebfc) + 3;
            unsigned offset = Read16(Read16(0x563a) + 2*row);
            unsigned display = Read16(0x55e6), hidden = Read16(0x55d8);
            GraphicsPageCopy(display, cx & 1 ? hidden : display, offset,
                             cx & 1 ? display : hidden, offset, 0x2d0);
        }
        break;

        // ---- 3 byte stack ---
        case 0x753F: // ">C"
            //printf("PushC at 0x%04x\n", regsi-2);
            //PrintCallstacktrace(bx);
/*
            if (((Read16(regsp)&0xFF) == 0) && (Read16(regsp+2) == 0))
            {
              printf("Error, try to push illegal stack value\n");
              PrintCallstacktrace(bx);
              PrintCStack();
              exit(1);
            }
*/
            bx = Read16(0x54b0); // CXSP
            Write8(bx+2, Pop()&0xFF);
            Write16(bx, Pop());
            Write16(0x54b0, bx-3);
        break;

        case 0x755A: // "C>"
        // 0x755a: add    word ptr [54B0],03 // CXSP
        // 0x755f: mov    bx,[54B0] // CXSP
        // 0x7563: push   word ptr [bx]
        // 0x7565: xor    ax,ax
        // 0x7567: mov    al,[bx+02]
        // 0x756a: push   ax
            //printf("PopC at 0x%04x\n", regsi-2);
            //PrintCallstacktrace(bx);
            //PrintCStack();
            if (Read16(0x54b0) >= 0x6398+3)
            {
              printf("Error: pop empty C stack\n");
              PrintCallstacktrace(bx);
              return ERROR;
            }
            bx = Read16(0x54b0)+3; // CXSP
            Write16(0x54b0, bx);
            Push(Read16(bx));
            Push(Read8(bx+2));
        break;

        case 0x7577: // "CI"
            bx = Read16(0x54b0); // CXSP
            Push(Read16(bx+3));
            Push(Read8(bx+5));
        break;

        case 0x75d7: // "CDEPTH"
        {
            Sf1Division depth = Sf1Divide((uint16_t)(0x6398 - Read16(0x54b0)),3,0,255);
            Push(depth.quotient | (depth.remainder << 8)); // DIV CL leaves AH:AL
        }
        break;

// -------------------------------

        case 0x4997: // "1.5@"
            bx = Pop();
            Push(Read16(bx));
            Push(Read16(bx+2)&0xFF);
        break;

        case 0x49ae: // "1.5!_2"
            bx = Pop();
            Write8(bx+2, Pop()&0xFF);
            Write16(bx+0, Pop());
        break;

// -------------------------------

        case 0x763a: // "@[IOFF]"
            Push(Read16(0x558C)); // [IOFF]
        break;

        case 0x7425: // "IFLDADR"
            Push(Read8(Pop()+1) + 0x63ef);
        break;

// ---------------------------------------------

        case 0x0D10: // "CMOVE"
        {
            cx = Pop();
            int dst = Pop();
            int src = Pop();
            //printf("cmove: copy 0x%04x to 0x%04x size=%i\n", src, dst, cx);
            for(i=0; i<cx; i++)
            {
                mem[dst+i] = mem[src+i];
            }
        }
        break;

        case 0x2EFE: // "LCMOVE"
        {
            int tempcx = Pop();
            int tempdi = Pop();
            int tempes = Pop();
            int tempsi = Pop();
            int tempds = Pop();
            //printf("LCMOVE from 0x%04x:0x%04x to 0x%04x:0x%04x  %i bytes\n", tempds, tempsi, tempes, tempdi, tempcx);
            //PrintCallstacktrace(bx);
            for(i=0; i<tempcx; i++)
                Write8Long(tempes, tempdi+i, Read8Long(tempds, tempsi+i));
        }
        break;

        case 0x0D9C: //"ADDR>SEG"
            Push((Pop()>>4) + cs); // ds = cs
        break;
// --------------------------

        case 0x15BA: // "(DO)"
        {
            dx = Pop();
            unsigned short ax = Pop();
            int temp = regsp;
            regsp = regbp;
            Push(ax);
            Push(dx);
            regbp = regsp;
            regsp = temp;
            DefineCallStack(regbp, 0);
            DefineCallStack(regbp+2, 0);
        }
        break;

        case 0x1593: // "(/LOOP)"
        {
            unsigned short ax = Pop() + Read16(regbp);

            // JAE compares unsigned cells. (LOOP) and (+LOOP) use JGE.
            if (ax >= Read16(regbp+2))
            {
                // exit loop
                regbp += 4;
                regsi += 2;
            } else
            {
                Write16(regbp, ax);
                regsi += Read16(regsi);
            }
        }
        break;

        case 0x155E: // "(+LOOP)"
        {
            bx = Pop();  // stepsize
            unsigned short ax = Read16(regbp) + bx;
            //printf("stepsize %i, comparison index: %x dest: %x \n", (short)bx, Read16(regbp), Read16(regbp+2));
            if (bx&0x8000) // if stepsize is negative
            {
                //0x1577:
                if ((signed short)ax >= (signed short)Read16(regbp+2))
                {
                    //0x156D:
                    Write16(regbp, ax);
                    regsi += Read16(regsi);
                } else
                {
                    //0x157C: loop finished
                    // exit loop
                    regbp += 4;
                    regsi += 2;
                }

            } else
            {
                //0x1568:
                if ((signed short)ax >= (signed short)Read16(regbp+2))
                {
                    //0x157C:
                    // exit loop
                    regbp += 4; // loop finished
                    regsi += 2;
                } else
                {
                    //0x156D:
                    Write16(regbp, ax);
                    regsi += Read16(regsi);
                }
            }
        }
        break;

        case 0x15D2: // "(LOOP)"
        {
            unsigned short ax = Read16(regbp)+1; // index
            bx = Read16(regbp+2);
            if ((signed short int)ax >= (signed short int)bx)
            {
                // exit loop
                regbp += 4;
                regsi += 2;
            } else
            {
                Write16(regbp, ax);
                regsi += Read16(regsi);
            }
        }
        break;

// ------------------------------------

        case 0x1508:  // "S->D"
            if (Read16(regsp)&0x8000) Push(0xFFFF); else Push(0x0);
        break;

        case 0x1067: // "D+"
        {
            unsigned int ax = Pop();
            unsigned int dx = Pop();
            unsigned int bx = Pop();
            unsigned int cx = Pop();
            unsigned int l = (ax << 16) | dx;
            unsigned int r = (bx << 16) | cx;
            l += r;
            Push(l&0xFFFF);
            Push((l>>16)&0xFFFF);
            break;
        }

        case 0x10B9: // "DNEGATE"
        {
            unsigned int cx = Pop();
            dx = Pop();
            //printf("neg: 0x%x 0x%x\n", cx, dx);
            uint32_t x = (cx << 16) | dx;
            x = 0u - x;
            Push(x&0xFFFF);
            Push((x >> 16) & 0xFFFF);
            break;
        }

        case 0x495E: // "D16*"
        {
            unsigned int ax = Pop();
            dx = Pop();
            unsigned int x = (ax << 16) | dx;
            x = x << 4;
            Push(x&0xFFFF);
            Push((x>>16)&0xFFFF);
            break;
        }

        case 0x4af3: // +BIT ( mask -- number of set bits in the 16-bit cell )
        {
            unsigned short mask = Pop();
            unsigned count = 0;
            while (mask)
            {
                count += mask & 1;
                mask >>= 1;
            }
            Push(count);
            break;
        }

        case 0x4b08: // D2*
        {
          unsigned int ax = Pop();
          unsigned short cx = Pop();

          unsigned int x = (ax<<16)|cx;
          x <<= 1;
          Push(x&0xFFFF);
          Push(x>>16);
        }
        break;

// -----------------------------------

        case 0x6f49: // "VA>BLK"
        {
            unsigned long long int ax = Pop();
            unsigned long long int dx = Pop();
            long long x = (ax << 32) | (dx << 16);
            //printf("VA>BLK %04x %04x 0x%llx %i\n", (int)ax, (int)dx, x, (int)sizeof(x));
            x = x >> 0xA;
            Push((x&0xFFFF) >> 6);
            Push((x>>16)&0xFFFF);
            break;
        }

        // ---- Special Forth interpreter functions ---

        case 0x1818: Find(); break; // "(FIND)" finds a word in the vocabulary

        // -----------------------------------

        case 0x0F22: Push(0x0); break; // 0
        case 0x0F30: Push(0x1); break; // 1
        case 0x0F3F: Push(0x2); break; // 2
        case 0x1340: Push(Pop() | Pop()); break; // OR
        case 0x12F7: Push(Pop() & Pop()); break; // AND
        case 0x1366: Push(Pop() ^ Pop()); break; // XOR
        case 0x0F74: Push(Pop() + Pop()); break; // "+"
        case 0x4bc5: Push((signed short)((int8_t)Read8(Pop()))); break; // "+-@" sign extend
        case 0x0F94: bx = Pop(); Push(Pop() - bx); break; // "-"
        case 0x0FB5: Push((uint32_t)Pop() * Pop()); break; // *
        case 0x11C8: Push(-Pop()); break; // NEGATE
        case 0x1309: if (Pop() == 0) Push(1); else Push(0); break;// "NOT"
        case 0x128B: if (Pop() == 0) Push(1); else Push(0); break; // "0="
        case 0x1007: Push(Pop()*2); break; // 2*
        case 0x4984: Push(Pop()+3); break; // "3+"
        case 0x0FE9: Push(Pop()+1); break; // "1+"
        case 0x0FF8: Push(Pop()-1); break; // "1-"
        case 0x1017: Push(Pop()+2); break; // "2+"
        case 0x1027: Push(Pop()-2); break; // "2-"
        case 0x4935: Push(Pop()>>4); break; // 16/
        case 0x1037: Push(((signed short int)Pop())>>1); break; // "2/"
        case 0x4949: Push(Pop() << 4); break; // "16*"
        case 0x1355:  // "TOGGLE"
        {
            unsigned short ax = Pop();
            bx = Pop();
            Write8(bx, Read8(bx)^(ax&0xFF));
        }
        break;

        // ----- memory operations -----

        case 0x0BB0: Push(Read16(Pop())); break; // "@"
        case 0x0C94: bx = Pop(); Push(Read8(bx)); break; // "C@"
        case 0x0BE1: // "!", "<!>"
            bx = Pop();
            Write16(bx, Pop());
            if (bx == 0x5648) // BUF-SEG is shared by >DISPLAY, >HIDDEN and >MAINVIEW.
                GraphicsHiddenPage(Read16(bx) == Read16(0x55d8)
                                   ? Read16(bx) : 0);
            if (bx == 0x563a) // YTABL selects VYTABLE or YTABLE
                GraphicsSelectView(Read16(bx) == 0x66a4);
            break;
        case 0x0C60: bx = Pop(); Write8(bx,Pop()&0xFF); break; // "C!"

        case 0x2EB8: // "L!"
        {
            bx = Pop();
            unsigned short ds = Pop();
            unsigned short ax = Pop();
            Write16Long(ds, bx, ax);
            //printf("Write16Long to 0x%04x:0x%04x = %x\n", ds, bx, ax);
        }
        break;
        case 0x2EA4: // "L@"
        {
            bx = Pop();
            unsigned short ds = Pop();
            //printf("Read16 to 0x%x:0x%x\n", ds, bx);
            //unsigned short int x = m[(ds<<4)+bx] | (m[(ds<<4)+bx+1]<<8);
            unsigned short int x = Read16Long(ds, bx);
            Push(x);
        }
        break;
        case 0x2EE5: // "LC!"
        {
            bx = Pop();
            unsigned short ds = Pop();
            unsigned short ax = Pop();
            Write8Long(ds, bx, ax&0xFF);
            // SONG writes the music enable byte after setting up MUSSEG.
            if (bx == 2 && ds == Read16(0x5071) && ds != 0 &&
                (ds << 4) + MUSIC_SIZE <= sizeof(m))
                SpeakerMusic((ax & 0xff) ? m + (ds << 4) : NULL);
            //printf("Write8Long to 0x%x:0x%x = %02x\n", ds, bx, ax&0xFF);
        }
        break;
        case 0x2eCD: // "LC@"
        {
            bx = Pop();
            unsigned short ds = Pop();
            unsigned short ax = Read8Long(ds, bx);
            Push(ax);
        }
        break;

        case 0x49f0: // 'L+-@'
        {
            bx = Pop();
            unsigned short ds = Pop();
            signed short int ax = (signed short int)((signed char)Read8Long(ds, bx));
            Push(ax);
        }
        break;

        case 0x0F85:  // "+!"
        {
            bx = Pop();
            unsigned short ax = Pop();
            Write16(bx, Read16(bx) + ax);
        }
        break;

        // ------ standard stack operations ------
        case 0x0E34: Pop(); break; // "DROP"
        case 0x0DE0: Pop(); Pop(); break; // "2DROP"
        case 0x0E81: Push(Read16(regsp+2)); break; // "OVER"
        case 0x0E43: Push(Read16(regsp)); break; // "DUP"
        case 0x0DF2: bx = regsp; Push(Read16(bx+2)); Push(Read16(bx)); break; // "2DUP"
        case 0x0DCA: if (Read16(regsp) != 0) Push(Read16(regsp)); break; //"?DUP"
        case 0x0EF4: // "SWAP"
        {
            dx = Pop();
            unsigned short ax = Pop();
            Push(dx);
            Push(ax);
        }
        break;
        case 0x0E08: // "2SWAP"
        {
            unsigned short ax = Pop();
            bx = Pop();
            cx = Pop();
            dx = Pop();
            Push(bx);
            Push(ax);
            Push(dx);
            Push(cx);
        }
        break;
        case 0x0EB5: // "ROT"
        {
            dx = Pop();
            bx = Pop();
            unsigned short ax = Pop();
            Push(bx);
            Push(dx);
            Push(ax);
        }
        break;

        // ------------------------------

        case 0x1792: Push(Read16(bx+2) + regdi); /*printf("Read 0x%04x\n", Read16(bx+2)); */break; // di is always the same value. Points to WORD "OPERATOR"
        case 0x0c17: Push(cs); break; // "(CS?)"
        case 0x0F14: Push(regsp); break; // "SP@"
        case 0x49c2: Push(ds); break; // "@DS"
        case 0x0ad1: Push(regdi); break; // "ME"
        case 0x0f05: regsp = Read16(regdi);break; // "SP!"
        case 0x4873: Write16(Pop(), 1); break; // ON
        case 0x4886: Write16(Pop(), 0); break; // "OFF"
        case 0x0D7C: Push((Pop()-cs)<<4); break; // "SEG>ADDR"
        case 0x4abb: // FRND
        {
            unsigned short ax, cx;
            ax = Read16(0x4ab0); // SEED
            cx = 0x7abd;
            ax = ((signed short)cx) * ((signed short)ax);
            ax += 0x1b0f;
            Write16(0x4ab0, ax); // SEED
            Push(ax);
        }
        break;
        case 0x4892: Write8Long(0x40,0x17,0x40); break; // CAPSON

        case 0x910f: // L@PIXEL
        {
            int y = Pop();
            int x = Pop();
            Push(GraphicsReadPixel(x, y));
            break;
        }

        case 0x4b17: // EASY-BITS for SQRT
        {
          // 0x4b17: pop    cx
          // 0x4b18: pop    ax
          // 0x4b19: pop    dx
          // 0x4b1a: pop    bx
          // 0x4b1b: shl    bx,1
          // 0x4b1d: rcl    dx,1
          // 0x4b1f: shl    bx,1
          // 0x4b21: rcl    dx,1
          // 0x4b23: sub    dx,ax
          // 0x4b25: jns    4B2E

          // 0x4b27: add    dx,ax
          // 0x4b29: shl    ax,1
          // 0x4b2b: dec    ax

          // 0x4b2c: jmp    4B32
          // 0x4b2e: inc    ax
          // 0x4b2f: shl    ax,1
          // 0x4b31: inc    ax

          // 0x4b32: loop   4B1B
          // 0x4b34: push   bx
          // 0x4b35: push   dx
          // 0x4b36: push   ax
          cx = Pop();
          unsigned short ax = Pop();
          dx = Pop();
          bx = Pop();
          do
          {
            unsigned int x = ((unsigned int)dx<<16) | bx;
            x <<= 2;
            dx = x >> 16;
            bx = x&0xFFFF;

            dx -= ax;
            if (dx&0x8000)
            {
              dx += ax;
              ax <<= 1;
              ax--;
            } else
            {
              ax++;
              ax <<= 1;
              ax++;
            }
            cx--;
          } while(cx > 0);

          Push(bx);
          Push(dx);
          Push(ax);

        // 0x4b1b: shl    bx,1
        // 0x4b1d: rcl    dx,1
        // 0x4b1f: shl    bx,1
        // 0x4b21: rcl    dx,1

        // 0x4b23: sub    dx,ax
        // 0x4b25: jns    4B2E
        // 0x4b27: add    dx,ax
        // 0x4b29: shl    ax,1
        // 0x4b2b: dec    ax
        // 0x4b2c: jmp    4B32
        // 0x4b2e: inc    ax
        // 0x4b2f: shl    ax,1
        // 0x4b31: inc    ax
        // 0x4b32: loop   4B1B

        // 0x4b34: push   bx
        // 0x4b35: push   dx
        // 0x4b36: push   ax
        }
        break;

        case 0x992d: // ?INVIS
        {
            uint16_t y = Pop();
            uint16_t x = Pop();
            // JNS tests the wrapped difference, while JLE includes overflow.
            Push((int16_t)(y - Read16(0x5b31)) >= 0 &&
                 (int16_t)y <= (int16_t)Read16(0x5b22) &&
                 (int16_t)(x - Read16(0x5b3c)) >= 0 &&
                 (int16_t)x <= (int16_t)Read16(0x5b26));
            break;
        }

        case 0xeb4a: // PRMSAV
        case 0xeb72: // PRMLOD
        case 0xebaa: // RETSAV
        case 0xebd2: // RETJMP
            if (Read16(0x55a5) != 0x8f71) return ERROR;
            Sf1StackWord(mem, ds, addr, &regsp, &regbp, &regsi, &regdi);
#ifdef SDL
            if (addr == 0xebd2) ReplayLog("resume si=%04x bp=%04x",regsi,regbp);
#endif
            break;

        // ------- fract-ov operations -------
        case 0xe770: FRACT_FILLARRAY(); break;
        case 0xe537: FRACT_StoreHeight(); break;
        case 0xe75e: FRACT_FRACTALIZE(); break;

        default:
            printf("unknown opcode 0x%04x at si = 0x%04x\n", addr, regsi);
            PrintCallstacktrace(bx);
            fflush(stdout);
            return ERROR;
        break;
    }
    return OK;
}

void SaveSTARFLT()
{
    FILE *fp;
    int ret;
    fp = fopen("starflt1-in/STARPAT.COM", "wb");
    if (fp == NULL)
    {
        fprintf(stderr, "Error: Cannot write file %s\n", FILESTAR0);
        exit(1);
    }
    ret = fwrite(&mem[0x100], FILESTAR0SIZE, 1, fp);
    fclose(fp);
}

static int LoadSTARFLT(void)
{
    memset(mem, 0, 0x10000);
    return TryReadReference(FILESTAR0, mem + 0x100, FILESTAR0SIZE) &&
           TryReadReference(FILESTARA, STARA, sizeof STARA) &&
           TryReadReference(FILESTARB, STARB, sizeof STARB);
}

void EnableDebug()
{
  debuglevel = 1;
}

enum RETURNCODE Step()
{
    unsigned short ax = Read16(regsi); // si is the forth program counter
    regsi += 2;
    unsigned short bx = ax;
    unsigned short execaddr = Read16(bx);
    //if (regsi-2 == 0xea37) printf(" enter %s\n", FindWord(bx+2, -1));

    if (debuglevel)
    {
      int ovidx = GetOverlayIndex(Read16(0x55a5));
      printf("si=0x%04x exec=0x%04x word=0x%04x sp=0x%04x ov=%2i", regsi-2, execaddr, bx+2, regsp, ovidx);
      printf(" %s\n", FindWord(bx+2, -1));
    }

    if (bx == 0xe121-2) printf("lookup 0x%04x 0x%04x 0x%04x\n", Read16(regsp), Read16(regsp+2), Read16(regsp+4));
    if (execaddr == 0xe114) printf("iaddr 0x%04x 0x%04x 0x%04x\n", Read16(regsp), Read16(regsp+2), Read16(regsp+4));

/*
    if (bx == 0x79f4-2) // >C+S
    {
      printf(">C+S 0x%02x 0x%02x\n", Read16(regsp), Read16(regsp+2));
      PrintCallstacktrace(bx);
    }
*/
    enum RETURNCODE ret = Call(execaddr, bx);
    return ret;
}

int InitEmulator(void)
{
#ifdef SDL
    planetWords = 0;
#endif
    regbp = 0xd4a7 + 0x100 + 0x80; // call stack
    regsp = 0xd4a7 + 0x100;  // initial parameter stack
    if (!LoadSTARFLT()) return 0;
    useToolNames = 0;
    // Initial BIOS/DOS values. Guest installs must be visible to (!OLD).
    Write16Long(0, 0x410, 0xd426);
    Write16Long(0, 0, 0x1060);
    Write16Long(0, 2, 0xf000);
    Write16Long(0, 9*4, 0xe987);
    Write16Long(0, 9*4+2, 0xf000);
    Write16Long(0, 0x1b*4, 0x1060);
    Write16Long(0, 0x1b*4+2, 0xf000);
    Write16Long(0, 0x24*4, 0x110);
    Write16Long(0, 0x24*4+2, 0x118);
    memset(inputbuffer, 0, sizeof(inputbuffer));
    return 1;
}
