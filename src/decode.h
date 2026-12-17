/* Instruction decoder and disassembler.
 *
 * Decoding is separate from execution so that new extensions (M, C, Zicsr)
 * only add opcodes here and cases in cpu.c. */
#ifndef RVEMU_DECODE_H
#define RVEMU_DECODE_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
    RV_OP_ILLEGAL = 0,
    /* U/J-type and jumps */
    RV_OP_LUI, RV_OP_AUIPC, RV_OP_JAL, RV_OP_JALR,
    /* branches */
    RV_OP_BEQ, RV_OP_BNE, RV_OP_BLT, RV_OP_BGE, RV_OP_BLTU, RV_OP_BGEU,
    /* loads */
    RV_OP_LB, RV_OP_LH, RV_OP_LW, RV_OP_LBU, RV_OP_LHU,
    /* stores */
    RV_OP_SB, RV_OP_SH, RV_OP_SW,
    /* register-immediate */
    RV_OP_ADDI, RV_OP_SLTI, RV_OP_SLTIU, RV_OP_XORI, RV_OP_ORI, RV_OP_ANDI,
    RV_OP_SLLI, RV_OP_SRLI, RV_OP_SRAI,
    /* register-register */
    RV_OP_ADD, RV_OP_SUB, RV_OP_SLL, RV_OP_SLT, RV_OP_SLTU, RV_OP_XOR,
    RV_OP_SRL, RV_OP_SRA, RV_OP_OR, RV_OP_AND,
    /* misc / system */
    RV_OP_FENCE, RV_OP_ECALL, RV_OP_EBREAK,
    RV_OP_COUNT
} rv_op;

typedef struct {
    rv_op op;
    uint32_t raw;
    uint32_t imm;  /* sign-extended immediate; shift amount for shifts */
    uint8_t rd, rs1, rs2;
    uint8_t len;   /* instruction length in bytes (4; 2 once C is added) */
} rv_insn;

void rv_decode(uint32_t raw, rv_insn *insn);

const char *rv_op_name(rv_op op);
const char *rv_reg_name(unsigned reg); /* ABI name, e.g. "a0" */

/* Formats the instruction, e.g. "addi a0, zero, 10". pc is used to print
 * absolute jump and branch targets. Returns snprintf's result. */
int rv_disasm(const rv_insn *insn, uint32_t pc, char *buf, size_t len);

/* Sign-extends the low `bits` bits of v (1..32). */
uint32_t rv_sext(uint32_t v, unsigned bits);
/* Portable two's-complement reinterpretation. */
int32_t rv_as_signed(uint32_t v);

#endif
