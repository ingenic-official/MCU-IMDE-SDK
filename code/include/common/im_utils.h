/**
 * @file im_utils.h
 * @brief Common SDK utility macros.
 */
#ifndef IM_UTILS_H
#define IM_UTILS_H

#ifndef IM_ARRAY_SIZE
#define IM_ARRAY_SIZE(array) (sizeof(array) / sizeof((array)[0]))
#endif

#ifndef IM_ALIGN
#define IM_ALIGN(value, align) \
    (((value) + (align) - 1) - (((value) + (align) - 1) % (align)))
#endif

#ifndef IM_ALIGN_UP
#define IM_ALIGN_UP(value, align) (((value) + (align) - 1) & ~((align) - 1))
#endif

#ifndef TRUE
#define TRUE 1
#endif

#ifndef FALSE
#define FALSE 0
#endif

#ifndef ARRAY_SIZE
#define ARRAY_SIZE(array) IM_ARRAY_SIZE(array)
#endif

/* Considering that min/max/clamp are tool macros and lowercase, the IM_ prefix is not added. */
#ifndef min
#define min(x, y) ({ \
    typeof(x) _min1 = (x); \
    typeof(y) _min2 = (y); \
    (void) (&_min1 == &_min2); \
    _min1 < _min2 ? _min1 : _min2; \
})
#endif

#ifndef max
#define max(x, y) ({ \
    typeof(x) _max1 = (x); \
    typeof(y) _max2 = (y); \
    (void) (&_max1 == &_max2); \
    _max1 > _max2 ? _max1 : _max2; \
})
#endif

#ifndef clamp
#define clamp(val, lo, hi) min((typeof(val))max(val, lo), hi)
#endif

#ifndef ALIGN
#define ALIGN(value, align) IM_ALIGN(value, align)
#endif

#ifndef ALIGN_UP
#define ALIGN_UP(value, align) IM_ALIGN_UP(value, align)
#endif

#endif /* IM_UTILS_H */
