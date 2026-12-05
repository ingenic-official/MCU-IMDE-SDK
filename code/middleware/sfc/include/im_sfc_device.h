/**
 * @file im_sfc_device.h
 * @brief SFC device registration, startup and lookup layer.
 *
 * The board describes the Flash attached to the SFC controller and registers
 * it here. The device layer owns the NOR/NAND and MTD objects, applies the
 * board timing, starts the stack and publishes the ready objects to the file
 * system, the raw log backend and the shell.
 */
#ifndef IM_SFC_DEVICE_H
#define IM_SFC_DEVICE_H

#include <stdint.h>

#include "im_config.h"
#include "im_error.h"
#include "im_mtd.h"
#include "im_sfc.h"

#if defined(CONFIG_MIDDLEWARE_SFC_NOR)
#include "im_sfc_nor.h"
#elif defined(CONFIG_MIDDLEWARE_SFC_NAND)
#include "im_sfc_nand.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Device ID used by the single SFC controller on G32S10. */
#define IM_SFC_DEVICE_ID_DEFAULT (0U)

/** @brief Board-provided SFC device description. */
typedef struct {
    im_sfc_board_config_t board; /**< Sampling delays and inactive pin levels. */
    uint32_t clock_rate_hz;      /**< Working SFC clock; 0 keeps the NOR/NAND default. */
    uint32_t param_offset;       /**< Burner parameter-block offset; 0 keeps the Kconfig default. */
} im_sfc_device_config_t;

/**
 * @brief Fill an SFC device configuration with SDK defaults.
 * @param config_out Configuration to fill; must not be NULL.
 * @return IM_OK, or IM_ERR_INVALID_PARAM when config_out is NULL.
 */
error_code_t im_sfc_device_config_default(im_sfc_device_config_t *config_out);

/**
 * @brief Copy the configuration of a registered SFC device.
 * @param device_id Device ID; use IM_SFC_DEVICE_ID_DEFAULT on G32S10.
 * @param config_out Destination for the board-provided configuration.
 * @return IM_OK, IM_ERR_INVALID_PARAM when config_out is NULL,
 *         IM_ERR_NO_DEVICE for an invalid ID, or IM_ERR_NOT_FOUND when the
 *         device has not been registered.
 * @note This only queries the registered description; it does not start the
 *       device or touch the SFC controller.
 */
error_code_t im_sfc_device_config_get(uint32_t device_id,
                                      im_sfc_device_config_t *config_out);

/**
 * @brief Register one board SFC device without starting it.
 * @param device_id Device ID; use IM_SFC_DEVICE_ID_DEFAULT on G32S10.
 * @param config Board description copied into the device layer.
 * @return IM_OK, IM_ERR_INVALID_PARAM, IM_ERR_NO_DEVICE for an invalid ID,
 *         or IM_ERR_ALREADY_REGISTERED when the slot is already used.
 */
error_code_t im_sfc_device_register(uint32_t device_id,
                                    const im_sfc_device_config_t *config);

/**
 * @brief Start one registered SFC device.
 * @param device_id Device ID; use IM_SFC_DEVICE_ID_DEFAULT on G32S10.
 * @return IM_OK when already ready or started successfully; IM_ERR_NOT_FOUND
 *         when the device is not registered, or the first middleware error.
 * @note Builds the Common SFC, NOR/NAND and MTD objects held by the device
 *       layer. Repeated calls on a ready device are idempotent. A device that
 *       failed to start is cleaned up and retried on the next call.
 */
error_code_t im_sfc_device_start(uint32_t device_id);

/**
 * @brief Stop one SFC device and release its NOR/NAND and MTD objects.
 * @param device_id Device ID; use IM_SFC_DEVICE_ID_DEFAULT on G32S10.
 * @return IM_OK when stopped or already stopped; IM_ERR_NOT_FOUND when the
 *         device is not registered; otherwise the first deinitialization error.
 * @note A stopped device stays registered and can be started again. The
 *       board description, including its timing, is reused on the next start.
 */
error_code_t im_sfc_device_stop(uint32_t device_id);

#if defined(CONFIG_MIDDLEWARE_SFC_NOR)
/**
 * @brief Return the ready NOR object.
 * @param device_id Device ID; use IM_SFC_DEVICE_ID_DEFAULT on G32S10.
 * @return The device-owned NOR object, or NULL when the device is not ready.
 * @note The caller must not use the pointer concurrently with
 *       im_sfc_device_stop() or im_sfc_device_start().
 */
im_sfc_nor_t *im_sfc_device_nor_get(uint32_t device_id);
#elif defined(CONFIG_MIDDLEWARE_SFC_NAND)
/**
 * @brief Return the ready NAND object.
 * @param device_id Device ID; use IM_SFC_DEVICE_ID_DEFAULT on G32S10.
 * @return The device-owned NAND object, or NULL when the device is not ready.
 * @note The caller must not use the pointer concurrently with
 *       im_sfc_device_stop() or im_sfc_device_start().
 */
im_sfc_nand_t *im_sfc_device_nand_get(uint32_t device_id);
#endif

/**
 * @brief Return the ready MTD object.
 * @param device_id Device ID; use IM_SFC_DEVICE_ID_DEFAULT on G32S10.
 * @return The device-owned MTD object, or NULL when the device is not ready.
 * @note The caller must not use the pointer concurrently with
 *       im_sfc_device_stop() or im_sfc_device_start().
 */
im_mtd_t *im_sfc_device_mtd_get(uint32_t device_id);

#ifdef __cplusplus
}
#endif

#endif /* IM_SFC_DEVICE_H */
