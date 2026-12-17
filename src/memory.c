#include "memory.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool range_contains(uint32_t base, uint32_t len, uint32_t addr, uint32_t size)
{
    uint32_t off;
    if (addr < base)
        return false;
    off = addr - base;
    return off < len && size <= len - off;
}

static bool ranges_overlap(uint32_t a_base, uint32_t a_len, uint32_t b_base, uint32_t b_len)
{
    uint64_t a_end = (uint64_t)a_base + a_len;
    uint64_t b_end = (uint64_t)b_base + b_len;
    return (uint64_t)a_base < b_end && (uint64_t)b_base < a_end;
}

bool bus_init(bus_t *bus, uint32_t ram_base, uint32_t ram_size)
{
    memset(bus, 0, sizeof *bus);
    if (ram_size == 0 || (uint64_t)ram_base + ram_size > UINT64_C(0x100000000))
        return false;
    bus->ram = calloc(ram_size, 1);
    if (!bus->ram)
        return false;
    bus->ram_base = ram_base;
    bus->ram_size = ram_size;
    return true;
}

void bus_free(bus_t *bus)
{
    free(bus->ram);
    bus->ram = NULL;
    bus->ram_size = 0;
    bus->num_devices = 0;
}

bool bus_add_device(bus_t *bus, const mmio_device *dev)
{
    unsigned i;
    if (bus->num_devices >= BUS_MAX_DEVICES || dev->size == 0 ||
        (uint64_t)dev->base + dev->size > UINT64_C(0x100000000))
        return false;
    if (ranges_overlap(dev->base, dev->size, bus->ram_base, bus->ram_size))
        return false;
    for (i = 0; i < bus->num_devices; i++) {
        const mmio_device *d = &bus->devices[i];
        if (ranges_overlap(dev->base, dev->size, d->base, d->size))
            return false;
    }
    bus->devices[bus->num_devices++] = *dev;
    return true;
}

static mmio_device *find_device(bus_t *bus, uint32_t addr, unsigned size)
{
    unsigned i;
    for (i = 0; i < bus->num_devices; i++) {
        mmio_device *d = &bus->devices[i];
        if (range_contains(d->base, d->size, addr, size))
            return d;
    }
    return NULL;
}

static bool valid_size(unsigned size)
{
    return size == 1 || size == 2 || size == 4;
}

bool bus_read(bus_t *bus, uint32_t addr, unsigned size, uint32_t *value)
{
    mmio_device *dev;
    if (!valid_size(size))
        return false;
    if (range_contains(bus->ram_base, bus->ram_size, addr, size)) {
        const uint8_t *p = bus->ram + (addr - bus->ram_base);
        uint32_t v = 0;
        unsigned i;
        for (i = 0; i < size; i++)
            v |= (uint32_t)p[i] << (8 * i);
        *value = v;
        return true;
    }
    dev = find_device(bus, addr, size);
    if (dev && dev->read)
        return dev->read(dev->ctx, addr - dev->base, size, value);
    return false;
}

bool bus_write(bus_t *bus, uint32_t addr, unsigned size, uint32_t value)
{
    mmio_device *dev;
    if (!valid_size(size))
        return false;
    if (size < 4)
        value &= (UINT32_C(1) << (8 * size)) - 1u;
    if (range_contains(bus->ram_base, bus->ram_size, addr, size)) {
        uint8_t *p = bus->ram + (addr - bus->ram_base);
        unsigned i;
        for (i = 0; i < size; i++)
            p[i] = (uint8_t)(value >> (8 * i));
        return true;
    }
    dev = find_device(bus, addr, size);
    if (dev && dev->write)
        return dev->write(dev->ctx, addr - dev->base, size, value);
    return false;
}

uint8_t *bus_ram_ptr(bus_t *bus, uint32_t addr, uint32_t len)
{
    if (len == 0 || !range_contains(bus->ram_base, bus->ram_size, addr, len))
        return NULL;
    return bus->ram + (addr - bus->ram_base);
}

void bus_format_map(const bus_t *bus, char *buf, size_t len)
{
    size_t used;
    unsigned i;
    int n;

    if (len == 0)
        return;
    n = snprintf(buf, len, "RAM 0x%08" PRIx32 "-0x%08" PRIx32, bus->ram_base,
                 bus->ram_base + bus->ram_size - 1u);
    used = n < 0 ? 0 : (size_t)n;
    for (i = 0; i < bus->num_devices && used < len; i++) {
        const mmio_device *d = &bus->devices[i];
        n = snprintf(buf + used, len - used, ", %s 0x%08" PRIx32 "-0x%08" PRIx32,
                     d->name ? d->name : "mmio", d->base, d->base + d->size - 1u);
        if (n < 0)
            break;
        used += (size_t)n;
    }
}
