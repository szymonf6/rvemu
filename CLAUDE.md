# rvemu – notes for Claude Code

A RISC-V RV32I emulator in C11, built with CMake, no external dependencies. The user-facing documentation is in `README.md`.

## Status

Builds warning-free with GCC (`-Wall -Wextra -Wpedantic`); all unit tests pass and `tests/run_programs.sh` passes for `hello`, `fib` and `sort`. Not yet verified: Clang and MSVC (`/W4`).

## Build and test

```sh
cmake -S . -B build                      # add -G Ninja -DCMAKE_C_COMPILER=gcc for MinGW on Windows
cmake --build build
ctest --test-dir build --output-on-failure
tests/run_programs.sh build/rvemu programs   # end-to-end only
```

Sample programs (needs a bare-metal RISC-V GCC; the prebuilt `programs/*.elf` are committed):

```sh
make -C programs                          # default CROSS=riscv64-unknown-elf-
make -C programs CROSS=riscv-none-elf-    # e.g. xPack toolchain; on Windows use mingw32-make
```

If tools are not on `PATH`, ask the user where they are installed instead of guessing. After changing anything under `programs/`, rebuild the ELFs, rerun `run_programs.sh` and commit the updated `.elf` files. The Makefile uses `-ffile-prefix-map` so the debug info contains no absolute paths from the build machine — keep it that way.

## Requirements (original brief)

- Interpreter for full RV32I, correct sign extension, `x0` always 0.
- ELF32 loader: segments into memory, `pc` = entry point.
- Memory map: 1 MB RAM at `0x80000000`, UART MMIO at `0x10000000` (written bytes → stdout). Access outside the map → readable error.
- `ecall`/`ebreak` stop execution, `a0` = exit code.
- CLI: `rvemu [--trace] program.elf`; `--trace` prints pc, decoded instruction and changed registers.
- C unit tests for every instruction + a script that runs the sample programs and checks their output.
- `programs/`: hello world over UART, Fibonacci, simple sort; Makefile using `riscv64-unknown-elf-gcc -march=rv32i -mabi=ilp32`.
- README (build, run, tests), MIT license, `.gitignore`.
- Modular structure (cpu, decode, memory, elf, uart) ready for future M, C, CSR, interrupts, GDB stub.

## Architecture

- `src/cpu.c/h` – hart state, `cpu_execute` (one decoded instruction), `cpu_step`/`cpu_run`, trace (stderr), `cpu_describe_fault`. Exceptions use standard RISC-V cause codes (`rv_exception`); `stop()` turns ecall/ebreak into HALTED and everything else into FAULT – CSR trap handling will go there.
- `src/decode.c/h` – `rv_decode` → `rv_insn` (op, already sign-extended imm, rd/rs1/rs2, len), `rv_disasm`, `rv_sext`, `rv_as_signed`.
- `src/memory.c/h` – `bus_t`: RAM + a table of `mmio_device`s with callbacks; `bus_read`/`bus_write` (1/2/4 bytes, little-endian, misaligned RAM accesses allowed), `bus_ram_ptr`, `bus_format_map`.
- `src/uart.c/h` – 16550-style UART: THR (offset 0) sends a byte to the sink, LSR (offset 5) always reads 0x60, other registers are scratch.
- `src/elf.c/h` – `elf_load_buffer`/`elf_load_file`; rejects ELF64, non-RISC-V, non-EXEC, the RVC flag, and segments outside RAM.
- `src/main.c` – CLI. Exit codes: `a0 & 0xff`; 2 = bad arguments; 255 = emulator error. stdout is binary mode on Windows. Initial `sp` = `0x80100000`.
- `tests/` – own mini-framework (`test.h`, `CHECK*` macros, `enc_r/i/s/b/u/j` encoders, a fixture with a UART capturing output). `test_isa.c` – one test per instruction; `test_system.c` – decoder/disasm, bus, UART, ELF (built in memory). `run_programs.sh` – end-to-end test, exit 77 = skip.
- `programs/` – `crt0.S`, `link.ld`, `runtime.c/h` (UART, printing without division, memset/memcpy), `hello.c`, `fib.c`, `sort.c`, `expected/` (`<name>.out` stdout, `<name>.code` exit code; LF line endings enforced by `.gitattributes`).

## Code conventions

- C11, no compiler extensions (`CMAKE_C_EXTENSIONS OFF`), no external dependencies.
- Guest arithmetic only on `uint32_t` – portable, no UB or implementation-defined behaviour; use `rv_as_signed`/`rv_sext` for signed views.
- Code, comments and docs in English.
- Every new instruction gets a unit test in `tests/test_isa.c`.

## To do

1. Verify the build with Clang and MSVC (`/W4`; possible signed→unsigned conversion warnings in tests with negative immediates).
2. Cosmetic: ld warns "sort.elf has a LOAD segment with RWX permissions" (single `rwx` RAM region in `link.ld`); harmless.
3. Future extensions (see README, "Planned extensions"): M, C, Zicsr/CSR + traps and interrupts (CLINT), GDB stub.
