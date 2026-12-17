# Sample bare-metal programs for rvemu.
#   make            build all ELFs
#   make dump       write disassembly listings (*.dump)
#   make clean

CROSS   ?= riscv64-unknown-elf-
CC      := $(CROSS)gcc
OBJDUMP := $(CROSS)objdump

# Keep absolute build paths out of the DWARF info of the committed ELFs.
GCC_INC := $(abspath $(shell $(CC) -print-file-name=include))
PREFIX_MAP := -ffile-prefix-map=$(CURDIR)=. \
              $(if $(GCC_INC),-ffile-prefix-map=$(GCC_INC)=/gcc/include)

ARCH    := -march=rv32i -mabi=ilp32
CFLAGS  := $(ARCH) -O2 -g -Wall -Wextra -ffreestanding -fno-builtin \
           -fno-tree-loop-distribute-patterns -mcmodel=medany \
           $(PREFIX_MAP)
LDFLAGS := $(ARCH) -nostdlib -nostartfiles -static -T link.ld -Wl,--gc-sections

PROGRAMS := hello fib sort
COMMON   := crt0.S runtime.c
DEPS     := $(COMMON) runtime.h link.ld Makefile

all: $(PROGRAMS:%=%.elf)

%.elf: %.c $(DEPS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(COMMON) $<

dump: $(PROGRAMS:%=%.dump)

%.dump: %.elf
	$(OBJDUMP) -d $< > $@

clean:
	rm -f *.elf *.dump *.o

.PHONY: all dump clean
