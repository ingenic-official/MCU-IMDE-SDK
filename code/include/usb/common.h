#ifndef USB_COMPAT_COMMON_H
#define USB_COMPAT_COMMON_H

#include <assert.h>
#include <usb/usb_errno_compat.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bit_field.h"
#include "bits_opt.h"

#include "im_cache.h"
#include "im_config.h"
#include "im_log.h"
#include "im_mmio.h"
#include "im_utils.h"

#include <delay.h>
#include <little_things.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef int64_t s64;

#ifndef USB_COMPAT_DMA_ADDR_T_DEFINED
#define USB_COMPAT_DMA_ADDR_T_DEFINED
typedef u32 dma_addr_t;
#endif


#ifndef ushort
typedef unsigned short ushort;
#endif
#ifndef uint
typedef unsigned int uint;
#endif
#ifndef ulong
typedef unsigned long ulong;
#endif

#ifndef CONFIG_EXTAL_CLOCK
#define CONFIG_EXTAL_CLOCK 24000000UL
#endif

#ifndef ARRAY_SIZE
#define ARRAY_SIZE(array) IM_ARRAY_SIZE(array)
#endif

#ifndef ALIGN
#define ALIGN(value, align) IM_ALIGN(value, align)
#endif

#ifndef ALIGN_UP
#define ALIGN_UP(value, align) IM_ALIGN_UP(value, align)
#endif

#ifndef IS_ALIGNED
#define IS_ALIGNED(value, align) ((((uintptr_t)(value)) & ((uintptr_t)(align) - 1U)) == 0U)
#endif

/**
 * @brief Round @p value up to the next power of two.
 * @param value Value to round up; 0 rounds up to 1.
 * @return The smallest power of two greater than or equal to @p value, or 0
 *         when no such value fits in unsigned long, that is when @p value is
 *         larger than the largest representable power of two. Callers must
 *         check for 0 before using the result as a size or allocation length.
 * @note Without the guard below the running result would shift to 0 above that
 *       limit and the loop would never terminate.
 */
static inline unsigned long roundup_pow_of_two(unsigned long value)
{
    unsigned long rounded = 1UL;

    if (value == 0UL) {
        return 1UL;
    }
    while (rounded < value) {
        if (rounded > (~0UL >> 1)) {
            return 0UL;
        }
        rounded <<= 1UL;
    }
    return rounded;
}

static inline unsigned long cache_line_size(void)
{
    return (unsigned long)sys_cache_data_line_size_get();
}

static inline void *cache_align_malloc(unsigned int size)
{
    return sys_cache_legacy_aligned_malloc((size_t)size);
}

static inline void flush_dcache(unsigned long start_addr, unsigned long size)
{
    sys_cache_data_clean_by_addr((const void *)(uintptr_t)start_addr,
                                       (size_t)size);
}

static inline void invalidate_dcache(unsigned long start_addr,
                                     unsigned long size)
{
    sys_cache_data_invalidate_by_addr(
        (const void *)(uintptr_t)start_addr, (size_t)size);
}

static inline void flush_dcache_force(unsigned long start_addr,
                                      unsigned long size)
{
    unsigned long line_size;
    unsigned long delta;
    unsigned long aligned_size;

    if (size == 0UL) {
        return;
    }

    line_size = cache_line_size();
    delta = start_addr % line_size;
    start_addr -= delta;
    aligned_size = (delta + size <= line_size) ?
                   line_size : ALIGN(delta + size, line_size);
    flush_dcache(start_addr, aligned_size);
}

static inline void invalidate_dcache_force(unsigned long start_addr,
                                           unsigned long size)
{
    unsigned long line_size;
    unsigned long delta;
    unsigned long aligned_size;

    if (size == 0UL) {
        return;
    }

    line_size = cache_line_size();
    delta = start_addr % line_size;
    start_addr -= delta;
    aligned_size = (delta + size <= line_size) ?
                   line_size : ALIGN(delta + size, line_size);
    invalidate_dcache(start_addr, aligned_size);
}

static inline void flush_cache_all(void)
{
    sys_cache_clean_invalidate_all();
}

static inline void sort_up_int(int *data, int size)
{
    int k = 0;
    int i, j, tmp;

    for (i = 0; i < size - 1; i++) {
        tmp = data[i];

        for (j = i + 1; j < size; j++) {
            if (tmp > data[j]) {
                tmp = data[j];
                k = j;
            }
        }
        if (tmp != data[i]) {
            data[k] = data[i];
            data[i] = tmp;
        }
    }
}

#ifndef WARN_ON
#define WARN_ON(condition) ({ \
    int __warn = !!(condition); \
    if (__warn) { \
        IM_LOGW("WARN_ON(%s)", #condition); \
    } \
    __warn; \
})
#endif

