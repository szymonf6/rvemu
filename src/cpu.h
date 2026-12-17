/* RV32I hart: register file, fetch/decode/execute loop.
 *
 * Exceptions use the standard RISC-V cause numbers so that a later
 * Zicsr/trap implementation can deliver them via mtvec instead of
 * stopping the simulation. */
#ifndef RVEMU_CPU_H
#define RVEMU_CPU_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "decode.h"
#include "memory.h"

typedef enum {
    RV_EXC_NONE = -1,
    RV_EXC_INSN_MISALIGNED = 0,
    RV_EXC_INSN_ACCESS = 1,
    RV_EXC_ILLEGAL_INSN = 2,
    RV_EXC_BREAKPOINT = 3,
    RV_EXC_LOAD_MISALIGNED = 4,
    RV_EXC_LOAD_ACCESS = 5,
    RV_EXC_STORE_MISALIGNED = 6,
    RV_EXC_STORE_ACCESS = 7,
    RV_EXC_ECALL_M = 11
} rv_exception;

typedef enum {
    CPU_RUNNING,
    CPU_HALTED, /* stopped by ecall/ebreak; exit_code holds a0 */
    CPU_FAULT   /* stopped by an unhandled exception */
} cpu_state;

typedef struct {
    uint32_t x[32]; /* x[0] is never written and stays 0 */
    uint32_t pc;
    bus_t *bus;

    cpu_state state;
    uint32_t exit_code;
    uint64_t instret;

    /* Last exception: cause, pc of the faulting instruction, trap value
     * (faulting address or instruction bits), and the decoded instruction. */
    rv_exception exc;
    uint32_t exc_pc;
    uint32_t exc_tval;
    rv_insn exc_insn;

    /* When non-NULL, every executed instruction is logged here. */
    FILE *trace;
} cpu_t;

void cpu_init(cpu_t *cpu, bus_t *bus, uint32_t pc);

/* Executes one already-decoded instruction at cpu->pc. On success the
 * result is committed (rd, pc) and RV_EXC_NONE is returned; on an
 * exception nothing is committed and exc_tval is set. */
rv_exception cpu_execute(cpu_t *cpu, const rv_insn *insn);

/* Fetches, decodes and executes one instruction. */
cpu_state cpu_step(cpu_t *cpu);

/* Runs until the hart halts or faults, or max_steps instructions have
 * been executed (0 = no limit). */
cpu_state cpu_run(cpu_t *cpu, uint64_t max_steps);

const char *rv_exception_name(rv_exception exc);

/* Writes a readable description of the last fault into buf. */
void cpu_describe_fault(const cpu_t *cpu, char *buf, size_t len);

#endif
