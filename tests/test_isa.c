/* One test per RV32I instruction. Convention: rs1 = x5, rs2 = x6, rd = x7. */
#include "test.h"

/* ---- helpers ----------------------------------------------------------- */

/* Executes an OP-IMM instruction (funct3 f3, 12-bit imm field) on a. */
static uint32_t alu_imm(uint32_t f3, uint32_t imm, uint32_t a)
{
    fixture fx;
    uint32_t r;
    fx_init(&fx);
    fx.cpu.x[5] = a;
    fx.cpu.x[7] = 0xdeadbeefu;
    CHECK_U32(fx_exec(&fx, enc_i(imm, 5, f3, 7, OP_IMM)), CPU_RUNNING);
    CHECK_U32(fx.cpu.pc, RAM_BASE + 4);
    r = fx.cpu.x[7];
    fx_free(&fx);
    return r;
}

/* Executes an OP instruction on a and b. */
static uint32_t alu_reg(uint32_t f7, uint32_t f3, uint32_t a, uint32_t b)
{
    fixture fx;
    uint32_t r;
    fx_init(&fx);
    fx.cpu.x[5] = a;
    fx.cpu.x[6] = b;
    fx.cpu.x[7] = 0xdeadbeefu;
    CHECK_U32(fx_exec(&fx, enc_r(f7, 6, 5, f3, 7, OP_REG)), CPU_RUNNING);
    CHECK_U32(fx.cpu.pc, RAM_BASE + 4);
    r = fx.cpu.x[7];
    fx_free(&fx);
    return r;
}

/* Runs a branch with offset +16 and checks whether it was taken. */
static void check_branch(uint32_t f3, uint32_t a, uint32_t b, int taken)
{
    fixture fx;
    fx_init(&fx);
    fx.cpu.x[5] = a;
    fx.cpu.x[6] = b;
    CHECK_U32(fx_exec(&fx, enc_b(16, 6, 5, f3, OP_BRANCH)), CPU_RUNNING);
    CHECK_U32(fx.cpu.pc, RAM_BASE + (taken ? 16u : 4u));
    fx_free(&fx);
}

/* Loads from DATA, which holds the bytes 81 80 ff 7f, using base + off. */
static uint32_t do_load(uint32_t f3, uint32_t base, uint32_t off)
{
    fixture fx;
    uint32_t r;
    fx_init(&fx);
    CHECK(bus_write(&fx.bus, DATA, 4, 0x7fff8081u));
    fx.cpu.x[5] = base;
    fx.cpu.x[7] = 0xdeadbeefu;
    CHECK_U32(fx_exec(&fx, enc_i(off, 5, f3, 7, OP_LOAD)), CPU_RUNNING);
    CHECK_U32(fx.cpu.pc, RAM_BASE + 4);
    r = fx.cpu.x[7];
    fx_free(&fx);
    return r;
}

/* Stores value to base + off over a word at DATA prefilled with
 * 0x11223344; returns the resulting word at DATA. */
static uint32_t do_store(uint32_t f3, uint32_t value, uint32_t base, uint32_t off)
{
    fixture fx;
    uint32_t r = 0;
    fx_init(&fx);
    CHECK(bus_write(&fx.bus, DATA, 4, 0x11223344u));
    fx.cpu.x[5] = base;
    fx.cpu.x[6] = value;
    CHECK_U32(fx_exec(&fx, enc_s(off, 6, 5, f3, OP_STORE)), CPU_RUNNING);
    CHECK_U32(fx.cpu.pc, RAM_BASE + 4);
    CHECK(bus_read(&fx.bus, DATA, 4, &r));
    fx_free(&fx);
    return r;
}

/* ---- U-type ------------------------------------------------------------ */

static void test_lui(void)
{
    fixture fx;
    fx_init(&fx);
    fx_exec(&fx, enc_u(0x12345000u, 7, OP_LUI));
    CHECK_U32(fx.cpu.x[7], 0x12345000u);
    fx_exec(&fx, enc_u(0xfffff000u, 7, OP_LUI));
    CHECK_U32(fx.cpu.x[7], 0xfffff000u);
    CHECK_U32(fx.cpu.pc, RAM_BASE + 4);
    fx_free(&fx);
}

