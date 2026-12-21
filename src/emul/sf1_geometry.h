#ifndef SF1_GEOMETRY_H
#define SF1_GEOMETRY_H

#include <stdint.h>
#include "../cpu/cpu.h"

// Wrap 8086 physical addresses at 1 MiB, including the high byte of a word.
static inline unsigned FarRead(unsigned segment, uint16_t offset, int wide)
{
    unsigned p = (segment << 4) + offset;
    return m[p & 0xfffff] | (wide ? m[(p + 1) & 0xfffff] << 8 : 0);
}

static inline void FarWrite(unsigned segment, uint16_t offset, int wide, unsigned value)
{
    unsigned p = (segment << 4) + offset;
    m[p & 0xfffff] = value;
    if (wide) m[(p + 1) & 0xfffff] = value >> 8;
}

int Quarter(int a, int b, unsigned step);
void TransformPoints(unsigned op);
void ClassifyVertices(void);
void ClipVertices(void);
void ScanPolygon(void);
void FillScans(void);
void Ellipse(int extent);
#endif
