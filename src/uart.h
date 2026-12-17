/* Minimal 16550-style UART, transmit only.
 *
 * Register window (byte offsets from the base address):
 *   0  THR  write: transmit the byte; read: RBR, always 0 (no input yet)
 *   5  LSR  read-only: always reports "transmitter empty" (0x60)
 *   other offsets are scratch registers that read back what was written,
 *   so typical 16550 initialisation code runs unchanged.
 */
#ifndef RVEMU_UART_H
#define RVEMU_UART_H

#include <stdint.h>

#include "memory.h"

#define UART_BASE 0x10000000u
#define UART_SIZE 8u

#define UART_REG_THR 0u
#define UART_REG_LSR 5u
#define UART_LSR_THRE 0x20u
#define UART_LSR_TEMT 0x40u

typedef void (*uart_sink)(void *user, uint8_t byte);

typedef struct {
    uart_sink sink;
    void *sink_user;
    uint8_t regs[UART_SIZE];
} uart_t;

/* sink == NULL sends output to stdout. */
void uart_init(uart_t *uart, uart_sink sink, void *sink_user);

/* Builds the bus descriptor for this UART at the given base address. */
mmio_device uart_device(uart_t *uart, uint32_t base);

#endif
