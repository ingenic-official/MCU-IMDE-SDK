/**
 * @file im_sfc_otp.h
 * @brief Synchronous SFC OTP operations.
 * @note Call from task context after device start. Serialize start/stop and
 *       NOR/NAND init/deinit against OTP access. OTP shares the device lock
 *       with normal Flash operations.
 * @note The timeout covers lock wait, transfers, polling and cleanup. On
 *       BL25Q128G and WX25QH128D the default is 3000 ms and the maximum is INT32_MAX ms.
 * @note Keep caller-owned buffers valid until return. Keep the source unchanged
 *       and give the driver exclusive access to outputs.
 * @note BL25Q128G and WX25QH128D have three 1024-byte regions numbered 1 through 3.
 * @note Common errors are IM_ERR_INVALID_PARAM for bad arguments,
 *       IM_ERR_NOT_READY if the device or timebase is unavailable,
 *       IM_ERR_UNSUPPORTED if the chip or operation lacks an adapter,
 *       IM_ERR_INVALID_STATE in ISR context or an error state,
 *       IM_ERR_BUSY if the state prevents access, and IM_ERR_TIMEOUT if the
 *       budget expires. SFC/HAL and cleanup errors are propagated.
 */
#ifndef IM_SFC_OTP_H
#define IM_SFC_OTP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t chip_id;
    error_code_t (*read)(uint32_t device_id,
                         uint32_t region,
                         uint32_t offset,
                         uint32_t length,
                         uint8_t *buffer,
                         uint32_t timeout_ms);
    error_code_t (*program)(uint32_t device_id,
                            uint32_t region,
                            uint32_t offset,
                            uint32_t length,
                            const uint8_t *buffer,
                            uint32_t timeout_ms);
    error_code_t (*erase)(uint32_t device_id,
                          uint32_t region,
                          uint32_t timeout_ms);
    error_code_t (*is_locked)(uint32_t device_id,
                              uint32_t region,
                              bool *locked_out,
                              uint32_t timeout_ms);
    error_code_t (*lock)(uint32_t device_id,
                         uint32_t region,
                         uint32_t timeout_ms);
} im_sfc_otp_driver_t;

typedef const im_sfc_otp_driver_t *(*im_sfc_otp_registration_t)(void);

#define IM_SFC_OTP_REGISTER(name, id, ...) \
    const im_sfc_otp_driver_t *name##_register(void) \
    { \
        static const im_sfc_otp_driver_t driver = { \
            .chip_id = (id), \
            __VA_ARGS__ \
        }; \
        return driver.chip_id != 0U ? &driver : NULL; \
    }

/**
 * @brief Read bytes from an OTP region.
 * @param[in] device_id SFC device ID.
 * @param[in] region OTP region number, starting at 1.
 * @param[in] offset Byte offset within the region.
 * @param[in] length Nonzero byte count within the region.
 * @param[out] buffer Non-NULL destination with room for length bytes.
 * @param[in] timeout_ms Total timeout in ms. 0 selects the chip default.
 * @return IM_OK on success, or a common OTP error.
 * @note Use the read data only after IM_OK.
 */
error_code_t im_sfc_otp_read(uint32_t device_id,
                             uint32_t region,
                             uint32_t offset,
                             uint32_t length,
                             uint8_t *buffer,
                             uint32_t timeout_ms);

/**
 * @brief Program bytes in an OTP region.
 * @param[in] device_id SFC device ID.
 * @param[in] region OTP region number, starting at 1.
 * @param[in] offset Byte offset within the region.
 * @param[in] length Nonzero byte count within the region.
 * @param[in] buffer Non-NULL source with at least length bytes.
 * @param[in] timeout_ms Total timeout in ms. 0 selects the chip default.
 * @return IM_OK when the program commands complete, IM_ERR_READ_ONLY if locked,
 *         IM_ERR_PERMISSION_DENIED if write enable fails, or a common OTP error.
 * @note BL25Q128G and WX25QH128D program page by page. Program erased bytes;
 *       erase and readback are separate calls. A failure can leave partial data.
 */
error_code_t im_sfc_otp_program(uint32_t device_id,
                                uint32_t region,
                                uint32_t offset,
                                uint32_t length,
                                const uint8_t *buffer,
                                uint32_t timeout_ms);

/**
 * @brief Erase an entire OTP region.
 * @param[in] device_id SFC device ID.
 * @param[in] region OTP region number, starting at 1.
 * @param[in] timeout_ms Total timeout in ms. 0 selects the chip default.
 * @return IM_OK on success, IM_ERR_READ_ONLY if locked, IM_ERR_PERMISSION_DENIED
 *         if write enable fails, IM_ERR_IO on verification failure, or a common
 *         OTP error.
 * @note A timeout can leave the Flash erase in progress.
 */
error_code_t im_sfc_otp_erase(uint32_t device_id, uint32_t region, uint32_t timeout_ms);

/**
 * @brief Query the permanent lock state of an OTP region.
 * @param[in] device_id SFC device ID.
 * @param[in] region OTP region number, starting at 1.
 * @param[out] locked_out Non-NULL destination. True if the region is locked.
 * @param[in] timeout_ms Total timeout in ms. 0 selects the chip default.
 * @return IM_OK on success, or a common OTP error.
 * @note Use locked_out only after IM_OK.
 */
error_code_t im_sfc_otp_is_locked(uint32_t device_id,
                                  uint32_t region,
                                  bool *locked_out,
                                  uint32_t timeout_ms);

/**
 * @brief Permanently lock an OTP region against programming and erasure.
 * @param[in] device_id SFC device ID.
 * @param[in] region OTP region number, starting at 1.
 * @param[in] timeout_ms Total timeout in ms. 0 selects the chip default.
 * @return IM_OK if locked or already locked, IM_ERR_PERMISSION_DENIED if write
 *         enable fails, IM_ERR_IO on verification failure, or a common OTP error.
 * @note BL25Q128G and WX25QH128D lock the selected region independently.
 *       After a failure, use im_sfc_otp_is_locked() to check whether the lock took effect.
 */
error_code_t im_sfc_otp_lock(uint32_t device_id, uint32_t region, uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif

#endif /* IM_SFC_OTP_H */
