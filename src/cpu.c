#include "cpu.h"

#include <inttypes.h>
#include <string.h>

/* Jump/branch targets must be 4-byte aligned without the C extension
 * (with C this becomes 1u). */
#define RV_IALIGN_MASK 3u

void cpu_init(cpu_t *cpu, bus_t *bus, uint32_t pc)
{
    memset(cpu, 0, sizeof *cpu);
    cpu->bus = bus;
    cpu->pc = pc;
    cpu->state = CPU_RUNNING;
    cpu->exc = RV_EXC_NONE;
}

/* Arithmetic right shift without relying on implementation-defined
 * behaviour of >> on negative signed values. */
static uint32_t sra32(uint32_t v, unsigned shamt)
{
    uint32_t r;
    shamt &= 31u;
    if (shamt == 0)
        return v;
    r = v >> shamt;
    if (v & 0x80000000u)
        r |= ~(UINT32_C(0xffffffff) >> shamt);
    return r;
}

/* Signed comparison done on unsigned values by flipping the sign bit. */
static bool lt_signed(uint32_t a, uint32_t b)
{
    return (a ^ 0x80000000u) < (b ^ 0x80000000u);
}

static bool branch_taken(rv_op op, uint32_t a, uint32_t b)
{
    switch (op) {
    case RV_OP_BEQ:  return a == b;
    case RV_OP_BNE:  return a != b;
    case RV_OP_BLT:  return lt_signed(a, b);
    case RV_OP_BGE:  return !lt_signed(a, b);
    case RV_OP_BLTU: return a < b;
    case RV_OP_BGEU: return a >= b;
    default:         return false;
    }
}

static rv_exception raise_exc(cpu_t *cpu, rv_exception exc, uint32_t tval)
{
    cpu->exc_tval = tval;
    return exc;
}

