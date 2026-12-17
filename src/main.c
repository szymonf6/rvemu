/* rvemu - RISC-V RV32I emulator command-line front end. */
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#include "cpu.h"
#include "elf.h"
#include "memory.h"
#include "uart.h"

#define EXIT_USAGE 2
#define EXIT_EMULATOR_ERROR 255

static void usage(FILE *out)
{
    fprintf(out,
            "usage: rvemu [--trace] program.elf\n"
            "\n"
            "  --trace     log pc, decoded instruction and changed registers to stderr\n"
            "  -h, --help  show this help\n"
            "\n"
            "The program stops at ecall/ebreak; its a0 becomes the exit code.\n");
}

int main(int argc, char **argv)
{
    const char *path = NULL;
    int trace = 0;
    int i;
    bus_t bus;
    uart_t uart;
    mmio_device uart_dev;
    cpu_t cpu;
    uint32_t entry;
    char msg[512];

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--trace") == 0) {
            trace = 1;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            usage(stdout);
            return 0;
        } else if (argv[i][0] == '-' && argv[i][1] != '\0') {
            fprintf(stderr, "rvemu: unknown option '%s'\n", argv[i]);
            usage(stderr);
            return EXIT_USAGE;
        } else if (path) {
            fprintf(stderr, "rvemu: only one program may be given\n");
            usage(stderr);
            return EXIT_USAGE;
        } else {
            path = argv[i];
        }
    }
    if (!path) {
        usage(stderr);
        return EXIT_USAGE;
    }

#ifdef _WIN32
    /* Guest output is raw bytes: do not turn \n into \r\n. */
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    if (trace) /* keep UART output and trace lines in order */
        setvbuf(stdout, NULL, _IONBF, 0);

    if (!bus_init(&bus, RVEMU_RAM_BASE, RVEMU_RAM_SIZE)) {
        fprintf(stderr, "rvemu: cannot allocate RAM\n");
        return EXIT_EMULATOR_ERROR;
    }
    uart_init(&uart, NULL, NULL);
    uart_dev = uart_device(&uart, UART_BASE);
    if (!bus_add_device(&bus, &uart_dev)) {
        fprintf(stderr, "rvemu: cannot map UART\n");
        bus_free(&bus);
        return EXIT_EMULATOR_ERROR;
    }

    if (!elf_load_file(&bus, path, &entry, msg, sizeof msg)) {
        fprintf(stderr, "rvemu: %s: %s\n", path, msg);
        bus_free(&bus);
        return EXIT_EMULATOR_ERROR;
    }

    cpu_init(&cpu, &bus, entry);
    cpu.x[2] = RVEMU_RAM_BASE + RVEMU_RAM_SIZE; /* sp: top of RAM */
    cpu.trace = trace ? stderr : NULL;

    cpu_run(&cpu, 0);
    fflush(stdout);

    if (cpu.state == CPU_FAULT) {
        cpu_describe_fault(&cpu, msg, sizeof msg);
        fprintf(stderr, "rvemu: error: %s\n", msg);
        bus_free(&bus);
        return EXIT_EMULATOR_ERROR;
    }

    if (trace)
        fprintf(stderr, "rvemu: %s after %" PRIu64 " instructions, exit code %" PRIu32 "\n",
                cpu.exc == RV_EXC_BREAKPOINT ? "ebreak" : "ecall", cpu.instret + 1u,
                cpu.exit_code);

    bus_free(&bus);
    return (int)(cpu.exit_code & 0xffu);
}
