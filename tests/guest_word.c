// Execute one original 16-bit word up to a specified instruction boundary.
// Binary input and output: SP, BP, SI, DI (little endian), then the 64 KiB segment.
#include <stdint.h>
#include <string.h>
#include "../src/cpu/cpu.h"
#include "../src/emul/call.h"
#include "../src/emul/guest_time.h"
#include "../src/emul/sf1_stack.h"
#include <stdio.h>
#include <stdlib.h>
#include <unicorn/unicorn.h>

static void checked(uc_err error)
{
    if (error != UC_ERR_OK) {
        fprintf(stderr, "guest word: %s\n", uc_strerror(error));
        exit(1);
    }
}

// Supply one latched PIT channel 0 sample. The original TIME reads low then high.
struct timer_sample {
    unsigned value, reads;
};

static uint32_t timer_read(uc_engine *cpu, uint32_t port, int size, void *user)
{
    struct timer_sample *sample = user;
    if (port != 0x40 || size != 1 || sample->reads >= 2) {
        fprintf(stderr, "Unexpected PIT read\n");
        exit(1);
    }
    return (sample->value >> (8 * sample->reads++)) & 255;
}

// A single hardware divide fault per fixture. Unicorn reports the faulting
// IP. Stack the 8086 next IP and let the original XOR/XOR/IRET run.
static void divide_fault(uc_engine *cpu, uint32_t n, void *unused)
{
    uint16_t ip, sp;
    uint32_t flags;
    checked(uc_reg_read(cpu, UC_X86_REG_IP, &ip));
    checked(uc_reg_read(cpu, UC_X86_REG_SP, &sp));
    checked(uc_reg_read(cpu, UC_X86_REG_EFLAGS, &flags));
    uint8_t insn[2];
    checked(uc_mem_read(cpu,ip,insn,2));
    if (n || (insn[0] != 0xf6 && insn[0] != 0xf7) || insn[1] < 0xf0)
        exit(1);
    uint8_t frame[6] = {0};
    StackWrite(frame,0,ip+2);
    StackWrite(frame,4,flags);
    sp -= 6;
    checked(uc_mem_write(cpu,sp,frame,6));
    checked(uc_reg_write(cpu,UC_X86_REG_SP,&sp));
    ip = 0x1c7;
    checked(uc_reg_write(cpu,UC_X86_REG_IP,&ip));
}