rv_exception cpu_execute(cpu_t *cpu, const rv_insn *in)
{
    const uint32_t pc = cpu->pc;
    const uint32_t a = cpu->x[in->rs1];
    const uint32_t b = cpu->x[in->rs2];
    const uint32_t imm = in->imm;
    uint32_t next = pc + in->len;
    uint32_t val = 0;
    uint32_t addr = 0, tmp = 0;
    bool write_rd = true;

    switch (in->op) {
    case RV_OP_LUI:
        val = imm;
        break;
    case RV_OP_AUIPC:
        val = pc + imm;
        break;
    case RV_OP_JAL:
        tmp = pc + imm;
        if (tmp & RV_IALIGN_MASK)
            return raise_exc(cpu, RV_EXC_INSN_MISALIGNED, tmp);
        val = next;
        next = tmp;
        break;
    case RV_OP_JALR:
        tmp = (a + imm) & ~UINT32_C(1);
        if (tmp & RV_IALIGN_MASK)
            return raise_exc(cpu, RV_EXC_INSN_MISALIGNED, tmp);
        val = next;
        next = tmp;
        break;

    case RV_OP_BEQ: case RV_OP_BNE: case RV_OP_BLT:
    case RV_OP_BGE: case RV_OP_BLTU: case RV_OP_BGEU:
        write_rd = false;
        if (branch_taken(in->op, a, b)) {
            tmp = pc + imm;
            if (tmp & RV_IALIGN_MASK)
                return raise_exc(cpu, RV_EXC_INSN_MISALIGNED, tmp);
            next = tmp;
        }
        break;

    case RV_OP_LB: case RV_OP_LH: case RV_OP_LW: case RV_OP_LBU: case RV_OP_LHU: {
        unsigned size = (in->op == RV_OP_LB || in->op == RV_OP_LBU) ? 1u
                      : (in->op == RV_OP_LH || in->op == RV_OP_LHU) ? 2u : 4u;
        addr = a + imm;
        if (!bus_read(cpu->bus, addr, size, &tmp))
            return raise_exc(cpu, RV_EXC_LOAD_ACCESS, addr);
        if (in->op == RV_OP_LB)
            tmp = rv_sext(tmp, 8);
        else if (in->op == RV_OP_LH)
            tmp = rv_sext(tmp, 16);
        val = tmp;
        break;
    }

    case RV_OP_SB: case RV_OP_SH: case RV_OP_SW: {
        unsigned size = in->op == RV_OP_SB ? 1u : in->op == RV_OP_SH ? 2u : 4u;
        write_rd = false;
        addr = a + imm;
        if (!bus_write(cpu->bus, addr, size, b))
            return raise_exc(cpu, RV_EXC_STORE_ACCESS, addr);
        break;
    }

    case RV_OP_ADDI:  val = a + imm; break;
    case RV_OP_SLTI:  val = lt_signed(a, imm) ? 1u : 0u; break;
    case RV_OP_SLTIU: val = a < imm ? 1u : 0u; break;
    case RV_OP_XORI:  val = a ^ imm; break;
    case RV_OP_ORI:   val = a | imm; break;
    case RV_OP_ANDI:  val = a & imm; break;
    case RV_OP_SLLI:  val = a << (imm & 31u); break;
    case RV_OP_SRLI:  val = a >> (imm & 31u); break;
    case RV_OP_SRAI:  val = sra32(a, imm); break;

    case RV_OP_ADD:  val = a + b; break;
    case RV_OP_SUB:  val = a - b; break;
    case RV_OP_SLL:  val = a << (b & 31u); break;
    case RV_OP_SLT:  val = lt_signed(a, b) ? 1u : 0u; break;
    case RV_OP_SLTU: val = a < b ? 1u : 0u; break;
    case RV_OP_XOR:  val = a ^ b; break;
    case RV_OP_SRL:  val = a >> (b & 31u); break;
    case RV_OP_SRA:  val = sra32(a, b); break;
    case RV_OP_OR:   val = a | b; break;
    case RV_OP_AND:  val = a & b; break;

    case RV_OP_FENCE:
        /* Single hart, no caches: nothing to order. */
        write_rd = false;
        break;
    case RV_OP_ECALL:
        return raise_exc(cpu, RV_EXC_ECALL_M, 0);
    case RV_OP_EBREAK:
        return raise_exc(cpu, RV_EXC_BREAKPOINT, pc);

    case RV_OP_ILLEGAL:
    case RV_OP_COUNT:
    default:
        return raise_exc(cpu, RV_EXC_ILLEGAL_INSN, in->raw);
    }

    if (write_rd && in->rd != 0)
        cpu->x[in->rd] = val;
    cpu->pc = next;
    cpu->instret++;
    return RV_EXC_NONE;
}

static void trace_insn(cpu_t *cpu, uint32_t pc, const rv_insn *in, const uint32_t *before)
{
    char dis[64];
    unsigned r;
    rv_disasm(in, pc, dis, sizeof dis);
    fprintf(cpu->trace, "%08" PRIx32 ":  %08" PRIx32 "  %-28s", pc, in->raw, dis);
    for (r = 1; r < 32; r++) {
        if (before[r] != cpu->x[r])
            fprintf(cpu->trace, " %s=0x%08" PRIx32, rv_reg_name(r), cpu->x[r]);
    }
    fputc('\n', cpu->trace);
}

static cpu_state stop(cpu_t *cpu, rv_exception exc, uint32_t pc, const rv_insn *in)
{
    cpu->exc = exc;
    cpu->exc_pc = pc;
    cpu->exc_insn = *in;
    /* There are no CSRs/trap vectors yet, so ecall and ebreak end the
     * simulation and every other exception is fatal. */
    if (exc == RV_EXC_ECALL_M || exc == RV_EXC_BREAKPOINT) {
        cpu->state = CPU_HALTED;
        cpu->exit_code = cpu->x[10]; /* a0 */
    } else {
        cpu->state = CPU_FAULT;
    }
    return cpu->state;
}

