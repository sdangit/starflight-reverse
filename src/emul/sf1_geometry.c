// SF1 ORBIT-OV and the resident clipping and scan routines.
// All vertex lists use the game's (y,x) ordering.
#include "sf1_geometry.h"
#include "sf1_divide.h"
#include "graphics.h"

static int halfway(int a, int b)
{
    return (int16_t)(a+b+1) >> 1;
}

// DD14 dispatches to five interpolation routines with intermediate rounding.
int Quarter(int a, int b, unsigned step)
{
    if (!step) return a;
    if (step == 4) return b;
    int mid = halfway(a,b);
    return step == 2 ? mid : halfway(mid, step == 1 ? a : b);
}

enum { COUNT = 0x5686, VIN = 0x569b, VOUT = 0x56a6, OIN = 0x56b0, OOUT = 0x56bb,
       LEFT = 0x5738, RIGHT = 0x5745, BELOW = 0x5752, ABOVE = 0x575f,
       SCAN = 0x57d9, YMIN = 0x57ec, YMAX = 0x57f7 };

static int cell(unsigned addr) { return (int16_t)Read16(addr); }

void TransformPoints(unsigned op)
{
    unsigned seg = Read16(0x5dd3), n = Read16(COUNT);
    unsigned in = Read16(VIN), tmp = Read16(0x5dde), out = Read16(VOUT);
    if (op == 0xe16b) {
        for (unsigned i = 0; i < 3*n; i++)
            FarWrite(seg, tmp+i, 0, FarRead(seg, in+i, 0) - Read8(0xdbd4+4*(i%3)));
    } else if (op == 0xe1b6) {
        for (int axis = 0; axis < 3; axis++) {
            unsigned row = 0xdcc2 + 8*axis;
            Write16(0xdc0c, Read16(row+6));
            for (unsigned i = 0; i < n; i++) {
                int v = cell(0xdc0c);
                for (int j = 0; j < 3; j++)
                    v += (int8_t)FarRead(seg, tmp+3*i+j, 0) * (int8_t)Read8(row+2*j);
                FarWrite(seg, out+6*i+2*axis, 1, v);
            }
        }
    } else {
        for (unsigned i = 0; i < n; i++, out += 6) {
            int z = (int16_t)FarRead(seg, out+4, 1);
            for (int j = 1; j >= 0; j--) {
                int v = (int16_t)FarRead(seg, out+2*j, 1);
                int projected = Sf1Signed(v * cell(j ? 0xdc14 : 0xdc10), z).quotient;
                FarWrite(seg, out+2*j, 1, projected + cell(j ? 0x5dec : 0x5dfa));
            }
        }
    }
}

static int outside(int x, int y)
{
    return (x < cell(LEFT)) | ((x > cell(RIGHT)) << 1) |
           ((y < cell(BELOW)) << 2) | ((y > cell(ABOVE)) << 3);
}

void ClassifyVertices(void)
{
    int all = 15, any = 0;
    for (int i = 0; i < Read16(COUNT); i++) {
        unsigned p = Read16(VIN) + 4*i;
        int mask = outside(cell(p+2), cell(p));
        Write8(Read16(OIN)+i, mask);
        all &= mask;
        any |= mask;
    }
    Write16(0x56e8, all);
    Write16(0x56dc, any);
}

static void emit(int x, int y, int mask)
{
    unsigned n = Read16(0x5691), p = Read16(VOUT) + 4*n;
    Write16(p, y);
    Write16(p+2, x);
    Write8(Read16(OOUT)+n, mask);
    Write16(0x5691, n+1);
}

static void swap_cells(int a, int b)
{
    int t = Read16(a);
    Write16(a, Read16(b));
    Write16(b, t);
}

// Sutherland-Hodgman in the guest's boundary order. For an open path
// the first point has no incoming edge. Closed paths omit duplicate hits.
void ClipVertices(void)
{
    ClassifyVertices();
    if (Read16(0x56e8)) { Write16(COUNT, 0); return; }
    int open = Read16(0x56f4) == 1;
    for (int edge = 0x5253; edge < 0x5267 && Read16(COUNT); edge += 5) {
        int mask = Read8(edge);
        if (!(mask & Read16(0x56dc))) continue;
        int horizontal = Read8(edge+2), limit = cell(edge+3);
        Write16(0x5728, Read16(edge));
        Write16(0x56cf, horizontal);
        Write16(0x572c, limit);
        Write16(0x5691, 0);
        int n = Read16(COUNT), prev = open ? 0 : n-1;
        for (int i = 0; i < n; prev = i++) {
            unsigned p = Read16(VIN)+4*i, q = Read16(VIN)+4*prev;
            int x = cell(p+2), y = cell(p);
            int code = Read8(Read16(OIN)+i);
            if ((code ^ Read8(Read16(OIN)+prev)) & mask) {
                int a = horizontal ? y : x, b = cell(q+(horizontal ? 0 : 2));
                int c = horizontal ? x : y, d = cell(q+(horizontal ? 2 : 0));
                if (a != b && (open || (a != limit && b != limit))) {
                    int cross = (int16_t)(c + Sf1Signed((int16_t)(limit-a)*(int16_t)(d-c), b-a).quotient);
                    int ix = horizontal ? cross : limit, iy = horizontal ? limit : cross;
                    // INT/O stores a word, clearing the following outcode.
                    Write16(Read16(OOUT)+Read16(0x5691),outside(ix,iy));
                    emit(ix, iy, outside(ix,iy));
                }
            }
            if (!(code & mask)) emit(x,y,code);
            Write16(0x5704,x); Write16(0x5708,y); Write8(0x570c,code);
            Write16(0x5710,x); Write16(0x5714,y); Write8(0x5718,code);
        }
        // Final SI, DI, BX, BP left in scratch by the guest XCHGs.
        Write16(0x56bf,Read16(VIN)+4*n);
        Write16(0x56c3,Read16(VOUT)+4*Read16(0x5691));
        Write16(0x56c7,Read16(OIN)+n);
        Write16(0x56cb,Read16(OOUT)+Read16(0x5691));
        swap_cells(VIN,VOUT);
        swap_cells(OIN,OOUT);
        Write16(COUNT, Read16(0x5691));
    }
}

