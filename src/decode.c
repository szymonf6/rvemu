#include "decode.h"

#include <inttypes.h>
#include <stdio.h>

enum {
    OPC_LOAD = 0x03,
    OPC_MISC_MEM = 0x0f,
    OPC_OP_IMM = 0x13,
    OPC_AUIPC = 0x17,
    OPC_STORE = 0x23,
    OPC_OP = 0x33,
    OPC_LUI = 0x37,
    OPC_BRANCH = 0x63,
    OPC_JALR = 0x67,
    OPC_JAL = 0x6f,
    OPC_SYSTEM = 0x73
};

uint32_t rv_sext(uint32_t v, unsigned bits)
{
    uint32_t sign, mask;
    if (bits == 0 || bits >= 32)
        return v;
    mask = (UINT32_C(1) << bits) - 1u;
    sign = UINT32_C(1) << (bits - 1);
    v &= mask;
    return (v ^ sign) - sign;
}

int32_t rv_as_signed(uint32_t v)
{
    if (v & 0x80000000u)
        return -(int32_t)(~v) - 1;
    return (int32_t)v;
}

static uint32_t imm_i(uint32_t r) { return rv_sext(r >> 20, 12); }

static uint32_t imm_s(uint32_t r)
{
    return rv_sext(((r >> 25) << 5) | ((r >> 7) & 0x1fu), 12);
}

static uint32_t imm_b(uint32_t r)
{
    return rv_sext((((r >> 31) & 1u) << 12) | (((r >> 7) & 1u) << 11) |
                   (((r >> 25) & 0x3fu) << 5) | (((r >> 8) & 0xfu) << 1), 13);
}

static uint32_t imm_u(uint32_t r) { return r & 0xfffff000u; }

static uint32_t imm_j(uint32_t r)
{
    return rv_sext((((r >> 31) & 1u) << 20) | (((r >> 12) & 0xffu) << 12) |
                   (((r >> 20) & 1u) << 11) | (((r >> 21) & 0x3ffu) << 1), 21);
}

void rv_decode(uint32_t raw, rv_insn *in)
{
    static const rv_op branch_ops[8] = {
        RV_OP_BEQ, RV_OP_BNE, RV_OP_ILLEGAL, RV_OP_ILLEGAL,
        RV_OP_BLT, RV_OP_BGE, RV_OP_BLTU, RV_OP_BGEU};
    static const rv_op load_ops[8] = {
        RV_OP_LB, RV_OP_LH, RV_OP_LW, RV_OP_ILLEGAL,
        RV_OP_LBU, RV_OP_LHU, RV_OP_ILLEGAL, RV_OP_ILLEGAL};
    static const rv_op store_ops[8] = {
        RV_OP_SB, RV_OP_SH, RV_OP_SW, RV_OP_ILLEGAL,
        RV_OP_ILLEGAL, RV_OP_ILLEGAL, RV_OP_ILLEGAL, RV_OP_ILLEGAL};
    static const rv_op imm_ops[8] = {
        RV_OP_ADDI, RV_OP_ILLEGAL, RV_OP_SLTI, RV_OP_SLTIU,
        RV_OP_XORI, RV_OP_ILLEGAL, RV_OP_ORI, RV_OP_ANDI};
    static const rv_op reg_ops[8] = {
        RV_OP_ADD, RV_OP_SLL, RV_OP_SLT, RV_OP_SLTU,
        RV_OP_XOR, RV_OP_SRL, RV_OP_OR, RV_OP_AND};

    const uint32_t opcode = raw & 0x7fu;
    const uint32_t funct3 = (raw >> 12) & 7u;
    const uint32_t funct7 = raw >> 25;

    in->op = RV_OP_ILLEGAL;
    in->raw = raw;
    in->imm = 0;
    in->rd = (uint8_t)((raw >> 7) & 0x1fu);
    in->rs1 = (uint8_t)((raw >> 15) & 0x1fu);
    in->rs2 = (uint8_t)((raw >> 20) & 0x1fu);
    in->len = 4;

    /* Low bits != 11 mark a 16-bit compressed instruction: the C extension
     * would be decoded here. Without it, such encodings are illegal. */
    if ((raw & 3u) != 3u)
        return;

    switch (opcode) {
    case OPC_LUI:
        in->op = RV_OP_LUI;
        in->imm = imm_u(raw);
        break;
    case OPC_AUIPC:
        in->op = RV_OP_AUIPC;
        in->imm = imm_u(raw);
        break;
    case OPC_JAL:
        in->op = RV_OP_JAL;
        in->imm = imm_j(raw);
        break;
    case OPC_JALR:
        if (funct3 == 0) {
            in->op = RV_OP_JALR;
            in->imm = imm_i(raw);
        }
        break;
    case OPC_BRANCH:
        in->op = branch_ops[funct3];
        in->imm = imm_b(raw);
        break;
    case OPC_LOAD:
        in->op = load_ops[funct3];
        in->imm = imm_i(raw);
        break;
    case OPC_STORE:
        in->op = store_ops[funct3];
        in->imm = imm_s(raw);
        break;
    case OPC_OP_IMM:
        if (funct3 == 1) {
            if (funct7 == 0x00)
                in->op = RV_OP_SLLI;
            in->imm = in->rs2; /* shamt */
        } else if (funct3 == 5) {
            if (funct7 == 0x00)
                in->op = RV_OP_SRLI;
            else if (funct7 == 0x20)
                in->op = RV_OP_SRAI;
            in->imm = in->rs2;
        } else {
            in->op = imm_ops[funct3];
            in->imm = imm_i(raw);
        }
        break;
    case OPC_OP:
        if (funct7 == 0x00)
            in->op = reg_ops[funct3];
        else if (funct7 == 0x20 && funct3 == 0)
            in->op = RV_OP_SUB;
        else if (funct7 == 0x20 && funct3 == 5)
            in->op = RV_OP_SRA;
        /* funct7 == 0x01 is the M extension. */
        break;
    case OPC_MISC_MEM:
        if (funct3 == 0) {
            in->op = RV_OP_FENCE;
            in->imm = imm_i(raw); /* fm/pred/succ, informational only */
        }
        break;
    case OPC_SYSTEM:
        if (raw == 0x00000073u)
            in->op = RV_OP_ECALL;
        else if (raw == 0x00100073u)
            in->op = RV_OP_EBREAK;
        /* funct3 != 0 is Zicsr (CSR instructions). */
        break;
    default:
        break;
    }
}