static void test_auipc(void)
{
    fixture fx;
    fx_init(&fx);
    fx_exec(&fx, enc_u(0x00001000u, 7, OP_AUIPC));
    CHECK_U32(fx.cpu.x[7], RAM_BASE + 0x1000u);
    fx_exec(&fx, enc_u(0xfffff000u, 7, OP_AUIPC)); /* -4096 */
    CHECK_U32(fx.cpu.x[7], RAM_BASE - 0x1000u);
    fx_exec_at(&fx, RAM_BASE + 0x40, enc_u(0, 7, OP_AUIPC));
    CHECK_U32(fx.cpu.x[7], RAM_BASE + 0x40);
    fx_free(&fx);
}

/* ---- jumps ------------------------------------------------------------- */

static void test_jal(void)
{
    fixture fx;
    fx_init(&fx);

    CHECK_U32(fx_exec_at(&fx, RAM_BASE + 0x20, enc_j(8, 1, OP_JAL)), CPU_RUNNING);
    CHECK_U32(fx.cpu.pc, RAM_BASE + 0x28);
    CHECK_U32(fx.cpu.x[1], RAM_BASE + 0x24);

    /* backwards */
    fx_exec_at(&fx, RAM_BASE + 0x20, enc_j(-0x20, 1, OP_JAL));
    CHECK_U32(fx.cpu.pc, RAM_BASE);
    CHECK_U32(fx.cpu.x[1], RAM_BASE + 0x24);

    /* jal x0 = plain jump */
    fx_exec(&fx, enc_j(0x100, 0, OP_JAL));
    CHECK_U32(fx.cpu.pc, RAM_BASE + 0x100);
    CHECK_U32(fx.cpu.x[0], 0);

    /* misaligned target: no side effects */
    fx.cpu.x[1] = 0x1234;
    CHECK_U32(fx_exec(&fx, enc_j(6, 1, OP_JAL)), CPU_FAULT);
    CHECK_U32(fx.cpu.exc, RV_EXC_INSN_MISALIGNED);
    CHECK_U32(fx.cpu.exc_tval, RAM_BASE + 6);
    CHECK_U32(fx.cpu.pc, RAM_BASE);
    CHECK_U32(fx.cpu.x[1], 0x1234);
    fx_free(&fx);
}

static void test_jalr(void)
{
    fixture fx;
    fx_init(&fx);

    fx.cpu.x[6] = RAM_BASE + 0x100;
    CHECK_U32(fx_exec(&fx, enc_i(4, 6, 0, 1, OP_JALR)), CPU_RUNNING);
    CHECK_U32(fx.cpu.pc, RAM_BASE + 0x104);
    CHECK_U32(fx.cpu.x[1], RAM_BASE + 4);

    /* negative offset */
    fx.cpu.x[6] = RAM_BASE + 0x100;
    fx_exec(&fx, enc_i(-0x80, 6, 0, 1, OP_JALR));
    CHECK_U32(fx.cpu.pc, RAM_BASE + 0x80);

    /* bit 0 of the target is cleared */
    fx.cpu.x[6] = RAM_BASE + 0x41;
    CHECK_U32(fx_exec(&fx, enc_i(0, 6, 0, 1, OP_JALR)), CPU_RUNNING);
    CHECK_U32(fx.cpu.pc, RAM_BASE + 0x40);

    /* rd == rs1 uses the old value of rs1 */
    fx.cpu.x[6] = RAM_BASE + 0x100;
    fx_exec(&fx, enc_i(0, 6, 0, 6, OP_JALR));
    CHECK_U32(fx.cpu.pc, RAM_BASE + 0x100);
    CHECK_U32(fx.cpu.x[6], RAM_BASE + 4);

    /* misaligned target */
    fx.cpu.x[6] = RAM_BASE + 0x102;
    CHECK_U32(fx_exec(&fx, enc_i(0, 6, 0, 1, OP_JALR)), CPU_FAULT);
    CHECK_U32(fx.cpu.exc, RV_EXC_INSN_MISALIGNED);
    fx_free(&fx);
}