// SCAN stores two byte-sized endpoints per row. Mirror the guest edge
// walk with ties kept on the current minor coordinate.
void ScanPolygon(void)
{
    int n = Read16(COUNT), base = Read16(VIN);
    if (!n) { Write16(YMIN,1); Write16(YMAX,0); return; }
    int low = cell(base), high = low, flat = 0;
    for (int i = 0; i < n; i++) {
        int a = base+4*(i ? i-1 : n-1), b = base+4*i;
        int y = cell(a), x = cell(a+2), ey = cell(b), ex = cell(b+2);
        if (ey < low) low = ey;
        if (ey > high) high = ey;
        if (ey == y) { flat++; continue; }
        int side = ey < y;
        if (side) { int t = x; x = ex; ex = t; t = y; y = ey; ey = t; }
        int sx = ex < x ? -1 : 1, dx = (ex-x)*sx, dy = ey-y;
        int steep = dy >= dx, major = steep ? dy : dx, minor = steep ? dx : dy;
        int ptr = Read16(SCAN)+side;
        Write16(0x57dd,side);
        Write16(0x57e1,ptr);
        for (int j = 0, error = 0; j <= major; j++) {
            Write8(ptr + 2*(uint8_t)y,x);
            if (steep) y++; else x += sx;
            error += minor;
            if (error > major/2) {
                error -= major;
                if (steep) x += sx; else y++;
            }
        }
    }
    Write16(YMIN,low); Write16(YMAX,high); Write16(0x57fb,flat);
    int last = 0x900;
    for (int i = n-1; i >= 0 && flat; i--) {
        int a = base+4*(i ? i-1 : n-1), b = base+4*i;
        int y = cell(a);
        if (y != cell(b)) continue;
        int x = cell(a+2), end = cell(b+2), p = Read16(SCAN)+2*y;
        if (x > end) { int t = x; x = end; end = t; }
        if (last != y || x < Read8(p)) Write8(p,x);
        if (last != y || end > Read8(p+1)) Write8(p+1,end);
        last = y;
    }
}

void FillScans(void)
{
    int middle = Read16(SCAN)+2*((Read16(YMIN)+Read16(YMAX)+1)/2);
    if (Read8(middle) > Read8(middle+1)) return;
    for (int y = cell(YMIN); y <= cell(YMAX) && y < 200; y++) {
        if (y < 0) continue;
        int p = Read16(SCAN)+2*y;
        Write16(0x57ce,y);
        Write16(0x57b7,Read8(p));
        Write16(0x57c2,Read8(p+1));
        // EGA VFline (0487) rejects the whole span. LEFT-1 is 0xff
        // when the viewport starts at zero, not a pixel to clamp.
        if (Read8(p+1) > Read16(RIGHT)) continue;
        for (int x = Read8(p); x <= Read8(p+1); x++)
            GraphicsPixel(x,y,Read16(0x55f2));
    }
    GraphicsUpdate();
}

static void arc_pair(int dx, int dy, int fill)
{
    int mid = cell(0x5a65);
    int l = mid-dx, r = mid+dx;
    if (fill) {
        // EGA SCANELLIP (0b53) encodes empty spans at either edge.
        if (r > cell(RIGHT)) r = cell(RIGHT);
        if (r < cell(LEFT)) r = cell(LEFT)-1;
        if (l < cell(LEFT)) l = cell(LEFT);
        if (l > cell(RIGHT)) l = r+1;
        Write8(0x48c6,l);
        Write8(0x48c7,r);
    }
    for (int s = -1; s <= 1; s += 2) {
        int y = cell(0x5a6e) + s*dy;
        if (y < cell(BELOW) || y > cell(ABOVE)) continue;
        if (fill) {
            Write16(Read16(SCAN)+2*y,Read16(0x48c6));
        } else {
            if (!outside(l,y)) GraphicsPixel(l,y,Read16(0x55f2));
            if (!outside(r,y)) GraphicsPixel(r,y,Read16(0x55f2));
        }
    }
}

void Ellipse(int extent)
{
    int radius = cell(0x5a79), num = cell(0x5a86), den = cell(0x5a93);
    if (extent) {
        int dx = (int16_t)Sf1Signed(radius*num,den).quotient;
        Push(cell(0x5a65)-dx); Push(cell(0x5a6e)-radius);
        Push(cell(0x5a65)+dx); Push(cell(0x5a6e)+radius);
        return;
    }
    int fill = Read16(0x5aa0) == Read16(0x90ec);
    for (int x = 0, y = radius, d = 3-2*radius; x <= y; x++) {
        arc_pair((int16_t)Sf1Signed(x*num,den).quotient, y, fill);
        arc_pair((int16_t)Sf1Signed(y*num,den).quotient, x, fill);
        if (d < 0) d += 4*x+6;
        else { d += 4*(x-y)+10; y--; }
    }
    if (!fill) GraphicsUpdate();
}
