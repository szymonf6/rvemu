/* Start-up code: set up gp and sp, clear .bss, call main, then ecall with
 * main's return value in a0 (rvemu uses it as the exit code). */
    .section .text.init, "ax"
    .globl _start
_start:
    .option push
    .option norelax
    la      gp, __global_pointer$
    .option pop
    la      sp, _stack_top

    la      t0, __bss_start
    la      t1, __bss_end
1:  bgeu    t0, t1, 2f
    sw      zero, 0(t0)
    addi    t0, t0, 4
    j       1b
2:
    call    main
    ecall
3:  j       3b