/* ---- branches ---------------------------------------------------------- */

static void test_beq(void)
{
    check_branch(0, 5, 5, 1);
    check_branch(0, 5, 6, 0);
    check_branch(0, 0xffffffffu, 0xffffffffu, 1);
}

static void test_bne(void)
{
    check_branch(1, 5, 6, 1);
    check_branch(1, 5, 5, 0);
}

static void test_blt(void)
{
    check_branch(4, 0xffffffffu, 1, 1);  /* -1 < 1 */
    check_branch(4, 1, 0xffffffffu, 0);  /* 1 < -1 */
    check_branch(4, 3, 3, 0);
    check_branch(4, 0x80000000u, 0x7fffffffu, 1);
}

static void test_bge(void)
{
    check_branch(5, 0xffffffffu, 0xffffffffu, 1);
    check_branch(5, 1, 0xffffffffu, 1);  /* 1 >= -1 */
    check_branch(5, 0xfffffffeu, 1, 0);  /* -2 >= 1 */
}

static void test_bltu(void)
{
    check_branch(6, 1, 0xffffffffu, 1);
    check_branch(6, 0xffffffffu, 1, 0);
    check_branch(6, 7, 7, 0);
}

static void test_bgeu(void)
{
    check_branch(7, 0xffffffffu, 1, 1);
    check_branch(7, 7, 7, 1);
    check_branch(7, 0, 1, 0);
}

static void test_branch_backwards(void)
{
    fixture fx;
    fx_init(&fx);
    CHECK_U32(fx_exec_at(&fx, RAM_BASE + 8, enc_b(-8, 0, 0, 0, OP_BRANCH)), CPU_RUNNING);
    CHECK_U32(fx.cpu.pc, RAM_BASE);
    fx_free(&fx);
}

/* ---- loads ------------------------------------------------------------- */

static void test_lb(void)
{
    CHECK_U32(do_load(0, DATA, 0), 0xffffff81u);
    CHECK_U32(do_load(0, DATA, 2), 0xffffffffu);
    CHECK_U32(do_load(0, DATA, 3), 0x0000007fu);
    CHECK_U32(do_load(0, DATA + 4, -1), 0x0000007fu);
}

static void test_lh(void)
{
    CHECK_U32(do_load(1, DATA, 0), 0xffff8081u);
    CHECK_U32(do_load(1, DATA, 2), 0x00007fffu);
    CHECK_U32(do_load(1, DATA, 1), 0xffffff80u); /* misaligned: bytes 80 ff */
}

static void test_lw(void)
{
    CHECK_U32(do_load(2, DATA, 0), 0x7fff8081u);
    CHECK_U32(do_load(2, DATA + 0x10, -0x10), 0x7fff8081u);
    CHECK_U32(do_load(2, DATA, 1), 0x007fff80u); /* misaligned */
}

static void test_lbu(void)
{
    CHECK_U32(do_load(4, DATA, 0), 0x81u);
    CHECK_U32(do_load(4, DATA, 1), 0x80u);
    CHECK_U32(do_load(4, DATA, 3), 0x7fu);
}

static void test_lhu(void)
{
    CHECK_U32(do_load(5, DATA, 0), 0x8081u);
    CHECK_U32(do_load(5, DATA, 2), 0x7fffu);
}

static void test_load_to_x0(void)
{
    fixture fx;
    fx_init(&fx);
    CHECK(bus_write(&fx.bus, DATA, 4, 0x12345678u));
    fx.cpu.x[5] = DATA;
    CHECK_U32(fx_exec(&fx, enc_i(0, 5, 2, 0, OP_LOAD)), CPU_RUNNING);
    CHECK_U32(fx.cpu.x[0], 0);
    fx_free(&fx);
}

