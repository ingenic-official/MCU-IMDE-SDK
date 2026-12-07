#include <stdbool.h>
#include <string.h>

#include "lib/im_ring_mem.h"

static size_t im_ring_mem_used(const struct ring_mem *ring)
{
    size_t used;

    if (!ring || !ring->mem_size)
        return 0U;
    used = ring->write_pos - ring->read_pos;
    return used <= ring->mem_size ? used : 0U;
}

error_code_t im_ring_mem_init(struct ring_mem *ring, void *mem, size_t size)
{
    if (!ring || !mem)
        return IM_ERR_INVALID_PARAM;
    ring->mem_addr = (unsigned long)mem;
    ring->mem_size = size;
    ring->write_pos = 0U;
    ring->read_pos = 0U;
    ring->write_addr = (uint8_t *)mem;
    ring->read_addr = (uint8_t *)mem;
    return IM_OK;
}

size_t im_ring_mem_readable_size(const struct ring_mem *ring)
{
    return im_ring_mem_used(ring);
}

size_t im_ring_mem_writable_size(const struct ring_mem *ring)
{
    if (!ring || !ring->mem_size)
        return 0U;
    return ring->mem_size - im_ring_mem_used(ring);
}

size_t im_ring_mem_write(struct ring_mem *ring, const void *buf, size_t size)
{
    const uint8_t *src = (const uint8_t *)buf;
    uint8_t *mem;
    size_t write_pos, pos, first, writable;

    if (!ring || !ring->write_addr || !ring->mem_size || !size)
        return 0U;

    writable = im_ring_mem_writable_size(ring);
    if (!writable)
        return 0U;

    if (size > writable)
        size = writable;

    write_pos = ring->write_pos;
    mem = ring->write_addr;
    pos = write_pos % ring->mem_size;
    first = ring->mem_size - pos;
    if (buf) {
        if (size > first) {
            memcpy(mem + pos, src, first);
            memcpy(mem, src + first, size - first);
        } else {
            memcpy(mem + pos, src, size);
        }
    }
    ring->write_pos = write_pos + size;
    return size;
}

size_t im_ring_mem_read(struct ring_mem *ring, void *buf, size_t size)
{
    uint8_t *dst = (uint8_t *)buf;
    uint8_t *mem;
    size_t read_pos, pos, first, readable;

    if (!ring || !ring->read_addr || !ring->mem_size || !size)
        return 0U;

    readable = im_ring_mem_readable_size(ring);
    if (!readable)
        return 0U;

    if (size > readable)
        size = readable;

    read_pos = ring->read_pos;
    mem = ring->read_addr;
    pos = read_pos % ring->mem_size;
    first = ring->mem_size - pos;
    if (buf) {
        if (size > first) {
            memcpy(dst, mem + pos, first);
            memcpy(dst + first, mem, size - first);
        } else {
            memcpy(dst, mem + pos, size);
        }
    }
    ring->read_pos = read_pos + size;
    return size;
}

void im_ring_mem_set_virt_addr_for_write(struct ring_mem *ring, void *write_addr)
{
    if (ring)
        ring->write_addr = (uint8_t *)write_addr;
}

void im_ring_mem_set_virt_addr_for_read(struct ring_mem *ring, void *read_addr)
{
    if (ring)
        ring->read_addr = (uint8_t *)read_addr;
}

void im_ring_mem_clean(struct ring_mem *ring)
{
    if (ring)
        ring->read_pos = ring->write_pos;
}
