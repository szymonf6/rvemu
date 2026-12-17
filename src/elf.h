/* ELF32 little-endian RISC-V executable loader. */
#ifndef RVEMU_ELF_H
#define RVEMU_ELF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "memory.h"

/* Copies every PT_LOAD segment into RAM (zero-filling p_memsz beyond
 * p_filesz) and stores the entry point. On failure returns false and
 * writes a readable message into err. */
bool elf_load_buffer(bus_t *bus, const uint8_t *data, size_t size, uint32_t *entry,
                     char *err, size_t err_len);

bool elf_load_file(bus_t *bus, const char *path, uint32_t *entry, char *err, size_t err_len);

#endif