/* ---- stores ------------------------------------------------------------ */

static void test_sb(void)
{
    CHECK_U32(do_store(0, 0xdeadbeefu, DATA, 0), 0x112233efu);
    CHECK_U32(do_store(0, 0xdeadbeefu, DATA, 1), 0x1122ef44u);
    CHECK_U32(do_store(0, 0xdeadbeefu, DATA + 8, -5), 0xef223344u);
}

static void test_sh(void)
{
    CHECK_U32(do_store(1, 0xdeadbeefu, DATA, 0), 0x1122beefu);
    CHECK_U32(do_store(1, 0xdeadbeefu, DATA, 2), 0xbeef3344u);
}

static void test_sw(void)
{
    CHECK_U32(do_store(2, 0xdeadbeefu, DATA, 0), 0xdeadbeefu);
    CHECK_U32(do_store(2, 0xcafef00du, DATA + 0x800, -0x800), 0xcafef00du);
}

/* ---- register-immediate ------------------------------------------------ */

static void test_addi(void)
{
    CHECK_U32(alu_imm(0, 7, 5), 12);
    CHECK_U32(alu_imm(0, -7, 5), 0xfffffffeu);
    CHECK_U32(alu_imm(0, 1, 0x7fffffffu), 0x80000000u);
    CHECK_U32(alu_imm(0, -2048, 0), 0xfffff800u);
    CHECK_U32(alu_imm(0, 2047, 0), 0x7ffu);
}

static void test_slti(void)
{
    CHECK_U32(alu_imm(2, 0, 0xffffffffu), 1);  /* -1 < 0 */
    CHECK_U32(alu_imm(2, -1, 1), 0);           /* 1 < -1 */
    CHECK_U32(alu_imm(2, 5, 5), 0);
}

static void test_sltiu(void)
{
    CHECK_U32(alu_imm(3, -1, 1), 1); /* imm sign-extends to 0xffffffff */
    CHECK_U32(alu_imm(3, 1, 0), 1);  /* seqz */
    CHECK_U32(alu_imm(3, 1, 5), 0);
}

static void test_xori(void)
{
    CHECK_U32(alu_imm(4, -1, 0x12345678u), 0xedcba987u); /* not */
    CHECK_U32(alu_imm(4, 0x0f0, 0xff), 0x0fu);
}

static void test_ori(void)
{
    CHECK_U32(alu_imm(6, 0x0f, 0xf0), 0xffu);
    CHECK_U32(alu_imm(6, -2048, 0), 0xfffff800u);
}

static void test_andi(void)
{
    CHECK_U32(alu_imm(7, 0x7ff, 0xffffffffu), 0x7ffu);
    CHECK_U32(alu_imm(7, -16, 0x12345678u), 0x12345670u);
}

static void test_slli(void)
{
    CHECK_U32(alu_imm(1, 31, 1), 0x80000000u);
    CHECK_U32(alu_imm(1, 4, 0x0f0f0f0fu), 0xf0f0f0f0u);
    CHECK_U32(alu_imm(1, 0, 0x1234u), 0x1234u);
}

static void test_srli(void)
{
    CHECK_U32(alu_imm(5, 31, 0x80000000u), 1);
    CHECK_U32(alu_imm(5, 4, 0xf0000000u), 0x0f000000u);
}

static void test_srai(void)
{
    CHECK_U32(alu_imm(5, 0x400 | 31, 0x80000000u), 0xffffffffu);
    CHECK_U32(alu_imm(5, 0x400 | 4, 0xf0000000u), 0xff000000u);
    CHECK_U32(alu_imm(5, 0x400 | 30, 0x40000000u), 1);
    CHECK_U32(alu_imm(5, 0x400 | 0, 0x80000000u), 0x80000000u);
}

/* ---- register-register ------------------------------------------------- */

static void test_add(void)
{
    CHECK_U32(alu_reg(0, 0, 2, 3), 5);
    CHECK_U32(alu_reg(0, 0, 0xffffffffu, 1), 0);
    CHECK_U32(alu_reg(0, 0, 0x7fffffffu, 1), 0x80000000u);
}

