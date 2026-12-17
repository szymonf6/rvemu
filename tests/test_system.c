/* Tests for the decoder/disassembler, memory bus, UART and ELF loader. */
#include "test.h"

/* ---- decode ------------------------------------------------------------ */

static uint32_t imm_of(uint32_t raw)
{
    rv_insn in;
    rv_decode(raw, &in);
    return in.imm;
}

static void test_decode_immediates(void)
{
    CHECK_U32(imm_of(enc_i(-1, 0, 0, 0, OP_IMM)), 0xffffffffu);
    CHECK_U32(imm_of(enc_i(2047, 0, 0, 0, OP_IMM)), 2047);
    CHECK_U32(imm_of(enc_s(-2048, 0, 0, 2, OP_STORE)), 0xfffff800u);
    CHECK_U32(imm_of(enc_s(0x7ff, 0, 0, 2, OP_STORE)), 0x7ffu);
    CHECK_U32(imm_of(enc_b(-4096, 0, 0, 0, OP_BRANCH)), 0xfffff000u);
    CHECK_U32(imm_of(enc_b(4094, 0, 0, 0, OP_BRANCH)), 4094);
    CHECK_U32(imm_of(enc_u(0x80000000u, 0, OP_LUI)), 0x80000000u);
    CHECK_U32(imm_of(enc_j(0xffffe, 0, OP_JAL)), 0xffffeu);
    CHECK_U32(imm_of(enc_j(-0x100000, 0, OP_JAL)), 0xfff00000u);
}

static void test_decode_fields(void)
{
    rv_insn in;
    rv_decode(enc_r(0x20, 31, 17, 0, 9, OP_REG), &in);
    CHECK_U32(in.op, RV_OP_SUB);
    CHECK_U32(in.rd, 9);
    CHECK_U32(in.rs1, 17);
    CHECK_U32(in.rs2, 31);
    CHECK_U32(in.len, 4);
}

static void check_disasm(uint32_t raw, uint32_t pc, const char *expected)
{
    rv_insn in;
    char buf[64];
    rv_decode(raw, &in);
    rv_disasm(&in, pc, buf, sizeof buf);
    CHECK_STR(buf, expected);
}

static void test_disasm(void)
{
    check_disasm(enc_i(10, 0, 0, 10, OP_IMM), 0, "addi a0, zero, 10");
    check_disasm(enc_i(-1, 10, 0, 10, OP_IMM), 0, "addi a0, a0, -1");
    check_disasm(enc_s(-4, 1, 2, 2, OP_STORE), 0, "sw ra, -4(sp)");
    check_disasm(enc_i(8, 2, 4, 15, OP_LOAD), 0, "lbu a5, 8(sp)");
    check_disasm(enc_b(-8, 11, 10, 1, OP_BRANCH), 0x80000010u, "bne a0, a1, 0x80000008");
    check_disasm(enc_u(0x10000000u, 10, OP_LUI), 0, "lui a0, 0x10000");
    check_disasm(enc_j(0x20, 1, OP_JAL), 0x80000000u, "jal ra, 0x80000020");
    check_disasm(enc_i(0, 1, 0, 0, OP_JALR), 0, "jalr zero, 0(ra)");
    check_disasm(enc_r(0x20, 7, 6, 0, 5, OP_REG), 0, "sub t0, t1, t2");
    check_disasm(enc_i(0x400 | 3, 5, 5, 5, OP_IMM), 0, "srai t0, t0, 3");
    check_disasm(INSN_ECALL, 0, "ecall");
    check_disasm(INSN_EBREAK, 0, "ebreak");
    check_disasm(0, 0, ".word 0x00000000");
}

/* ---- memory bus -------------------------------------------------------- */

