# rvemu

A RISC-V **RV32I** emulator written in C11 with no external dependencies.

- Interpreter for the complete RV32I base instruction set (37 computational instructions plus `fence`, `ecall` and `ebreak`).
- ELF32 loader (little-endian, `EM_RISCV`) that copies `PT_LOAD` segments into RAM and sets `pc` to `e_entry`.
- Memory map:

  | Range                     | Device                                       |
  |---------------------------|----------------------------------------------|
  | `0x80000000`–`0x800fffff` | RAM, 1 MB                                    |
  | `0x10000000`–`0x10000007` | UART (16550-like): a byte written to `0x10000000` goes to stdout |

  Any access outside these ranges stops emulation with a readable message, e.g.:

  ```
  rvemu: error: load access fault: address 0x00001000 is not mapped (pc=0x80000010: lw a0, 0(a5); memory map: RAM 0x80000000-0x800fffff, uart 0x10000000-0x10000007)
  ```

- `ecall` and `ebreak` stop execution; the value of register `a0` becomes the process exit code.

## Building

You need a C11 compiler (GCC, Clang or MSVC) and CMake ≥ 3.13.

```sh
cmake -S . -B build
cmake --build build
```

The executable is `build/rvemu` (with the Visual Studio generator: `build/Release/rvemu.exe`).

On Windows without Visual Studio, a MinGW-w64 GCC distribution such as [WinLibs](https://winlibs.com/) (available via `winget install BrechtSanders.WinLibs.POSIX.UCRT`) ships GCC, Ninja and `mingw32-make`:

```sh
cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=gcc
cmake --build build
```

## Running

```sh
rvemu [--trace] program.elf
```

- `--trace` prints to **stderr**, for every instruction, its address, the instruction word, the decoded instruction and the registers it changed:

  ```
  80000000:  00001197  auipc gp, 0x1                gp=0x80001000
  80000004:  9e018193  addi gp, gp, -1568           gp=0x800009e0
  ```

  UART output goes to stdout, so the two streams can be separated (`2> trace.txt`).

Exit codes:

| Code     | Meaning                                                          |
|----------|------------------------------------------------------------------|
| 0–255    | `a0 & 0xff` at the time of `ecall`/`ebreak`                      |
| 2        | invalid command-line arguments                                   |
| 255      | emulator error: the ELF could not be loaded, or an exception occurred (bad address, illegal instruction, jump to a misaligned address) |

The message on stderr always tells whether the code came from the program or from the emulator.

At startup `sp` points to the end of RAM (`0x80100000`); all other registers are zero.

## Sample programs

The `programs/` directory contains bare-metal programs: `hello` (hello world over the UART), `fib` (the first 20 Fibonacci numbers) and `sort` (insertion sort). Prebuilt `*.elf` files are committed, so you can run them right away:

```sh
./build/rvemu programs/hello.elf
```

Rebuilding them requires a `riscv64-unknown-elf-gcc` toolchain and `make`:

```sh
make -C programs            # hello.elf, fib.elf, sort.elf
make -C programs dump       # disassembly listings *.dump
```

The programs are compiled with `-march=rv32i -mabi=ilp32`. They use neither libc nor libgcc: `programs/runtime.c` provides UART output, number printing (without division, which RV32I lacks) and `memset`/`memcpy`. `crt0.S` sets up `gp` and `sp`, clears `.bss`, calls `main` and finishes with `ecall`, with `main`'s return value in `a0`.

Toolchains with a different prefix are selected with `CROSS`:

- **Linux** – Debian/Ubuntu: `sudo apt install gcc-riscv64-unknown-elf` (default prefix, nothing to set). Arch Linux: `pacman -S riscv64-elf-gcc` and `make -C programs CROSS=riscv64-elf-`. A `riscv32-unknown-elf-` toolchain works too: `make -C programs CROSS=riscv32-unknown-elf-`.
- **Windows** – the [xPack GNU RISC-V Embedded GCC](https://github.com/xpack-dev-tools/riscv-none-elf-gcc-xpack/releases) (unpack the `win32-x64.zip` and add its `bin` to `PATH`) together with `mingw32-make` from WinLibs: `mingw32-make -C programs CROSS=riscv-none-elf-`.

## Tests

```sh
ctest --test-dir build --output-on-failure      # Visual Studio: add -C Release
```

- `unit` – C unit tests (`tests/`): a separate test for every RV32I instruction (including sign extension, shift edge cases, `x0`, misaligned jumps and illegal encodings), plus tests of the decoder and disassembler, the memory bus, the UART and the ELF loader (using ELFs built in memory, so no RISC-V toolchain is needed).
- `programs` – `tests/run_programs.sh` runs the sample programs and compares their output with `programs/expected/<name>.out` and their exit code with `<name>.code`. If the ELF files are missing, the script builds them with `make`; if there is no RISC-V compiler, the test is skipped. Requires `bash` (on Windows: Git Bash).

The script can also be run by hand:

```sh
tests/run_programs.sh build/rvemu programs
```

## Code layout

| File             | Responsibility                                                          |
|------------------|-------------------------------------------------------------------------|
| `src/cpu.c/h`    | hart state, instruction execution, fetch/decode/execute loop, trace, exception descriptions |
| `src/decode.c/h` | decoding an instruction word into `rv_insn`, register names, disassembler |
| `src/memory.c/h` | bus: RAM and a table of MMIO devices with read/write callbacks          |
| `src/uart.c/h`   | the UART as an `mmio_device`                                            |
| `src/elf.c/h`    | ELF32 loader                                                            |
| `src/main.c`     | command-line interface                                                  |

### Planned extensions

The code is structured for further extension:

- **M** – new `rv_op` values and decoding of `funct7 == 0x01` in `OPC_OP` (`decode.c`), execution in `cpu_execute`.
- **C** – the decoder already detects 16-bit encodings (`(raw & 3) != 3`) and has the `rv_insn.len` field; `pc` advances by `len`, and the required jump alignment is controlled by `RV_IALIGN_MASK`. Instruction fetch will need to be split into two 16-bit reads.
- **CSRs and interrupts** – exceptions use the standard RISC-V cause codes (`rv_exception`, with `exc_pc` and `exc_tval`), so trap handling (`mtvec`, `mepc`, `mcause`, `mtval`) only needs to be added in `stop()` in `cpu.c` instead of halting emulation. Zicsr encodings currently end up in the `OPC_SYSTEM` branch.
- **New devices** (e.g. a CLINT for timer interrupts) – additional `mmio_device`s registered with `bus_add_device`.
- **GDB stub** – `cpu_step`, the public `cpu_t.x`/`pc` and `bus_read`/`bus_write` are enough to handle the `g`/`G`/`m`/`M`/`s`/`c` packets; `ebreak` is reported as `RV_EXC_BREAKPOINT`, which can be used for breakpoints.

## License

MIT – see [LICENSE](LICENSE).
