// Test-only dispatch hook. Skip the flight and cutscene, then run the actual
// DPART-OV bank transaction and flags immediately before starting PORTM.
#include <assert.h>
#include <string.h>
#include "../src/cpu/cpu.h"
#include "../src/emul/call.h"

enum RETURNCODE EndgameStep(void)
{
    enum { scratch = 0x300, bytes = 0xf0d2-0xf0ac + 4 };
    static unsigned char saved[bytes];
    static int state;
    if (!state && regsi == 0xf48f && Read16(0x55a5) == 0x8f71) {
        assert(Read16(regsi) == 0xd415);
        const unsigned char *depart = STARB + (0x696c0 - sizeof STARA);
        memcpy(saved,mem+scratch,bytes);
        memcpy(mem+scratch,depart+(0xf0ac-0xef50),bytes-4);
        memcpy(mem+scratch+bytes-4,depart+(0xf4be - 0xef50),4);
        Write16(0x5e74,42);
        regsi = scratch;
        state = 1;
    } else if (state == 1 && regsi == scratch+bytes) {
        assert(Read16(0x567c) == 42 && Read16(0x5c53) == 1);
        memcpy(mem+scratch,saved,bytes);
        regsi = 0xf48f;
        state = 2;
    }
    return Step();
}
