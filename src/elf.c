#include "elf.h"

#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EI_NIDENT 16
#define ELFCLASS32 1
#define ELFDATA2LSB 1
#define ET_EXEC 2
#define EM_RISCV 243
#define PT_LOAD 1
#define EF_RISCV_RVC 0x1u

#define EHDR_SIZE 52u
#define PHDR_SIZE 32u

#define ELF_MAX_FILE_SIZE (64u * 1024u * 1024u)

static uint16_t rd16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static bool fail(char *err, size_t err_len, const char *fmt, ...)
{
    va_list ap;
    if (err && err_len) {
        va_start(ap, fmt);
        vsnprintf(err, err_len, fmt, ap);
        va_end(ap);
    }
    return false;
}

bool elf_load_buffer(bus_t *bus, const uint8_t *data, size_t size, uint32_t *entry,
                     char *err, size_t err_len)
{
    uint32_t e_entry, e_phoff, e_flags;
    uint16_t e_type, e_machine, e_phentsize, e_phnum;
    unsigned i, loaded = 0;

    if (size < EHDR_SIZE)
        return fail(err, err_len, "file too small to be an ELF (%zu bytes)", size);
    if (memcmp(data, "\x7f" "ELF", 4) != 0)
        return fail(err, err_len, "not an ELF file (bad magic)");
    if (data[4] != ELFCLASS32)
        return fail(err, err_len, "not a 32-bit ELF (EI_CLASS=%u); build with -march=rv32i -mabi=ilp32",
                    (unsigned)data[4]);
    if (data[5] != ELFDATA2LSB)
        return fail(err, err_len, "not a little-endian ELF");

    e_type = rd16(data + 16);
    e_machine = rd16(data + 18);
    e_entry = rd32(data + 24);
    e_phoff = rd32(data + 28);
    e_flags = rd32(data + 36);
    e_phentsize = rd16(data + 42);
    e_phnum = rd16(data + 44);

    if (e_machine != EM_RISCV)
        return fail(err, err_len, "ELF is not for RISC-V (e_machine=%u)", (unsigned)e_machine);
    if (e_type != ET_EXEC)
        return fail(err, err_len, "ELF is not an executable (e_type=%u)", (unsigned)e_type);
    if (e_flags & EF_RISCV_RVC)
        return fail(err, err_len,
                    "ELF uses compressed instructions (C extension), which is not supported");
    if (e_phnum == 0)
        return fail(err, err_len, "ELF has no program headers");
    if (e_phentsize < PHDR_SIZE)
        return fail(err, err_len, "bad program header size %u", (unsigned)e_phentsize);
    if ((uint64_t)e_phoff + (uint64_t)e_phnum * e_phentsize > size)
        return fail(err, err_len, "program headers extend past end of file");

    for (i = 0; i < e_phnum; i++) {
        const uint8_t *ph = data + e_phoff + (size_t)i * e_phentsize;
        uint32_t p_type = rd32(ph + 0);
        uint32_t p_offset = rd32(ph + 4);
        uint32_t p_vaddr = rd32(ph + 8);
        uint32_t p_filesz = rd32(ph + 16);
        uint32_t p_memsz = rd32(ph + 20);
        uint8_t *dst;

        if (p_type != PT_LOAD || p_memsz == 0)
            continue;
        if (p_filesz > p_memsz)
            return fail(err, err_len, "segment %u: p_filesz > p_memsz", i);
        if ((uint64_t)p_offset + p_filesz > size)
            return fail(err, err_len, "segment %u extends past end of file", i);

        dst = bus_ram_ptr(bus, p_vaddr, p_memsz);
        if (!dst)
            return fail(err, err_len,
                        "segment %u (0x%08" PRIx32 "-0x%08" PRIx32 ") lies outside RAM "
                        "0x%08" PRIx32 "-0x%08" PRIx32,
                        i, p_vaddr, (uint32_t)(p_vaddr + p_memsz - 1u), bus->ram_base,
                        bus->ram_base + bus->ram_size - 1u);

        memcpy(dst, data + p_offset, p_filesz);
        memset(dst + p_filesz, 0, p_memsz - p_filesz);
        loaded++;
    }

    if (loaded == 0)
        return fail(err, err_len, "ELF has no loadable segments");
    if (!bus_ram_ptr(bus, e_entry, 4))
        return fail(err, err_len, "entry point 0x%08" PRIx32 " is outside RAM", e_entry);

    *entry = e_entry;
    return true;
}

bool elf_load_file(bus_t *bus, const char *path, uint32_t *entry, char *err, size_t err_len)
{
    FILE *f;
    long fsize;
    uint8_t *data;
    bool ok;

    f = fopen(path, "rb");
    if (!f)
        return fail(err, err_len, "cannot open file");
    if (fseek(f, 0, SEEK_END) != 0 || (fsize = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return fail(err, err_len, "cannot determine file size");
    }
    if ((unsigned long)fsize > ELF_MAX_FILE_SIZE) {
        fclose(f);
        return fail(err, err_len, "file too large (%ld bytes)", fsize);
    }
    data = malloc(fsize > 0 ? (size_t)fsize : 1u);
    if (!data) {
        fclose(f);
        return fail(err, err_len, "out of memory");
    }
    if (fread(data, 1, (size_t)fsize, f) != (size_t)fsize) {
        free(data);
        fclose(f);
        return fail(err, err_len, "read error");
    }
    fclose(f);

    ok = elf_load_buffer(bus, data, (size_t)fsize, entry, err, err_len);
    free(data);
    return ok;
}