static void test_ram_bounds(void)
{
    fixture fx;
    uint32_t v;
    fx_init(&fx);
    CHECK(bus_read(&fx.bus, RAM_BASE, 4, &v));
    CHECK(bus_read(&fx.bus, RAM_BASE + RAM_SIZE - 4, 4, &v));
    CHECK(!bus_read(&fx.bus, RAM_BASE + RAM_SIZE - 2, 4, &v)); /* crosses the end */
    CHECK(!bus_read(&fx.bus, RAM_BASE + RAM_SIZE, 1, &v));
    CHECK(!bus_read(&fx.bus, RAM_BASE - 1, 1, &v));
    CHECK(!bus_write(&fx.bus, 0, 4, 0));
    CHECK(!bus_read(&fx.bus, RAM_BASE, 3, &v)); /* invalid size */
    fx_free(&fx);
}

static void test_bus_little_endian(void)
{
    fixture fx;
    uint32_t v = 0;
    fx_init(&fx);
    CHECK(bus_write(&fx.bus, DATA, 4, 0x11223344u));
    CHECK(bus_read(&fx.bus, DATA, 1, &v));
    CHECK_U32(v, 0x44);
    CHECK(bus_read(&fx.bus, DATA + 2, 2, &v));
    CHECK_U32(v, 0x1122);
    CHECK(bus_write(&fx.bus, DATA, 1, 0xffffffaau)); /* only the low byte */
    CHECK(bus_read(&fx.bus, DATA, 4, &v));
    CHECK_U32(v, 0x112233aau);
    fx_free(&fx);
}

static void test_device_overlap_rejected(void)
{
    fixture fx;
    mmio_device d;
    fx_init(&fx);
    d = uart_device(&fx.uart, RAM_BASE + 0x100); /* inside RAM */
    CHECK(!bus_add_device(&fx.bus, &d));
    d = uart_device(&fx.uart, UART_BASE + 4); /* overlaps existing UART */
    CHECK(!bus_add_device(&fx.bus, &d));
    d = uart_device(&fx.uart, 0x20000000u);
    CHECK(bus_add_device(&fx.bus, &d));
    fx_free(&fx);
}

static void test_load_fault(void)
{
    fixture fx;
    char msg[512];
    fx_init(&fx);
    fx.cpu.x[5] = 0x00001000u;
    fx.cpu.x[7] = 0x55;
    CHECK_U32(fx_exec(&fx, enc_i(0, 5, 2, 7, OP_LOAD)), CPU_FAULT);
    CHECK_U32(fx.cpu.exc, RV_EXC_LOAD_ACCESS);
    CHECK_U32(fx.cpu.exc_tval, 0x00001000u);
    CHECK_U32(fx.cpu.exc_pc, RAM_BASE);
    CHECK_U32(fx.cpu.x[7], 0x55); /* rd not written */
    CHECK_U32(fx.cpu.pc, RAM_BASE);
    cpu_describe_fault(&fx.cpu, msg, sizeof msg);
    CHECK(strstr(msg, "load access fault") != NULL);
    CHECK(strstr(msg, "0x00001000") != NULL);
    CHECK(strstr(msg, "lw t2, 0(t0)") != NULL);
    CHECK(strstr(msg, "RAM 0x80000000-0x800fffff") != NULL);
    fx_free(&fx);
}

static void test_store_fault(void)
{
    fixture fx;
    fx_init(&fx);
    fx.cpu.x[5] = 0;
    CHECK_U32(fx_exec(&fx, enc_s(16, 6, 5, 2, OP_STORE)), CPU_FAULT);
    CHECK_U32(fx.cpu.exc, RV_EXC_STORE_ACCESS);
    CHECK_U32(fx.cpu.exc_tval, 16);
    fx_free(&fx);
}

static void test_fetch_fault(void)
{
    fixture fx;
    char msg[512];
    fx_init(&fx);
    fx.cpu.pc = 0x00000100u;
    CHECK_U32(cpu_step(&fx.cpu), CPU_FAULT);
    CHECK_U32(fx.cpu.exc, RV_EXC_INSN_ACCESS);
    CHECK_U32(fx.cpu.exc_tval, 0x00000100u);
    cpu_describe_fault(&fx.cpu, msg, sizeof msg);
    CHECK(strstr(msg, "instruction access fault") != NULL);
    fx_free(&fx);
}

/* ---- UART -------------------------------------------------------------- */

