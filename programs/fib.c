/* Prints the first 20 Fibonacci numbers. */
#include "runtime.h"

#define COUNT 20

int main(void)
{
    unsigned a = 0, b = 1;
    int i;

    uart_puts("Fibonacci:");
    for (i = 0; i < COUNT; i++) {
        unsigned next = a + b;
        uart_putc(' ');
        print_uint(a);
        a = b;
        b = next;
    }
    uart_putc('\n');
    return 0;
}
