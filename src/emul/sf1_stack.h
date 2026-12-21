#ifndef SF1_STACK_H
#define SF1_STACK_H

#include <stdint.h>

// GAME-OV primitives, from entry through the instruction before NEXT.
// MOVSB is forward and offsets wrap within the guest segment.
static inline uint16_t StackRead(const uint8_t *ds, uint16_t p)
{
    return ds[p] | ds[(uint16_t)(p + 1)] << 8;
}

static inline void StackWrite(uint8_t *ds, uint16_t p, uint16_t value)
{
    ds[p] = value;
    ds[(uint16_t)(p + 1)] = value >> 8;
}

static inline void Sf1StackWord(uint8_t *ds, uint16_t segment, unsigned op, uint16_t *sp, uint16_t *bp,
                                uint16_t *si, uint16_t *di)
{
    uint16_t block = StackRead(ds, *sp);
    *sp += 2;
    int params = op == 0xeb4a || op == 0xeb72;
    unsigned size = params ? 1000 : 220;
    uint16_t base = StackRead(ds, params ? 0x78c : 0x78e) - size;
    uint16_t data = block + 2;
    if (op == 0xeb4a || op == 0xebaa) // PRMSAV, RETSAV
    {
        StackWrite(ds, block, params ? *sp : *bp);
        // These temporary pushes are part of the saved parameter image.
        StackWrite(ds, *sp - 2, *si);
        StackWrite(ds, *sp - 4, *di);
        for (unsigned i = 0; i < size; i++)
            ds[data++] = ds[base++];
    }
    else if (params) // PRMLOD
    {
        *sp = StackRead(ds, block);
        StackWrite(ds, *bp - 2, *si);
        StackWrite(ds, *bp - 4, *di);
        StackWrite(ds, *sp - 2, segment); // push ds, pop es
        for (unsigned i = 0; i < size; i++)
            ds[base++] = ds[data++];
        *sp += StackRead(ds, 0xde72);
        *si = StackRead(ds, *bp - 2);
        *di = StackRead(ds, *bp - 4);
    }
    else // RETJMP
    {
        StackWrite(ds, *sp - 4, segment);
        *bp = StackRead(ds, block);
        StackWrite(ds, *sp - 2, *di);
        for (unsigned i = 0; i < size; i++)
            ds[base++] = ds[data++];
        *bp += StackRead(ds, 0xde6e);
        *si = StackRead(ds, *bp);
        *bp += 2;
    }
}
#endif
