#include "test.h"

int g_checks;
int g_failures;
const char *g_test = "";

static void capture_sink(void *user, uint8_t byte)
{
    fixture *fx = user;
    if (fx->out_len + 1 < sizeof fx->out) {
        fx->out[fx->out_len++] = (char)byte;
        fx->out[fx->out_len] = '\0';
    }
}

void fx_init(fixture *fx)
{
    mmio_device dev;
    memset(fx, 0, sizeof *fx);
    if (!bus_init(&fx->bus, RAM_BASE, RAM_SIZE)) {
        fprintf(stderr, "fatal: cannot allocate RAM\n");
        exit(1);
    }
    uart_init(&fx->uart, capture_sink, fx);
    dev = uart_device(&fx->uart, UART_BASE);
    if (!bus_add_device(&fx->bus, &dev)) {
        fprintf(stderr, "fatal: cannot map UART\n");
        exit(1);
    }
    cpu_init(&fx->cpu, &fx->bus, RAM_BASE);
}

void fx_free(fixture *fx)
{
    bus_free(&fx->bus);
}

cpu_state fx_exec_at(fixture *fx, uint32_t addr, uint32_t raw)
{
    CHECK(bus_write(&fx->bus, addr, 4, raw));
    fx->cpu.pc = addr;
    fx->cpu.state = CPU_RUNNING;
    fx->cpu.exc = RV_EXC_NONE;
    return cpu_step(&fx->cpu);
}

cpu_state fx_exec(fixture *fx, uint32_t raw)
{
    return fx_exec_at(fx, RAM_BASE, raw);
}

int main(void)
{
    run_isa_tests();
    run_system_tests();

    if (g_failures) {
        printf("FAILED: %d of %d checks failed\n", g_failures, g_checks);
        return 1;
    }
    printf("OK: %d checks passed\n", g_checks);
    return 0;
}
