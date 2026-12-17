#include "uart.h"

#include <stdio.h>
#include <string.h>

static void stdout_sink(void *user, uint8_t byte)
{
    (void)user;
    fputc(byte, stdout);
    if (byte == '\n')
        fflush(stdout);
}

void uart_init(uart_t *uart, uart_sink sink, void *sink_user)
{
    memset(uart, 0, sizeof *uart);
    uart->sink = sink ? sink : stdout_sink;
    uart->sink_user = sink_user;
}

static uint8_t read_reg(const uart_t *uart, uint32_t reg)
{
    switch (reg) {
    case UART_REG_THR:
        return 0; /* RBR: no receive path yet */
    case UART_REG_LSR:
        return (uint8_t)(UART_LSR_THRE | UART_LSR_TEMT);
    default:
        return uart->regs[reg];
    }
}

static void write_reg(uart_t *uart, uint32_t reg, uint8_t byte)
{
    switch (reg) {
    case UART_REG_THR:
        uart->sink(uart->sink_user, byte);
        break;
    case UART_REG_LSR:
        break; /* read-only */
    default:
        uart->regs[reg] = byte;
        break;
    }
}

static bool uart_read(void *ctx, uint32_t offset, unsigned size, uint32_t *value)
{
    const uart_t *uart = ctx;
    uint32_t v = 0;
    unsigned i;
    for (i = 0; i < size; i++)
        v |= (uint32_t)read_reg(uart, offset + i) << (8 * i);
    *value = v;
    return true;
}

static bool uart_write(void *ctx, uint32_t offset, unsigned size, uint32_t value)
{
    uart_t *uart = ctx;
    unsigned i;
    for (i = 0; i < size; i++)
        write_reg(uart, offset + i, (uint8_t)(value >> (8 * i)));
    return true;
}

mmio_device uart_device(uart_t *uart, uint32_t base)
{
    mmio_device dev;
    dev.name = "uart";
    dev.base = base;
    dev.size = UART_SIZE;
    dev.ctx = uart;
    dev.read = uart_read;
    dev.write = uart_write;
    return dev;
}