#ifndef BUG_ON
#define BUG_ON(condition) assert(!(condition))
#endif

#ifndef panic
#define panic(format, ...) \
    do { \
        IM_LOGE("panic: " format, ##__VA_ARGS__); \
        assert(0); \
    } while (0)
#endif

#ifndef USB_LOGE
#define USB_LOGE(format, ...) IM_LOGE(format, ##__VA_ARGS__)
#endif
#ifndef USB_LOGW
#define USB_LOGW(format, ...) IM_LOGW(format, ##__VA_ARGS__)
#endif
#ifndef USB_LOGI
#define USB_LOGI(format, ...) IM_LOGI(format, ##__VA_ARGS__)
#endif
#ifndef USB_LOGD
#define USB_LOGD(format, ...) IM_LOGD(format, ##__VA_ARGS__)
#endif
#ifndef USB_PRINTF
#define USB_PRINTF(format, ...) USB_LOGI(format, ##__VA_ARGS__)
#endif
#ifndef printf
#define printf(format, ...) USB_PRINTF(format, ##__VA_ARGS__)
#endif

#ifndef debug
#ifdef DEBUG
#define debug(format, ...) USB_LOGD(format, ##__VA_ARGS__)
#else
#define debug(...) ((void)0)
#endif
#endif

#ifndef pr_err
#define pr_err(format, ...) USB_LOGE(format, ##__VA_ARGS__)
#endif
#ifndef pr_warn
#define pr_warn(format, ...) USB_LOGW(format, ##__VA_ARGS__)
#endif
#ifndef pr_info
#define pr_info(format, ...) USB_LOGI(format, ##__VA_ARGS__)
#endif
#ifndef pr_debug
#define pr_debug(format, ...) USB_LOGD(format, ##__VA_ARGS__)
#endif

#ifndef writel_av
#define writel_av(addr, value) im_mmio_write_32((uintptr_t)(addr), (uint32_t)(value))
#endif

#ifndef CPHYSADDR
#define CPHYSADDR(addr) ((uintptr_t)(addr) & IM_MMIO_PHYS_ADDR_MASK)
#endif

#ifndef KSEG0ADDR
#define KSEG0ADDR(addr) (CPHYSADDR(addr) | 0x80000000UL)
#endif

#ifndef KSEG1ADDR
#define KSEG1ADDR(addr) CPHYSADDR(addr)
#endif

#ifndef readl
#define readl(addr) im_mmio_read_32((uintptr_t)(addr))
#endif
#ifndef writel
#define writel(value, addr) im_mmio_write_32((uintptr_t)(addr), (uint32_t)(value))
#endif
#ifndef readw
#define readw(addr) im_mmio_read_16((uintptr_t)(addr))
#endif
#ifndef writew
#define writew(value, addr) im_mmio_write_16((uintptr_t)(addr), (uint16_t)(value))
#endif
#ifndef readb
#define readb(addr) im_mmio_read_8((uintptr_t)(addr))
#endif
#ifndef writeb
#define writeb(value, addr) im_mmio_write_8((uintptr_t)(addr), (uint8_t)(value))
#endif

#ifndef virt_to_phys
#define virt_to_phys(addr) CPHYSADDR(addr)
#endif

#ifndef phys_to_virt
#define phys_to_virt(addr) ((void *)(uintptr_t)(addr))
#endif

static inline u16 usb_compat_get_unaligned_le16(const void *p)
{
    const u8 *buf = (const u8 *)p;

    return (u16)((u16)buf[0] | ((u16)buf[1] << 8));
}

static inline u32 usb_compat_get_unaligned_le32(const void *p)
{
    const u8 *buf = (const u8 *)p;

    return (u32)buf[0] |
           ((u32)buf[1] << 8) |
           ((u32)buf[2] << 16) |
           ((u32)buf[3] << 24);
}

static inline u16 usb_compat_get_unaligned_be16(const void *p)
{
    const u8 *buf = (const u8 *)p;

    return (u16)(((u16)buf[0] << 8) | (u16)buf[1]);
}

static inline u32 usb_compat_get_unaligned_be24(const void *p)
{
    const u8 *buf = (const u8 *)p;

    return ((u32)buf[0] << 16) | ((u32)buf[1] << 8) | (u32)buf[2];
}

static inline u32 usb_compat_get_unaligned_be32(const void *p)
{
    const u8 *buf = (const u8 *)p;

    return ((u32)buf[0] << 24) |
           ((u32)buf[1] << 16) |
           ((u32)buf[2] << 8) |
           (u32)buf[3];
}

static inline u64 usb_compat_get_unaligned_be64(const void *p)
{
    const u8 *buf = (const u8 *)p;

    return ((u64)usb_compat_get_unaligned_be32(buf) << 32) |
           (u64)usb_compat_get_unaligned_be32(buf + 4);
}

static inline void usb_compat_put_unaligned_le16(u16 value, void *p)
{
    u8 *buf = (u8 *)p;

    buf[0] = (u8)value;
    buf[1] = (u8)(value >> 8);
}

static inline void usb_compat_put_unaligned_le32(u32 value, void *p)
{
    u8 *buf = (u8 *)p;

    buf[0] = (u8)value;
    buf[1] = (u8)(value >> 8);
    buf[2] = (u8)(value >> 16);
    buf[3] = (u8)(value >> 24);
}

static inline void usb_compat_put_unaligned_be16(u16 value, void *p)
{
    u8 *buf = (u8 *)p;

    buf[0] = (u8)(value >> 8);
    buf[1] = (u8)value;
}

static inline void usb_compat_put_unaligned_be32(u32 value, void *p)
{
    u8 *buf = (u8 *)p;

    buf[0] = (u8)(value >> 24);
    buf[1] = (u8)(value >> 16);
    buf[2] = (u8)(value >> 8);
    buf[3] = (u8)value;
}

static inline void usb_compat_put_unaligned_be64(u64 value, void *p)
{
    u8 *buf = (u8 *)p;

    usb_compat_put_unaligned_be32((u32)(value >> 32), buf);
    usb_compat_put_unaligned_be32((u32)value, buf + 4);
}

#define get_unaligned_le16(p) usb_compat_get_unaligned_le16(p)
#define get_unaligned_le32(p) usb_compat_get_unaligned_le32(p)
#define get_unaligned_be16(p) usb_compat_get_unaligned_be16(p)
#define get_unaligned_be24(p) usb_compat_get_unaligned_be24(p)
#define get_unaligned_be32(p) usb_compat_get_unaligned_be32(p)
#define get_unaligned_be64(p) usb_compat_get_unaligned_be64(p)
#define put_unaligned_le16(value, p) usb_compat_put_unaligned_le16(value, p)
#define put_unaligned_le32(value, p) usb_compat_put_unaligned_le32(value, p)
#define put_unaligned_be16(value, p) usb_compat_put_unaligned_be16(value, p)
#define put_unaligned_be32(value, p) usb_compat_put_unaligned_be32(value, p)
#define put_unaligned_be64(value, p) usb_compat_put_unaligned_be64(value, p)

#define cpu_to_le16(value) ((u16)(value))
#define cpu_to_le32(value) ((u32)(value))
#define cpu_to_le64(value) ((u64)(value))
#define le16_to_cpu(value) ((u16)(value))
#define le32_to_cpu(value) ((u32)(value))
#define le64_to_cpu(value) ((u64)(value))

#define cpu_to_be16(value) ((u16)((((u16)(value) & 0x00ffU) << 8) | \
                                  (((u16)(value) & 0xff00U) >> 8)))