static void test_uart_output(void)
{
    fixture fx;
    fx_init(&fx);
    fx.cpu.x[5] = UART_BASE;
    fx.cpu.x[6] = 'A';
    CHECK_U32(fx_exec(&fx, enc_s(0, 6, 5, 0, OP_STORE)), CPU_RUNNING); /* sb */
    fx.cpu.x[6] = 0x12345600u | 'B';
    CHECK_U32(fx_exec(&fx, enc_s(0, 6, 5, 2, OP_STORE)), CPU_RUNNING); /* sw: low byte */
    CHECK_STR(fx.out, "AB");
    fx_free(&fx);
}

static void test_uart_status(void)
{
    fixture fx;
    uint32_t v = 0;
    fx_init(&fx);
    fx.cpu.x[5] = UART_BASE;
    CHECK_U32(fx_exec(&fx, enc_i(UART_REG_LSR, 5, 4, 7, OP_LOAD)), CPU_RUNNING); /* lbu */
    CHECK_U32(fx.cpu.x[7], 0x60);
    CHECK(bus_write(&fx.bus, UART_BASE + 3, 1, 0x03)); /* LCR scratch */
    CHECK(bus_read(&fx.bus, UART_BASE + 3, 1, &v));
    CHECK_U32(v, 0x03);
    CHECK(!bus_read(&fx.bus, UART_BASE + UART_SIZE, 1, &v)); /* past the window */
    CHECK_STR(fx.out, "");
    fx_free(&fx);
}

/* ---- ELF loader -------------------------------------------------------- */

static void put16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

/* Builds an ELF32 executable with one PT_LOAD segment holding code at
 * vaddr, followed by bss_size zero-filled bytes. Returns the file size. */
static size_t build_elf(uint8_t *buf, size_t cap, const uint32_t *code, size_t n,
                        uint32_t vaddr, uint32_t bss_size)
{
    const uint32_t code_off = 52 + 32;
    size_t i, total = code_off + n * 4;
    uint8_t *ph = buf + 52;

    if (total > cap)
        return 0;
    memset(buf, 0, cap);
    buf[0] = 0x7f;
    buf[1] = 'E';
    buf[2] = 'L';
    buf[3] = 'F';
    buf[4] = 1; /* ELFCLASS32 */
    buf[5] = 1; /* little endian */
    buf[6] = 1; /* EV_CURRENT */
    put16(buf + 16, 2);   /* ET_EXEC */
    put16(buf + 18, 243); /* EM_RISCV */
    put32(buf + 20, 1);
    put32(buf + 24, vaddr); /* e_entry */
    put32(buf + 28, 52);    /* e_phoff */
    put16(buf + 40, 52);    /* e_ehsize */
    put16(buf + 42, 32);    /* e_phentsize */
    put16(buf + 44, 1);     /* e_phnum */

    put32(ph + 0, 1); /* PT_LOAD */
    put32(ph + 4, code_off);
    put32(ph + 8, vaddr);
    put32(ph + 12, vaddr);
    put32(ph + 16, (uint32_t)(n * 4));
    put32(ph + 20, (uint32_t)(n * 4) + bss_size);
    put32(ph + 24, 7);
    put32(ph + 28, 4);

    for (i = 0; i < n; i++)
        put32(buf + code_off + i * 4, code[i]);
    return total;
}