static void test_sub(void)
{
    CHECK_U32(alu_reg(0x20, 0, 5, 3), 2);
    CHECK_U32(alu_reg(0x20, 0, 0, 1), 0xffffffffu);
    CHECK_U32(alu_reg(0x20, 0, 0x80000000u, 1), 0x7fffffffu);
}

static void test_sll(void)
{
    CHECK_U32(alu_reg(0, 1, 1, 31), 0x80000000u);
    CHECK_U32(alu_reg(0, 1, 1, 33), 2); /* only low 5 bits of rs2 */
}

static void test_slt(void)
{
    CHECK_U32(alu_reg(0, 2, 0xffffffffu, 0), 1);
    CHECK_U32(alu_reg(0, 2, 0, 0xffffffffu), 0);
    CHECK_U32(alu_reg(0, 2, 0x80000000u, 0x7fffffffu), 1);
}

static void test_sltu(void)
{
    CHECK_U32(alu_reg(0, 3, 0, 0xffffffffu), 1);
    CHECK_U32(alu_reg(0, 3, 0xffffffffu, 0), 0);
    CHECK_U32(alu_reg(0, 3, 0, 1), 1); /* snez */
}

static void test_xor(void)
{
    CHECK_U32(alu_reg(0, 4, 0xff00ff00u, 0x0ff00ff0u), 0xf0f0f0f0u);
}

static void test_srl(void)
{
    CHECK_U32(alu_reg(0, 5, 0x80000000u, 31), 1);
    CHECK_U32(alu_reg(0, 5, 0x80000000u, 0x24), 0x08000000u); /* shift by 4 */
}

static void test_sra(void)
{
    CHECK_U32(alu_reg(0x20, 5, 0x80000000u, 31), 0xffffffffu);
    CHECK_U32(alu_reg(0x20, 5, 0x80000000u, 0x24), 0xf8000000u);
    CHECK_U32(alu_reg(0x20, 5, 0x70000000u, 4), 0x07000000u);
}

static void test_or(void)
{
    CHECK_U32(alu_reg(0, 6, 0xff00ff00u, 0x0ff00ff0u), 0xfff0fff0u);
}

static void test_and(void)
{
    CHECK_U32(alu_reg(0, 7, 0xff00ff00u, 0x0ff00ff0u), 0x0f000f00u);
}

static void test_rd_aliases_sources(void)
{
    fixture fx;
    fx_init(&fx);
    fx.cpu.x[5] = 21;
    fx_exec(&fx, enc_r(0, 5, 5, 0, 5, OP_REG)); /* add t0, t0, t0 */
    CHECK_U32(fx.cpu.x[5], 42);
    fx_free(&fx);
}

/* ---- x0, misc, system -------------------------------------------------- */

static void test_x0_is_zero(void)
{
    fixture fx;
    fx_init(&fx);
    fx_exec(&fx, enc_i(5, 0, 0, 0, OP_IMM)); /* addi x0, x0, 5 */
    CHECK_U32(fx.cpu.x[0], 0);
    fx_exec(&fx, enc_u(0x12345000u, 0, OP_LUI));
    CHECK_U32(fx.cpu.x[0], 0);
    fx_exec(&fx, enc_i(1, 0, 0, 7, OP_IMM)); /* reads of x0 give 0 */
    CHECK_U32(fx.cpu.x[7], 1);
    fx_free(&fx);
}

static void test_fence(void)
{
    fixture fx;
    uint32_t before[32];
    fx_init(&fx);
    fx.cpu.x[5] = 99;
    memcpy(before, fx.cpu.x, sizeof before);
    CHECK_U32(fx_exec(&fx, enc_i(0x0ff, 0, 0, 0, OP_MISC_MEM)), CPU_RUNNING);
    CHECK_U32(fx.cpu.pc, RAM_BASE + 4);
    CHECK(memcmp(before, fx.cpu.x, sizeof before) == 0);
    fx_free(&fx);
}