#define cpu_to_be32(value) __builtin_bswap32((u32)(value))
#define cpu_to_be64(value) __builtin_bswap64((u64)(value))
#define be16_to_cpu(value) cpu_to_be16(value)
#define be32_to_cpu(value) cpu_to_be32(value)
#define be64_to_cpu(value) cpu_to_be64(value)

#define lower_32_bits(value) ((u32)((u64)(value)))
#define upper_32_bits(value) ((u32)(((u64)(value) >> 32) & 0xffffffffU))

#define MAX_ERRNO 4095UL
#define IS_ERR_VALUE(value) ((uintptr_t)(void *)(value) >= (uintptr_t)-MAX_ERRNO)

static inline void *ERR_PTR(long error)
{
    return (void *)error;
}

static inline long PTR_ERR(const void *ptr)
{
    return (long)ptr;
}

static inline void *ERR_CAST(const void *ptr)
{
    return (void *)ptr;
}

static inline bool IS_ERR(const void *ptr)
{
    return IS_ERR_VALUE((uintptr_t)ptr);
}

static inline bool IS_ERR_OR_NULL(const void *ptr)
{
    return (ptr == NULL) || IS_ERR(ptr);
}

static inline long PTR_ERR_OR_ZERO(const void *ptr)
{
    return IS_ERR(ptr) ? PTR_ERR(ptr) : 0L;
}

static inline void assert_range(unsigned long value,
                                unsigned long start,
                                unsigned long end)
{
    assert((value >= start) && (value <= end));
}

static inline void assert_bool(int value)
{
    assert((value == 0) || (value == 1));
}

#endif /* USB_COMPAT_COMMON_H */
