/* Tiny freestanding runtime for the sample programs.
 * Uses only RV32I: no multiply/divide, so no libgcc is needed. */
#ifndef RUNTIME_H
#define RUNTIME_H

#include <stddef.h>

#define UART_BASE 0x10000000u

void uart_putc(char c);
void uart_puts(const char *s);
void print_uint(unsigned v);
void print_int(int v);

void *memset(void *dst, int c, size_t n);
void *memcpy(void *dst, const void *src, size_t n);

#endif