static void test_ecall(void)
{
    fixture fx;
    fx_init(&fx);
    fx.cpu.x[10] = 42;
    CHECK_U32(fx_exec(&fx, INSN_ECALL), CPU_HALTED);
    CHECK_U32(fx.cpu.exit_code, 42);
    CHECK_U32(fx.cpu.exc, RV_EXC_ECALL_M);
    CHECK_U32(cpu_step(&fx.cpu), CPU_HALTED); /* stays halted */
    fx_free(&fx);
}

static void test_ebreak(void)
{
    fixture fx;
    fx_init(&fx);
    fx.cpu.x[10] = 7;
    CHECK_U32(fx_exec(&fx, INSN_EBREAK), CPU_HALTED);
    CHECK_U32(fx.cpu.exit_code, 7);
    CHECK_U32(fx.cpu.exc, RV_EXC_BREAKPOINT);
    fx_free(&fx);
}

static void test_illegal(void)
{
    const uint32_t bad[] = {
        0x00000000u,                              /* all zeros */
        0xffffffffu,                              /* all ones */
        0x00000001u,                              /* compressed (no C ext.) */
        enc_i(0x020, 5, 1, 7, OP_IMM),            /* slli with shamt[5] set */
        enc_r(0x01, 6, 5, 0, 7, OP_REG),          /* mul (no M ext.) */
        enc_i(0, 5, 3, 7, OP_LOAD),               /* ld */
        enc_b(8, 6, 5, 2, OP_BRANCH),             /* funct3 = 2 */
        enc_i(0x300, 0, 2, 7, OP_SYSTEM),         /* csrrs (no Zicsr) */
    };
    unsigned i;
    for (i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        fixture fx;
        fx_init(&fx);
        CHECK_U32(fx_exec(&fx, bad[i]), CPU_FAULT);
        CHECK_U32(fx.cpu.exc, RV_EXC_ILLEGAL_INSN);
        CHECK_U32(fx.cpu.exc_tval, bad[i]);
        CHECK_U32(fx.cpu.pc, RAM_BASE);
        fx_free(&fx);
    }
}

void run_isa_tests(void)
{
    RUN_TEST(test_lui);
    RUN_TEST(test_auipc);
    RUN_TEST(test_jal);
    RUN_TEST(test_jalr);
    RUN_TEST(test_beq);
    RUN_TEST(test_bne);
    RUN_TEST(test_blt);
    RUN_TEST(test_bge);
    RUN_TEST(test_bltu);
    RUN_TEST(test_bgeu);
    RUN_TEST(test_branch_backwards);
    RUN_TEST(test_lb);
    RUN_TEST(test_lh);
    RUN_TEST(test_lw);
    RUN_TEST(test_lbu);
    RUN_TEST(test_lhu);
    RUN_TEST(test_load_to_x0);
    RUN_TEST(test_sb);
    RUN_TEST(test_sh);
    RUN_TEST(test_sw);
    RUN_TEST(test_addi);
    RUN_TEST(test_slti);
    RUN_TEST(test_sltiu);
    RUN_TEST(test_xori);
    RUN_TEST(test_ori);
    RUN_TEST(test_andi);
    RUN_TEST(test_slli);
    RUN_TEST(test_srli);
    RUN_TEST(test_srai);
    RUN_TEST(test_add);
    RUN_TEST(test_sub);
    RUN_TEST(test_sll);
    RUN_TEST(test_slt);
    RUN_TEST(test_sltu);
    RUN_TEST(test_xor);
    RUN_TEST(test_srl);
    RUN_TEST(test_sra);
    RUN_TEST(test_or);
    RUN_TEST(test_and);
    RUN_TEST(test_rd_aliases_sources);
    RUN_TEST(test_x0_is_zero);
    RUN_TEST(test_fence);
    RUN_TEST(test_ecall);
    RUN_TEST(test_ebreak);
    RUN_TEST(test_illegal);
}
