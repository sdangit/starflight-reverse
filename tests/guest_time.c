#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "../src/emul/guest_time.h"

int main(void)
{
    // The half-period reload is visible to TIME without a new BIOS tick.
    GuestPit pit = {32767000};
    assert(PitCounter(&pit) == 2);
    pit.phase += 1000;
    assert(PitCounter(&pit) == 0);
    assert(!PitMillisecond(&pit) && PitCounter(&pit) == 0xf6ae);
    pit.phase = 0;
    uint8_t ds[512] = {0};
    ClockStore(ds, 0x1a0, 55);
    ClockStore(ds, 0x1ae, 15);
    ClockStore(ds, 0x1b5, 54);
    ClockStore(ds, 0x18c, 1);
    ClockStore(ds, 0x193, 55);
    for (int ms = 1; ms <= 55; ms++)
        assert(PitMillisecond(&pit) == (ms == 55));
    ClockInterrupt(ds);
    assert(ClockWord(ds, 0x18a) == 55 && ClockWord(ds, 0x193) == 54);
    assert(ClockWord(ds, 0x18c) == 15);
    ClockSample(ds, 0x8000);
    assert(ClockWord(ds, 0x18a) == 87 && ClockWord(ds, 0x193) == 22);

    // A menu can restore the clock without rewinding the device.
    ClockStore(ds, 0x188, 0xffff);
    ClockStore(ds, 0x18a, 0xfff0);
    ClockSample(ds, 0xfc00);
    assert(ClockWord(ds, 0x18a) == 0xfff1 && ClockWord(ds, 0x193) == 21);
    ClockInterrupt(ds);
    assert(ClockWord(ds, 0x188) == 0 && ClockWord(ds, 0x18a) == 6);
    assert(ClockWord(ds, 0x193) == 55 && ClockWord(ds, 0x18c) == 14);

    pit.phase = 0;
    unsigned ticks = 0;
    for (uint64_t ms = 1; ms <= 3600000; ms++)
    {
        ticks += PitMillisecond(&pit);
        uint64_t cycles = ms * 1193182 / 1000;
        assert(ticks == cycles / 65536 && PitCounter(&pit) == (uint16_t)(-2 * cycles));
    }
    puts("Guest clock rollover, menu restore, PIT counter and one-hour tick count passed");
}
