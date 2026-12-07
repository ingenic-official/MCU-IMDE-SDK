#ifndef USB_COMPAT_LITTLE_THINGS_H
#define USB_COMPAT_LITTLE_THINGS_H

#include <stddef.h>
#include <stdint.h>

#include "lib/im_list.h"

#ifndef UNUSED
#define UNUSED(x) ((void)(x))
#endif

#ifndef address_offset
#define address_offset(ptr, offset) ((void *)((uint8_t *)(ptr) + (offset)))
#endif

#ifndef BIT
#define BIT(nr) (1UL << (nr))
#endif

#ifndef BITS_PER_LONG
#define BITS_PER_LONG (sizeof(unsigned long) * 8U)
#endif

#ifndef BIT_MASK
#define BIT_MASK(start, end) ((((1UL << ((end) - (start) + 1U)) - 1UL)) << (start))
#endif

#ifndef modify_val
#define modify_val(value, bits_to_clear, bits_to_set) \
    do { \
        (value) = ((value) & ~(bits_to_clear)) | (bits_to_set); \
    } while (0)
#endif

#ifndef min
#define min(x, y) ({ \
    typeof(x) _min1 = (x); \
    typeof(y) _min2 = (y); \
    (void)(&_min1 == &_min2); \
    _min1 < _min2 ? _min1 : _min2; \
})
#endif

#ifndef max
#define max(x, y) ({ \
    typeof(x) _max1 = (x); \
    typeof(y) _max2 = (y); \
    (void)(&_max1 == &_max2); \
    _max1 > _max2 ? _max1 : _max2; \
})
#endif

#ifndef min_t
#define min_t(type, x, y) ((type)(x) < (type)(y) ? (type)(x) : (type)(y))
#endif

#ifndef max_t
#define max_t(type, x, y) ((type)(x) > (type)(y) ? (type)(x) : (type)(y))
#endif

#ifndef clamp
#define clamp(value, low, high) min((typeof(value))max(value, low), high)
#endif

#ifndef __round_mask
#define __round_mask(x, y) ((__typeof__(x))((y) - 1U))
#endif

#ifndef round_up
#define round_up(x, y) ((((x) - 1U) | __round_mask(x, y)) + 1U)
#endif

#ifndef round_down
#define round_down(x, y) ((x) & ~__round_mask(x, y))
#endif

#ifndef DIV_ROUND_UP
#define DIV_ROUND_UP(n, d) (((n) + (d) - 1U) / (d))
#endif

#ifndef roundup
#define roundup(x, y) ({ \
    typeof(y) __y = (y); \
    (((x) + (__y - 1U)) / __y) * __y; \
})
#endif

#ifndef rounddown
#define rounddown(x, y) ({ \
    typeof(x) __x = (x); \
    __x - (__x % (y)); \
})
#endif

#ifndef likely
#define likely(x) __builtin_expect(!!(x), 1)
#endif

#ifndef unlikely
#define unlikely(x) __builtin_expect(!!(x), 0)
#endif

#ifndef __packed
#define __packed __attribute__((packed))
#endif

#ifndef __aligned
#define __aligned(x) __attribute__((aligned(x)))
#endif

#ifndef __maybe_unused
#define __maybe_unused __attribute__((unused))
#endif

#ifndef __weak
#define __weak __attribute__((weak))
#endif

#endif /* USB_COMPAT_LITTLE_THINGS_H */
