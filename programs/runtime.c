#include "runtime.h"

#define UART_THR ((volatile unsigned char *)(UART_BASE + 0))
#define UART_LSR ((volatile unsigned char *)(UART_BASE + 5))
#define UART_LSR_THRE 0x20

void uart_putc(char c)
{
    while ((*UART_LSR & UART_LSR_THRE) == 0)
        ;
    *UART_THR = (unsigned char)c;
}

void uart_puts(const char *s)
{
    while (*s)
        uart_putc(*s++);
}

/* Decimal printing by repeated subtraction: RV32I has no divide. */
void print_uint(unsigned v)
{
    static const unsigned pow10[] = {
        1000000000u, 100000000u, 10000000u, 1000000u, 100000u,
        10000u, 1000u, 100u, 10u, 1u};
    int started = 0;
    unsigned i;

    for (i = 0; i < sizeof pow10 / sizeof pow10[0]; i++) {
        char digit = '0';
        while (v >= pow10[i]) {
            v -= pow10[i];
            digit++;
        }
        if (digit != '0' || started || pow10[i] == 1u) {
            uart_putc(digit);
            started = 1;
        }
    }
}

void print_int(int v)
{
    if (v < 0) {
        uart_putc('-');
        print_uint(0u - (unsigned)v);
    } else {
        print_uint((unsigned)v);
    }
}

void *memset(void *dst, int c, size_t n)
{
    unsigned char *d = dst;
    while (n--)
        *d++ = (unsigned char)c;
    return dst;
}

void *memcpy(void *dst, const void *src, size_t n)
{
    unsigned char *d = dst;
    const unsigned char *s = src;
    while (n--)
        *d++ = *s++;
    return dst;
}