cpu_state cpu_step(cpu_t *cpu)
{
    const uint32_t pc = cpu->pc;
    uint32_t raw;
    uint32_t before[32];
    rv_insn in;
    rv_exception exc;

    if (cpu->state != CPU_RUNNING)
        return cpu->state;

    if (pc & RV_IALIGN_MASK) {
        rv_decode(0, &in);
        cpu->exc_tval = pc;
        return stop(cpu, RV_EXC_INSN_MISALIGNED, pc, &in);
    }
    if (!bus_read(cpu->bus, pc, 4, &raw)) {
        rv_decode(0, &in);
        cpu->exc_tval = pc;
        return stop(cpu, RV_EXC_INSN_ACCESS, pc, &in);
    }

    rv_decode(raw, &in);
    if (cpu->trace)
        memcpy(before, cpu->x, sizeof before);
    exc = cpu_execute(cpu, &in);
    if (cpu->trace)
        trace_insn(cpu, pc, &in, before);

    if (exc == RV_EXC_NONE)
        return CPU_RUNNING;
    return stop(cpu, exc, pc, &in);
}

cpu_state cpu_run(cpu_t *cpu, uint64_t max_steps)
{
    uint64_t n = 0;
    while (cpu->state == CPU_RUNNING && (max_steps == 0 || n < max_steps)) {
        cpu_step(cpu);
        n++;
    }
    return cpu->state;
}

const char *rv_exception_name(rv_exception exc)
{
    switch (exc) {
    case RV_EXC_NONE:             return "none";
    case RV_EXC_INSN_MISALIGNED:  return "instruction address misaligned";
    case RV_EXC_INSN_ACCESS:      return "instruction access fault";
    case RV_EXC_ILLEGAL_INSN:     return "illegal instruction";
    case RV_EXC_BREAKPOINT:       return "breakpoint";
    case RV_EXC_LOAD_MISALIGNED:  return "load address misaligned";
    case RV_EXC_LOAD_ACCESS:      return "load access fault";
    case RV_EXC_STORE_MISALIGNED: return "store address misaligned";
    case RV_EXC_STORE_ACCESS:     return "store access fault";
    case RV_EXC_ECALL_M:          return "environment call";
    default:                      return "unknown exception";
    }
}

void cpu_describe_fault(const cpu_t *cpu, char *buf, size_t len)
{
    char dis[64];
    char map[160];
    const char *name = rv_exception_name(cpu->exc);

    rv_disasm(&cpu->exc_insn, cpu->exc_pc, dis, sizeof dis);
    bus_format_map(cpu->bus, map, sizeof map);

    switch (cpu->exc) {
    case RV_EXC_INSN_ACCESS:
        snprintf(buf, len,
                 "%s: cannot fetch instruction from unmapped address 0x%08" PRIx32
                 " (memory map: %s)",
                 name, cpu->exc_tval, map);
        break;
    case RV_EXC_INSN_MISALIGNED:
        snprintf(buf, len,
                 "%s: target 0x%08" PRIx32 " is not 4-byte aligned (pc=0x%08" PRIx32 ": %s)",
                 name, cpu->exc_tval, cpu->exc_pc, dis);
        break;
    case RV_EXC_ILLEGAL_INSN:
        snprintf(buf, len, "%s 0x%08" PRIx32 " at pc=0x%08" PRIx32, name,
                 cpu->exc_tval, cpu->exc_pc);
        break;
    case RV_EXC_LOAD_ACCESS:
    case RV_EXC_STORE_ACCESS:
        snprintf(buf, len,
                 "%s: address 0x%08" PRIx32 " is not mapped (pc=0x%08" PRIx32
                 ": %s; memory map: %s)",
                 name, cpu->exc_tval, cpu->exc_pc, dis, map);
        break;
    default:
        snprintf(buf, len, "%s at pc=0x%08" PRIx32 " (tval=0x%08" PRIx32 ")", name,
                 cpu->exc_pc, cpu->exc_tval);
        break;
    }
}