static const char *const op_names[RV_OP_COUNT] = {
    "illegal",
    "lui", "auipc", "jal", "jalr",
    "beq", "bne", "blt", "bge", "bltu", "bgeu",
    "lb", "lh", "lw", "lbu", "lhu",
    "sb", "sh", "sw",
    "addi", "slti", "sltiu", "xori", "ori", "andi",
    "slli", "srli", "srai",
    "add", "sub", "sll", "slt", "sltu", "xor", "srl", "sra", "or", "and",
    "fence", "ecall", "ebreak"};

static const char *const reg_names[32] = {
    "zero", "ra", "sp", "gp", "tp", "t0", "t1", "t2",
    "s0", "s1", "a0", "a1", "a2", "a3", "a4", "a5",
    "a6", "a7", "s2", "s3", "s4", "s5", "s6", "s7",
    "s8", "s9", "s10", "s11", "t3", "t4", "t5", "t6"};

const char *rv_op_name(rv_op op)
{
    if ((unsigned)op >= RV_OP_COUNT)
        return "?";
    return op_names[op];
}

const char *rv_reg_name(unsigned reg)
{
    return reg < 32 ? reg_names[reg] : "?";
}

int rv_disasm(const rv_insn *in, uint32_t pc, char *buf, size_t len)
{
    const char *m = rv_op_name(in->op);
    const char *rd = reg_names[in->rd & 31];
    const char *rs1 = reg_names[in->rs1 & 31];
    const char *rs2 = reg_names[in->rs2 & 31];
    const int32_t simm = rv_as_signed(in->imm);

    switch (in->op) {
    case RV_OP_LUI:
    case RV_OP_AUIPC:
        return snprintf(buf, len, "%s %s, 0x%" PRIx32, m, rd, in->imm >> 12);
    case RV_OP_JAL:
        return snprintf(buf, len, "%s %s, 0x%08" PRIx32, m, rd, pc + in->imm);
    case RV_OP_JALR:
    case RV_OP_LB: case RV_OP_LH: case RV_OP_LW: case RV_OP_LBU: case RV_OP_LHU:
        return snprintf(buf, len, "%s %s, %" PRId32 "(%s)", m, rd, simm, rs1);
    case RV_OP_BEQ: case RV_OP_BNE: case RV_OP_BLT:
    case RV_OP_BGE: case RV_OP_BLTU: case RV_OP_BGEU:
        return snprintf(buf, len, "%s %s, %s, 0x%08" PRIx32, m, rs1, rs2, pc + in->imm);
    case RV_OP_SB: case RV_OP_SH: case RV_OP_SW:
        return snprintf(buf, len, "%s %s, %" PRId32 "(%s)", m, rs2, simm, rs1);
    case RV_OP_ADDI: case RV_OP_SLTI: case RV_OP_SLTIU:
    case RV_OP_XORI: case RV_OP_ORI: case RV_OP_ANDI:
        return snprintf(buf, len, "%s %s, %s, %" PRId32, m, rd, rs1, simm);
    case RV_OP_SLLI: case RV_OP_SRLI: case RV_OP_SRAI:
        return snprintf(buf, len, "%s %s, %s, %" PRIu32, m, rd, rs1, in->imm);
    case RV_OP_ADD: case RV_OP_SUB: case RV_OP_SLL: case RV_OP_SLT: case RV_OP_SLTU:
    case RV_OP_XOR: case RV_OP_SRL: case RV_OP_SRA: case RV_OP_OR: case RV_OP_AND:
        return snprintf(buf, len, "%s %s, %s, %s", m, rd, rs1, rs2);
    case RV_OP_FENCE:
    case RV_OP_ECALL:
    case RV_OP_EBREAK:
        return snprintf(buf, len, "%s", m);
    case RV_OP_ILLEGAL:
    case RV_OP_COUNT:
    default:
        return snprintf(buf, len, ".word 0x%08" PRIx32, in->raw);
    }
}
