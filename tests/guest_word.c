// Execute one original 16-bit word up to a specified instruction boundary.
// Binary input and output: SP, BP, SI, DI (little endian), then the 64 KiB segment.
#include <stdint.h>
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

int main(int argc, char **argv)
{
    if (argc != 3 && argc != 4) return 2;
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
    struct timer_sample sample = {0};
    uc_hook hook;
    if (argc == 4) {
        sample.value = strtoul(argv[3], NULL, 0);
        checked(uc_hook_add(cpu, &hook, UC_HOOK_INSN, timer_read, &sample,
                            1, 0, UC_X86_INS_IN));
    }
    checked(uc_emu_start(cpu, start, stop, 0, 4096));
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
    return fwrite(image, 1, sizeof image, stdout) == sizeof image ? 0 : 1;
}
