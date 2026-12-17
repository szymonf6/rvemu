/* Tiny self-contained test framework plus instruction encoders. */
#ifndef RVEMU_TEST_H
#define RVEMU_TEST_H

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu.h"
#include "decode.h"
#include "elf.h"
#include "memory.h"
#include "uart.h"

extern int g_checks;
extern int g_failures;
extern const char *g_test;

#define CHECK(cond)                                                              \
    do {                                                                         \
        g_checks++;                                                              \
        if (!(cond)) {                                                           \
            g_failures++;                                                        \
            fprintf(stderr, "%s:%d: [%s] check failed: %s\n", __FILE__, __LINE__, \
                    g_test, #cond);                                              \
        }                                                                        \
    } while (0)

#define CHECK_U32(actual, expected)                                                    \
    do {                                                                               \
        uint32_t a_ = (uint32_t)(actual), e_ = (uint32_t)(expected);                   \
        g_checks++;                                                                    \
        if (a_ != e_) {                                                                \
            g_failures++;                                                              \
            fprintf(stderr,                                                            \
                    "%s:%d: [%s] %s: expected 0x%08" PRIx32 ", got 0x%08" PRIx32 "\n", \
                    __FILE__, __LINE__, g_test, #actual, e_, a_);                      \
        }                                                                              \
    } while (0)

#define CHECK_STR(actual, expected)                                                    \
    do {                                                                               \
        const char *a_ = (actual), *e_ = (expected);                                   \
        g_checks++;                                                                    \
        if (strcmp(a_, e_) != 0) {                                                     \
            g_failures++;                                                              \
            fprintf(stderr, "%s:%d: [%s] %s: expected \"%s\", got \"%s\"\n", __FILE__, \
                    __LINE__, g_test, #actual, e_, a_);                                \
        }                                                                              \
    } while (0)

#define RUN_TEST(fn)  \
    do {              \
        g_test = #fn; \
        fn();         \
    } while (0)

/* ---- emulator fixture ------------------------------------------------- */

#define RAM_BASE RVEMU_RAM_BASE
#define RAM_SIZE RVEMU_RAM_SIZE
#define DATA (RAM_BASE + 0x1000u) /* scratch data area used by tests */

typedef struct {
    bus_t bus;
    uart_t uart;
    cpu_t cpu;
    char out[256]; /* captured UART output */
    size_t out_len;
} fixture;

void fx_init(fixture *fx);
void fx_free(fixture *fx);
/* Writes raw at addr, points pc there and executes one step. */
cpu_state fx_exec_at(fixture *fx, uint32_t addr, uint32_t raw);
/* Same, at RAM_BASE. */
cpu_state fx_exec(fixture *fx, uint32_t raw);

/* ---- encoders ---------------------------------------------------------- */

enum {
    OP_LOAD = 0x03, OP_MISC_MEM = 0x0f, OP_IMM = 0x13, OP_AUIPC = 0x17,
    OP_STORE = 0x23, OP_REG = 0x33, OP_LUI = 0x37, OP_BRANCH = 0x63,
    OP_JALR = 0x67, OP_JAL = 0x6f, OP_SYSTEM = 0x73
};

static inline uint32_t enc_r(uint32_t f7, uint32_t rs2, uint32_t rs1, uint32_t f3,
                             uint32_t rd, uint32_t op)
{
    return (f7 << 25) | (rs2 << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | op;
}

static inline uint32_t enc_i(uint32_t imm, uint32_t rs1, uint32_t f3, uint32_t rd, uint32_t op)
{
    return ((imm & 0xfffu) << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | op;
}

static inline uint32_t enc_s(uint32_t imm, uint32_t rs2, uint32_t rs1, uint32_t f3, uint32_t op)
{
    return (((imm >> 5) & 0x7fu) << 25) | (rs2 << 20) | (rs1 << 15) | (f3 << 12) |
           ((imm & 0x1fu) << 7) | op;
}

static inline uint32_t enc_b(uint32_t imm, uint32_t rs2, uint32_t rs1, uint32_t f3, uint32_t op)
{
    return (((imm >> 12) & 1u) << 31) | (((imm >> 5) & 0x3fu) << 25) | (rs2 << 20) |
           (rs1 << 15) | (f3 << 12) | (((imm >> 1) & 0xfu) << 8) | (((imm >> 11) & 1u) << 7) |
           op;
}

static inline uint32_t enc_u(uint32_t imm, uint32_t rd, uint32_t op)
{
    return (imm & 0xfffff000u) | (rd << 7) | op;
}

static inline uint32_t enc_j(uint32_t imm, uint32_t rd, uint32_t op)
{
    return (((imm >> 20) & 1u) << 31) | (((imm >> 1) & 0x3ffu) << 21) |
           (((imm >> 11) & 1u) << 20) | (((imm >> 12) & 0xffu) << 12) | (rd << 7) | op;
}

#define INSN_ECALL 0x00000073u
#define INSN_EBREAK 0x00100073u

void run_isa_tests(void);
void run_system_tests(void);

#endif
