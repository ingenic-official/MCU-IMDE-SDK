/**
 * @file ipc.h
 * @brief G32S10 interrupt-driven IPC service lifecycle.
 */
#ifndef IPC_H
#define IPC_H

#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize the local G32S10 IPC endpoint.
 *
 * V0 initializes the shared rings and registers IRQ_V_HOST_NOTIFY. V1 registers
 * IRQ_CPU_V0 without waiting for the shared rings; shared-message APIs become
 * available after V0 initializes them. The mailbox is owned by shared-message
 * IPC after this function succeeds.
 *
 * @return IM_OK on success, otherwise an initialization error.
 * @note Call explicitly after the platform interrupt framework is available.
 *       Repeated successful calls are harmless.
 */
error_code_t ipc_init(void);

/**
 * @brief Get the latest non-normal IPC dispatch result captured by the ISR.
 *
 * @return The latest dispatch error, or IM_OK when none has been recorded
 *         since IPC initialization.
 * @note IM_ERR_NOT_READY is not recorded because an empty ring is benign.
 *       The value is diagnostic state and remains until a later dispatch error.
 */
error_code_t ipc_get_last_dispatch_error(void);

#ifdef __cplusplus
}
#endif

#endif /* IPC_H */