int main(int argc, char **argv)
{
    if (argc != 3 && argc != 4 && argc != 5) return 2;
    unsigned start = strtoul(argv[1], NULL, 0), stop = strtoul(argv[2], NULL, 0);
    static uint8_t image[65536 + 8];
    if (fread(image, 1, sizeof image, stdin) != sizeof image) return 2;
    uc_engine *cpu;
    checked(uc_open(UC_ARCH_X86, UC_MODE_16, &cpu));
    checked(uc_mem_map(cpu, 0, 65536, UC_PROT_ALL));
    checked(uc_mem_write(cpu, 0, image + 8, 65536));
    int regs[] = {UC_X86_REG_SP, UC_X86_REG_BP, UC_X86_REG_SI, UC_X86_REG_DI};
    for (int i = 0; i < 4; i++) {
        uint16_t value = image[i*2] | (image[i*2+1] << 8);
        checked(uc_reg_write(cpu, regs[i], &value));
    }
    // Compare the SF1 words in a flat test segment. Use the same ES
    // scratch value as the interpreter for ?IID.
    int compare = argc == 5;
    if (compare) {
        uint16_t es = 0x192;
        checked(uc_reg_write(cpu, UC_X86_REG_ES, &es));
        mem = m;
        memcpy(mem, image + 8, 65536);
        regsp = StackRead(image, 0);
        regbp = StackRead(image, 2);
        regsi = StackRead(image, 4);
        uint16_t bx = strtoul(argv[4],NULL,0);
        checked(uc_reg_write(cpu, UC_X86_REG_BX, &bx));
        if (start == 0x1697) { // NEXT through a bounded thread to a sentinel CFA
            unsigned budget = 1024;
            while (Read16(regsi) != bx) {
                if (!budget-- || Step() != OK) return 1;
            }
            regsi += 2;
        } else if (Call(start, bx) != OK) return 1;
        // CBLTP saves DS. This fixture relocates the guest segment to 0.
        if (start == 0xe8f3 || start == 0xefd9) {
            if (Read16(0x58aa) != 0x192) return 1;
            Write16(0x58aa,0);
        }
    }
    struct timer_sample sample = {0};
    uc_hook hook;
    if (compare) checked(uc_hook_add(cpu,&hook,UC_HOOK_INTR,divide_fault,NULL,1,0));
    if (argc == 4) {
        sample.value = strtoul(argv[3], NULL, 0);
        checked(uc_hook_add(cpu, &hook, UC_HOOK_INSN, timer_read, &sample,
                            1, 0, UC_X86_INS_IN));
    }
    // Differential checks use a private copy of the initial guest cells.
    int stack = start == 0xeb4a || start == 0xeb72 || start == 0xebaa || start == 0xebd2;
    static uint8_t copy[sizeof image];
    if (stack) {
        memcpy(copy, image, sizeof image);
        uint16_t sp = StackRead(copy, 0), bp = StackRead(copy, 2);
        uint16_t si = StackRead(copy, 4), di = StackRead(copy, 6);
        Sf1StackWord(copy + 8, 0, start, &sp, &bp, &si, &di);
        StackWrite(copy, 0, sp);
        StackWrite(copy, 2, bp);
        StackWrite(copy, 4, si);
        StackWrite(copy, 6, di);
    }
    uint8_t expected[512];
    memcpy(expected, image + 8, sizeof expected);
    if (start == 0x2a9a) ClockSample(expected, sample.value);
    if (start == 0x18e) ClockInterrupt(expected);
    checked(uc_emu_start(cpu, start, stop, 0, start == 0x90f9 ? 10000 : 4096));
    if (argc == 4 && sample.reads != 2) return 1;
    uint16_t ip;
    checked(uc_reg_read(cpu, UC_X86_REG_IP, &ip));
    if (ip != stop) {
        fprintf(stderr, "ended at %04x, expected %04x\n", ip, stop);
        return 1;
    }
    for (int i = 0; i < 4; i++) {
        uint16_t value;
        checked(uc_reg_read(cpu, regs[i], &value));
        image[i*2] = value;
        image[i*2+1] = value >> 8;
    }
    checked(uc_mem_read(cpu, 0, image + 8, 65536));
    checked(uc_close(cpu));
    if ((start == 0x2a9a || start == 0x18e) &&
        memcmp(image + 8 + 0x188, expected + 0x188, 0x1b8 - 0x188)) {
        fprintf(stderr, "Guest clock diverged at %04x (PIT %04x)\n", start, sample.value);
        return 1;
    }
    // Ignore dead scratch pushes below SP. Compare live stack, all six
    // arrays and guest variables, including the search scratch cells.
    unsigned limit = start == 0x1697 ? 0xf600 : 0xf000;
    if (compare && (regsp != StackRead(image, 0) || regbp != StackRead(image, 2) ||
                 regsi != StackRead(image, 4) || memcmp(mem, image + 8, limit) ||
                 memcmp(mem + regsp, image + 8 + regsp, 65536 - regsp))) {
        fprintf(stderr, "Handler %04x diverged, SP %04x vs %04x\n", start, regsp, StackRead(image,0));
        for (unsigned i = 0; i < 65536; i++)
            if ((i < limit || i >= regsp) && mem[i] != image[8+i])
                fprintf(stderr, "%04x: %02x vs %02x\n",i,mem[i],image[8+i]);
        return 1;
    }
    if (stack && memcmp(copy, image, sizeof image)) {
        fprintf(stderr, "SF1 stack registers or memory diverged at %04x\n", start);
        return 1;
    }
    return fwrite(image, 1, sizeof image, stdout) == sizeof image ? 0 : 1;
}
