/* Insertion sort of a small array of signed integers.
 * Exit code: 0 if the result is sorted, 1 otherwise. */
#include "runtime.h"

static int data[] = {42, -7, 19, 3, 88, 0, -15, 61, 27, 5, 99, -34, 11, 73, 50, 2};

#define N (sizeof data / sizeof data[0])

static void print_array(const char *label)
{
    size_t i;
    uart_puts(label);
    for (i = 0; i < N; i++) {
        uart_putc(' ');
        print_int(data[i]);
    }
    uart_putc('\n');
}

static void insertion_sort(int *a, size_t n)
{
    size_t i, j;
    for (i = 1; i < n; i++) {
        int key = a[i];
        for (j = i; j > 0 && a[j - 1] > key; j--)
            a[j] = a[j - 1];
        a[j] = key;
    }
}

int main(void)
{
    size_t i;

    print_array("before:");
    insertion_sort(data, N);
    print_array("after:");

    for (i = 1; i < N; i++) {
        if (data[i - 1] > data[i]) {
            uart_puts("not sorted!\n");
            return 1;
        }
    }
    uart_puts("sorted\n");
    return 0;
}
