/**
 * @file mcu_example.h
 * @brief V0/V1 IPC echo stress example.
 *
 * See mcu_example.md for build integration and startup requirements.
 */
#ifndef MCU_EXAMPLE_H
#define MCU_EXAMPLE_H

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Run the V1 IPC echo stress test continuously.
 *
 * Each loop performs two echo exchanges and validates the returned payloads.
 * Loop, pass, transmit error, receive timeout and verification error counts
 * are printed every 1000 loops during normal operation. Failed loops also
 * trigger a report when at least one second has elapsed since the last report.
 *
 * @note V1 only. Call from task or main context after the platform interrupt
 *       framework and timebase are available. The SDK must have booted the
 *       matching V0 firmware with mcu_example_v0_init() completed.
 * @note Runs indefinitely in the calling context without creating a task.
 *       Returns if initialization fails or another instance is already running.
 *       Only one active caller is supported. Do not call from interrupt context.
 */
void mcu_example_start(void);

/**
 * @brief Register the V0 echo handlers and initialize the local IPC endpoint.
 *
 * Incoming test messages are echoed by the registered interrupt handlers.
 * This function returns after initialization without entering a test loop.
 *
 * @return IM_OK on success, otherwise a handler registration or IPC
 *         initialization error.
 * @note V0 only. Call from task or main context after the platform interrupt
 *       framework is available. Do not call from interrupt context.
 *       Repeated successful calls are harmless; calls must be serialized.
 */
error_code_t mcu_example_v0_init(void);

#ifdef __cplusplus
}
#endif

#endif /* MCU_EXAMPLE_H */
