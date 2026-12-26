/**
 * @file hal_v0_boot.h
 * @brief HAL interface used by V1 to load and release the V0 core.
 */
#ifndef HAL_V0_BOOT_H
#define HAL_V0_BOOT_H

#include <stdbool.h>
#include <stdint.h>

#include "hal_ipc_regs.h"
#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** V0 boot marker magic written by the default V0 firmware entry. */
#define HAL_V0_BOOT_MARKER_MAGIC HAL_IPC_REGS_MARKER_MAGIC

/**
 * @brief Snapshot of the V0 boot marker shared through the image mailbox.
 *
 * The marker is written by the default V0 firmware after its payload entry has
 * been reached. The address is taken from the embedded V0 image header. Its
 * cacheability is selected by the V0 image mode and PMA configuration.
 */
typedef struct {
    uintptr_t marker_addr; /**< V0 marker base address from the image header. */
    uint32_t magic;        /**< Marker magic, expected HAL_V0_BOOT_MARKER_MAGIC. */
    uint32_t state;        /**< Boot marker state written by V0 during startup. */
    uint32_t heartbeat;    /**< Incrementing liveness counter written by V0. */
} hal_v0_boot_status_t;

/**
 * @brief Start the embedded V0 image, or reuse V0 after a deep wake.
 *
 * This API is intended for V1 boot or lifecycle-control code. During a normal
 * cold boot it copies the linked V0 image to the address described by the
 * image header, clears the shared boot marker, and releases V0 from reset.
 * After release, V1 polls the marker until V0 reaches its payload entry point.
 * When CONFIG_DRIVER_PM is enabled and AON_FLAG reports DEEP_SLEEP or
 * HIBERNATE, the retained wake reason identifies the already-running V0
 * instance and the function skips reset, image copy, marker access, and
 * release. The status output is zeroed because no cold-boot marker is read.
 * It can block for up to @p timeout_ms and must not be called from ISR context.
 * The function is not reentrant; callers must serialize V0 boot operations.
 *
 * @param timeout_ms Wait timeout in milliseconds. Use 0 to skip marker polling.
 * @param[out] status_out Optional boot-marker snapshot. NULL is allowed.
 * @return IM_OK on successful release and, when applicable, marker observation.
 * @retval IM_ERR_INVALID_PARAM Invalid image header or mailbox range.
 * @retval IM_ERR_TIMEOUT V0 did not report boot completion before timeout.
 */
error_code_t hal_v0_boot_start_embedded(uint32_t timeout_ms, hal_v0_boot_status_t *status_out);

/**
 * @brief Bring up V0 for the current V1 boot lifecycle.
 *
 * On a first start, calibrate ROSC2 when the CPM driver is available, load
 * and release the embedded V0 image, wait for its boot marker, and report the
 * result. On a retained restart, reuse the already-running V0 and do not
 * reload the image or repeat board-level clock calibration.
 *
 * Unlike hal_v0_boot_start_embedded(), this function owns the normal V1 cold
 * boot policy. Use the lower-level function only when a caller explicitly
 * needs to reset and reload V0.
 *
 * @return IM_OK when V0 was started or was already running, otherwise the
 *         boot error.
 */
error_code_t hal_v0_boot_up(void);

/**
 * @brief Read the current V0 boot marker without changing V0 state.
 *
 * This API is intended for V1 status polling after a V0 image with a valid
 * shared boot marker has been linked. It invalidates the V1 marker cache range
 * before reading, is not reentrant with concurrent boot-marker writers on V1,
 * and should not be called from ISR context.
 *
 * @param[out] status_out Marker snapshot output. Must not be NULL.
 * @return IM_OK on success.
 * @retval IM_ERR_INVALID_PARAM status_out is NULL, the embedded image header is
 *         invalid, or the mailbox address is not valid.
 */
error_code_t hal_v0_boot_get_status(hal_v0_boot_status_t *status_out);

/**
 * @brief Stop V0 by holding soft reset after V0 reports sleep.
 * @return IM_OK on success, IM_ERR_BUSY when V0 is not sleeping, otherwise an
 *         error code.
 */
error_code_t hal_v0_boot_stop(void);

#ifdef __cplusplus
}
#endif

#endif /* HAL_V0_BOOT_H */