static void test_elf_load_and_run(void)
{
    const uint32_t code[] = {
        enc_u(UART_BASE, 5, OP_LUI),       /* lui  t0, 0x10000 */
        enc_i('H', 0, 0, 6, OP_IMM),       /* li   t1, 'H' */
        enc_s(0, 6, 5, 0, OP_STORE),       /* sb   t1, 0(t0) */
        enc_i('i', 0, 0, 6, OP_IMM),       /* li   t1, 'i' */
        enc_s(0, 6, 5, 0, OP_STORE),       /* sb   t1, 0(t0) */
        enc_i(7, 0, 0, 10, OP_IMM),        /* li   a0, 7 */
        INSN_ECALL,
    };
    const size_t n = sizeof code / sizeof code[0];
    const uint32_t vaddr = RAM_BASE + 0x100;
    uint8_t file[256];
    uint8_t *bss;
    char err[256] = "";
    uint32_t entry = 0;
    size_t size, i;
    fixture fx;

    fx_init(&fx);
    size = build_elf(file, sizeof file, code, n, vaddr, 16);
    CHECK(size > 0);

    /* Dirty the bss area so we can see that the loader clears it. */
    bss = bus_ram_ptr(&fx.bus, vaddr + (uint32_t)n * 4, 16);
    CHECK(bss != NULL);
    if (bss)
        memset(bss, 0xaa, 16);

    CHECK(elf_load_buffer(&fx.bus, file, size, &entry, err, sizeof err));
    CHECK_STR(err, "");
    CHECK_U32(entry, vaddr);
    if (bss)
        for (i = 0; i < 16; i++)
            CHECK_U32(bss[i], 0);

    cpu_init(&fx.cpu, &fx.bus, entry);
    CHECK_U32(cpu_run(&fx.cpu, 1000), CPU_HALTED);
    CHECK_U32(fx.cpu.exit_code, 7);
    CHECK_U32(fx.cpu.instret, 6);
    CHECK_STR(fx.out, "Hi");
    fx_free(&fx);
}

static void test_elf_rejects_bad_files(void)
{
    const uint32_t code[] = {INSN_ECALL};
    uint8_t file[256];
    char err[256];
    uint32_t entry;
    size_t size;
    fixture fx;

    fx_init(&fx);

    /* truncated */
    size = build_elf(file, sizeof file, code, 1, RAM_BASE, 0);
    CHECK(!elf_load_buffer(&fx.bus, file, 40, &entry, err, sizeof err));
    CHECK(err[0] != '\0');

    /* bad magic */
    file[1] = 'X';
    CHECK(!elf_load_buffer(&fx.bus, file, size, &entry, err, sizeof err));
    CHECK(strstr(err, "magic") != NULL);

    /* 64-bit class */
    size = build_elf(file, sizeof file, code, 1, RAM_BASE, 0);
    file[4] = 2;
    CHECK(!elf_load_buffer(&fx.bus, file, size, &entry, err, sizeof err));
    CHECK(strstr(err, "32-bit") != NULL);

    /* wrong machine (x86-64) */
    size = build_elf(file, sizeof file, code, 1, RAM_BASE, 0);
    put16(file + 18, 62);
    CHECK(!elf_load_buffer(&fx.bus, file, size, &entry, err, sizeof err));
    CHECK(strstr(err, "RISC-V") != NULL);

    /* compressed-instruction flag */
    size = build_elf(file, sizeof file, code, 1, RAM_BASE, 0);
    put32(file + 36, 1);
    CHECK(!elf_load_buffer(&fx.bus, file, size, &entry, err, sizeof err));

    /* segment outside RAM */
    size = build_elf(file, sizeof file, code, 1, 0x00001000u, 0);
    CHECK(!elf_load_buffer(&fx.bus, file, size, &entry, err, sizeof err));
    CHECK(strstr(err, "outside RAM") != NULL);

    /* segment running past the end of RAM */
    size = build_elf(file, sizeof file, code, 1, RAM_BASE + RAM_SIZE - 4, 16);
    CHECK(!elf_load_buffer(&fx.bus, file, size, &entry, err, sizeof err));

    fx_free(&fx);
}

void run_system_tests(void)
{
    RUN_TEST(test_decode_immediates);
    RUN_TEST(test_decode_fields);
    RUN_TEST(test_disasm);
    RUN_TEST(test_ram_bounds);
    RUN_TEST(test_bus_little_endian);
    RUN_TEST(test_device_overlap_rejected);
    RUN_TEST(test_load_fault);
    RUN_TEST(test_store_fault);
    RUN_TEST(test_fetch_fault);
    RUN_TEST(test_uart_output);
    RUN_TEST(test_uart_status);
    RUN_TEST(test_elf_load_and_run);
    RUN_TEST(test_elf_rejects_bad_files);
}
