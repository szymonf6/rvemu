/* Physical memory bus: RAM plus memory-mapped I/O devices. */
#ifndef RVEMU_MEMORY_H
#define RVEMU_MEMORY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RVEMU_RAM_BASE 0x80000000u
#define RVEMU_RAM_SIZE (1024u * 1024u)

#define BUS_MAX_DEVICES 8

/* A memory-mapped device. Offsets passed to the callbacks are relative to
 * base; size is 1, 2 or 4 bytes. A callback returns false to signal an
 * access fault. A NULL callback makes that access direction fault. */
typedef struct {
    const char *name;
    uint32_t base;
    uint32_t size;
    void *ctx;
    bool (*read)(void *ctx, uint32_t offset, unsigned size, uint32_t *value);
    bool (*write)(void *ctx, uint32_t offset, unsigned size, uint32_t value);
} mmio_device;

typedef struct {
    uint8_t *ram;
    uint32_t ram_base;
    uint32_t ram_size;
    mmio_device devices[BUS_MAX_DEVICES];
    unsigned num_devices;
} bus_t;

/* Allocates zero-filled RAM. Returns false on bad parameters or OOM. */
bool bus_init(bus_t *bus, uint32_t ram_base, uint32_t ram_size);
void bus_free(bus_t *bus);

/* Registers a device. Fails if the table is full or the range overlaps
 * RAM or another device. The descriptor is copied. */
bool bus_add_device(bus_t *bus, const mmio_device *dev);

/* Little-endian accesses of 1, 2 or 4 bytes. Misaligned RAM accesses are
 * supported. Return false if any byte of the access is not mapped. */
bool bus_read(bus_t *bus, uint32_t addr, unsigned size, uint32_t *value);
bool bus_write(bus_t *bus, uint32_t addr, unsigned size, uint32_t value);

/* Direct pointer into RAM for [addr, addr+len), or NULL if the range is
 * not entirely inside RAM. Used by loaders. */
uint8_t *bus_ram_ptr(bus_t *bus, uint32_t addr, uint32_t len);

/* Writes a human-readable memory map, e.g.
 * "RAM 0x80000000-0x800fffff, uart 0x10000000-0x10000007". */
void bus_format_map(const bus_t *bus, char *buf, size_t len);

#endif
