#ifndef STACKTRACE_H
#define STACKTRACE_H

#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*stacktrace_write_line_t)(const char *line, void *user_ctx);

typedef struct {
    const char *name;
    uintptr_t address;
    uintptr_t offset;
} stacktrace_symbol_t;

/**
 * @brief Look up the nearest function symbol for a program address.
 * @param address Program address to resolve.
 * @param[out] symbol_out Resolved symbol. Must not be NULL.
 * @return true when a symbol is found, otherwise false.
 * @note Returns false when symbol generation is disabled.
 */
bool stacktrace_lookup_symbol(uintptr_t address,
                              stacktrace_symbol_t *symbol_out);

/**
 * @brief Collect program counters by unwinding a saved CPU context.
 * @param sp Saved stack pointer.
 * @param pc Saved program counter.
 * @param ra Saved return address.
 * @param[out] frames_out Destination array for collected program counters.
 * @param max_frames Capacity of @p frames_out.
 * @return Number of program counters written to @p frames_out.
 * @note The function performs no logging and does not allocate memory.
 */
uint32_t stacktrace_collect_frames(uintptr_t sp,
                                   uintptr_t pc,
                                   uintptr_t ra,
                                   uintptr_t *frames_out,
                                   uint32_t max_frames);

/**
 * @brief Dump a stack trace from a saved CPU context.
 * @param sp Saved stack pointer.
 * @param pc Saved program counter.
 * @param ra Saved return address.
 * @param write_line Output callback. Must not be NULL.
 * @param user_ctx Opaque callback context, which may be NULL.
 * @note The callback is invoked synchronously. The caller is responsible for
 *       using an output backend suitable for the current execution context.
 */
void stacktrace_dump_raw(uintptr_t sp,
                         uintptr_t pc,
                         uintptr_t ra,
                         stacktrace_write_line_t write_line,
                         void *user_ctx);

/**
 * @brief Dump a saved CPU context through the SDK log backend.
 * @param sp Saved stack pointer.
 * @param pc Saved program counter.
 * @param ra Saved return address.
 * @note May be called from a fatal exception path. It does not allocate memory.
 */
void stacktrace_dump_context(uintptr_t sp, uintptr_t pc, uintptr_t ra);

/**
 * @brief Dump the current call stack through the SDK log backend.
 * @note The function is synchronous and is not reentrant with the log backend.
 */
void stacktrace_dump_current(void);

/**
 * @brief Dump the current call stack.
 * @note This is the common convenience API for both V1 and V0 firmware.
 */
void dump_stack(void);

#ifdef __cplusplus
}
#endif

#endif /* STACKTRACE_H */
