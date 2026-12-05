/**
 * @file im_include_bin.h
 * @brief Common helpers for embedding binary files into read-only data.
 */
#ifndef IM_INCLUDE_BIN_H
#define IM_INCLUDE_BIN_H

#include <stdint.h>

#define IM_INCBIN_EXTERN(NAME)               \
    extern const uint8_t NAME##Data[];       \
    extern const uint8_t NAME##End[];        \
    extern const uint32_t NAME##Size

#define IM_INCBIN_STRINGIFY_(VALUE) #VALUE
#define IM_INCBIN_STRINGIFY(VALUE)  IM_INCBIN_STRINGIFY_(VALUE)

#define IM_INCBIN_DEFAULT_ALIGN 64

#define IM_INCBIN_IMPL(NAME, FILENAME, ALIGN)                          \
    __asm__(".section .rodata\n"                                       \
            ".balign " IM_INCBIN_STRINGIFY(ALIGN) "\n"                \
            ".global " #NAME "Data\n"                                  \
            #NAME "Data:\n"                                            \
            ".incbin \"" FILENAME "\"\n"                               \
            ".global " #NAME "End\n"                                   \
            ".balign 1\n"                                              \
            #NAME "End:\n"                                             \
            ".byte 1\n"                                                \
            ".global " #NAME "Size\n"                                  \
            ".balign 4\n"                                              \
            #NAME "Size:\n"                                            \
            ".int " #NAME "End - " #NAME "Data\n");                    \
    IM_INCBIN_EXTERN(NAME)

/* Internal argument-count dispatch helpers for IM_INCBIN. */
#define IM_INCBIN_GET_MACRO(_1, _2, _3, NAME, ...) NAME
#define IM_INCBIN2(NAME, FILENAME) \
    IM_INCBIN_IMPL(NAME, FILENAME, IM_INCBIN_DEFAULT_ALIGN)
#define IM_INCBIN3(NAME, FILENAME, ALIGN) \
    IM_INCBIN_IMPL(NAME, FILENAME, ALIGN)

/**
 * @brief Embed a binary file with optional start alignment.
 *
 * Usage:
 *   IM_INCBIN(name, "file.bin")
 *   IM_INCBIN(name, "file.bin", 128)
 *
 * @param ALIGN Optional alignment in bytes. It must be a positive power of
 *       two accepted by the assembler .balign directive. The default is
 *       @ref IM_INCBIN_DEFAULT_ALIGN (64 bytes). Use an integer literal such
 *       as 128; C integer suffixes such as 128U are not valid assembler input.
 */
#define IM_INCBIN(...) \
    IM_INCBIN_GET_MACRO(__VA_ARGS__, IM_INCBIN3, IM_INCBIN2)(__VA_ARGS__)

#endif /* IM_INCLUDE_BIN_H */
