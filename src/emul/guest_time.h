#ifndef GUEST_TIME_H
#define GUEST_TIME_H

#include <stdint.h>

enum { PIT_RATE = 1193182, PIT_PERIOD = 65536 };

// Keep phase independent of the guest-writable TIME words. Units are
// PIT clocks times 1000. Both backends advance by whole milliseconds.
typedef struct { uint32_t phase; } GuestPit;

static inline int PitMillisecond(GuestPit *pit)
{
    pit->phase += PIT_RATE;
    if (pit->phase < PIT_PERIOD * 1000u) return 0;
    pit->phase -= PIT_PERIOD * 1000u;
    return 1;
}

static inline uint16_t PitCounter(const GuestPit *pit)
{
    // Channel 0, square wave (mode 3), divisor 65536. The visible
    // count falls by two and reloads twice per interrupt period.
    return (uint16_t)(0u - 2u * (pit->phase / 1000u));
}

static inline uint16_t ClockWord(const uint8_t *ds, unsigned p)
{
    return ds[p] | (ds[p+1] << 8);
}

static inline void ClockStore(uint8_t *ds, unsigned p, uint16_t value)
{
    ds[p] = value;
    ds[p+1] = value >> 8;
}

// Original guest double cells store the high word first.
static inline void ClockAdd(uint8_t *ds, uint16_t amount)
{
    uint32_t value = (uint32_t)ClockWord(ds, 0x188) << 16 | ClockWord(ds, 0x18a);
    value += amount;
    ClockStore(ds, 0x188, value >> 16);
    ClockStore(ds, 0x18a, value);
}

// INT 1Ch at 018e uses a self-modifying ADD immediate (0193).
// TIME may already have consumed part or all of this tick's credit.
static inline void ClockInterrupt(uint8_t *ds)
{
    ClockAdd(ds, ClockWord(ds, 0x193));
    uint16_t count = ClockWord(ds, 0x18c) - 1;
    ClockStore(ds, 0x193, ClockWord(ds, count ? 0x1a0 : 0x1b5));
    ClockStore(ds, 0x18c, count ? count : ClockWord(ds, 0x1ae));
}

// TIME at 2a9a negates the latched PIT count, then rounds its high
// byte divided by four using SHR, RCR and ADC. Credit is normally 0..55.
static inline void ClockSample(uint8_t *ds, uint16_t counter)
{
    unsigned elapsed = ((uint16_t)(0u - counter) + 512u) >> 10;
    uint16_t credit = ClockWord(ds, 0x193);
    uint16_t used = (int16_t)credit < (int)elapsed ? credit : elapsed;
    ClockAdd(ds, used);
    ClockStore(ds, 0x193, credit - used);
}

// The 320x200 EGA and VGA modes measured in DOSBox use 70.086 Hz.
// Model the falling edge at millisecond resolution, independent of host FPS.
static inline int RetraceEdge(uint64_t milliseconds)
{
    return milliseconds * 70086 % 1000000 < 70086;
}

#endif
