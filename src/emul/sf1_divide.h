#ifndef SF1_DIVIDE_H
#define SF1_DIVIDE_H

#include <stdint.h>

// SF1 SET0/ selects 0192:01c7 for an 8086 return IP. The guest handler
// clears AX and DX on both zero divisor and quotient overflow before IRET.
// Use a wide host quotient so even INT32_MIN / -1 is defined.
typedef struct { uint16_t quotient, remainder; } Sf1Division;

static inline Sf1Division Sf1Divide(int64_t numerator, int divisor, int low, int high)
{
    if (divisor) {
        int64_t q = numerator / divisor;
        if (q >= low && q <= high)
            return (Sf1Division){(uint16_t)q, (uint16_t)(numerator % divisor)};
    }
    return (Sf1Division){0,0};
}

static inline Sf1Division Sf1Unsigned(uint32_t numerator, uint16_t divisor)
{
    return Sf1Divide(numerator, divisor, 0, UINT16_MAX);
}

static inline Sf1Division Sf1Signed(int32_t numerator, int16_t divisor)
{
    return Sf1Divide(numerator, divisor, INT16_MIN, INT16_MAX);
}
#endif
