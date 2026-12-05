#ifndef CPU_FFS_H
#define CPU_FFS_H

#define BITS_PER_LONG 32

static inline unsigned long __fls(unsigned long word)
{
    int num;

    num = BITS_PER_LONG - 1;
    if ((word & (~0UL << (BITS_PER_LONG - 16))) == 0UL) {
        num -= 16;
        word <<= 16;
    }
    if ((word & (~0UL << (BITS_PER_LONG - 8))) == 0UL) {
        num -= 8;
        word <<= 8;
    }
    if ((word & (~0UL << (BITS_PER_LONG - 4))) == 0UL) {
        num -= 4;
        word <<= 4;
    }
    if ((word & (~0UL << (BITS_PER_LONG - 2))) == 0UL) {
        num -= 2;
        word <<= 2;
    }
    if ((word & (~0UL << (BITS_PER_LONG - 1))) == 0UL) {
        num -= 1;
    }
    return (unsigned long)num;
}

static inline unsigned long __ffs(unsigned long word)
{
    return __fls(word & (0UL - word));
}

static inline int _fls(int value)
{
    int result;
    unsigned int word;

    if (value == 0) {
        return 0;
    }

    result = 32;
    word = (unsigned int)value;
    if ((word & 0xffff0000U) == 0U) {
        word <<= 16;
        result -= 16;
    }
    if ((word & 0xff000000U) == 0U) {
        word <<= 8;
        result -= 8;
    }
    if ((word & 0xf0000000U) == 0U) {
        word <<= 4;
        result -= 4;
    }
    if ((word & 0xc0000000U) == 0U) {
        word <<= 2;
        result -= 2;
    }
    if ((word & 0x80000000U) == 0U) {
        result -= 1;
    }
    return result;
}

static inline int _ffs(int word)
{
    if (word == 0) {
        return 0;
    }

    return _fls(word & -word);
}

#define _ffz(value) __ffs(~(value))

static inline int cpu_fls(unsigned int value)
{
    int position;

    if (value == 0U) {
        return 0;
    }

    position = 1;
    if ((value >> 16) != 0U) {
        value >>= 16;
        position += 16;
    }
    if ((value >> 8) != 0U) {
        value >>= 8;
        position += 8;
    }
    if ((value >> 4) != 0U) {
        value >>= 4;
        position += 4;
    }
    if ((value >> 2) != 0U) {
        value >>= 2;
        position += 2;
    }
    if ((value >> 1) != 0U) {
        position += 1;
    }
    return position;
}

static inline int cpu_ffs(unsigned int word)
{
    if (word == 0U) {
        return 0;
    }

    return cpu_fls(word & (0U - word));
}

#endif /* CPU_FFS_H */
