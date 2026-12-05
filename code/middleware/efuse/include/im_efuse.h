/**
 * @file im_efuse.h
 * @brief EFUSE middleware: absolute-offset read/program and scboot support.
 *
 * The middleware owns the EFUSE clock gate, the HAL session and the write
 * timing. The VDDQ enable pin stays with the caller: it decodes/requests the
 * pin and hands the descriptor to im_efuse_open(), which passes it straight to
 * the HAL. Pass NULL to open a read-only session; writes then fail with
 * IM_ERR_NOT_READY.
 *
 * Offsets are absolute OTP byte offsets, validated against the logical segment
 * table, and a transfer must stay inside one segment. Every entry point is
 * blocking and must not be called from interrupt context. Programming is
 * one-time and irreversible.
 */
#ifndef IM_EFUSE_H
#define IM_EFUSE_H

#include <stdbool.h>
#include <stdint.h>

#include "hal_efuse.h"
#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Largest single transfer: the biggest EFUSE segment (SCBOOT / USER_KEY). */
#define IM_EFUSE_MAX_BYTES      32U

/**
 * @brief EFUSE middleware session owned by the caller.
 */
typedef struct im_efuse_handle {
    /** HAL handle filled in by im_efuse_open(). */
    hal_efuse_handle_t hal;
    /** true between im_efuse_open() and im_efuse_close(). */
    bool is_open;
    /** Internal: set when this session enabled the EFUSE clock gate itself. */
    bool gate_enabled;
    /** true when this session was opened with a VDDQ pin; writes need it. */
    bool has_vddq;
} im_efuse_handle_t;

/**
 * @brief Open one EFUSE session: enable the EFUSE clock gate, bind the HAL
 *        handle and program the write timing from the live H2CLK rate.
 * @param handle Caller-owned session; must not be NULL.
 * @param vddq VDDQ enable pin descriptor, already requested and initialized by
 *        the caller. Pass NULL for a read-only session.
 * @return IM_OK on success, otherwise an error code.
 * @note Blocking API; must not be called from interrupt context.
 */
error_code_t im_efuse_open(im_efuse_handle_t *handle,
                           const hal_efuse_gpio_t *vddq);

/**
 * @brief Close one EFUSE session and release the clock gate it enabled.
 * @param handle Session previously opened by im_efuse_open(); must not be NULL.
 * @return IM_OK on success, otherwise an error code.
 * @note The caller keeps ownership of the VDDQ pin and releases it afterwards.
 *       It is safe to call this on a session whose im_efuse_open() failed: the
 *       clock gate that open already enabled is still released here.
 */
error_code_t im_efuse_close(im_efuse_handle_t *handle);

/**
 * @brief Name of the logical segment holding one absolute OTP offset.
 * @param offset Absolute OTP byte offset.
 * @return Segment name, or NULL when the offset is outside every segment.
 */
const char *im_efuse_segment_name(uint32_t offset);

/**
 * @brief Whether the segment holding `offset` can be programmed.
 * @param offset Absolute OTP byte offset.
 * @return true when the segment exists and supports writes.
 */
bool im_efuse_offset_is_writable(uint32_t offset);

/**
 * @brief Largest transfer that still stays inside the segment at `offset`.
 * @param offset Absolute OTP byte offset.
 * @return Allowed byte count capped at IM_EFUSE_MAX_BYTES; 0 when the offset is
 *         not inside any segment.
 */
uint32_t im_efuse_offset_capacity(uint32_t offset);

/**
 * @brief Read bytes at an absolute OTP offset.
 * @param handle Open session; must not be NULL.
 * @param offset Absolute OTP byte offset.
 * @param buf_out Destination buffer; must not be NULL.
 * @param size_bytes Bytes to read, 1..IM_EFUSE_MAX_BYTES, inside one segment.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_efuse_read(im_efuse_handle_t *handle, uint32_t offset,
                           uint8_t *buf_out, uint32_t size_bytes);

/**
 * @brief Read the complete Chip ID without caller-managed EFUSE initialization.
 * @param buf_size_bytes Capacity of chip_id_out in bytes; must be at least the
 *        size of the CHIP_ID segment reported by the HAL segment table. Exactly
 *        that segment size is written.
 * @param chip_id_out Caller-owned output buffer; must not be NULL. Receives the
 *        raw bytes in increasing EFUSE address order, not a string. The buffer
 *        must remain writable during the call; its contents are valid only
 *        when this function returns IM_OK.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for a NULL buffer or
 *         insufficient capacity, IM_ERR_UNSUPPORTED when the HAL CHIP_ID
 *         segment is empty or wider than IM_EFUSE_MAX_BYTES, otherwise an
 *         initialization, read or cleanup error. A read error takes precedence
 *         over a cleanup error.
 * @note The byte count is taken from the HAL CHIP_ID segment instead of a
 *       fixed constant, so a chip with a different Chip ID width needs no
 *       change here.
 * @note This blocking API manages a read-only session, including clock and
 *       timing setup and cleanup. It never programs EFUSE or accesses a VDDQ
 *       GPIO, and only disables the clock gate if it enabled that gate itself.
 *       Must not be called from interrupt context. The caller must serialize
 *       this call with all other EFUSE accesses.
 */
error_code_t im_efuse_read_chip_id(uint32_t buf_size_bytes,
                                  uint8_t *chip_id_out);

/**
 * @brief Program bytes at an absolute OTP offset.
 *
 * A bit the caller passes as 1 turns that OTP bit on; a 0 leaves it untouched.
 * The HAL reads the range back first, skips bits that are already 1 (SPEC 3.5
 * forbids programming them again) and only sets the remaining 1 bits, so the
 * result is always `old OR new`. Programming is one-time and irreversible.
 *
 * @param handle Open session; must not be NULL.
 * @param offset Absolute OTP byte offset.
 * @param buf Bytes to program; must not be NULL.
 * @param size_bytes Byte count, 1..IM_EFUSE_MAX_BYTES, inside one writable
 *        segment.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when the segment is not
 *         programmable (or is protected), IM_ERR_NOT_READY when the session
 *         was opened without a VDDQ pin, otherwise an error code.
 */
error_code_t im_efuse_write(im_efuse_handle_t *handle, uint32_t offset,
                            const uint8_t *buf, uint32_t size_bytes);

/**
 * @brief Callback used by im_efuse_dump() to report one segment.
 * @param ctx Caller context passed to im_efuse_dump().
 * @param name Segment name, never NULL.
 * @param offset Absolute OTP byte offset the segment starts at.
 * @param data Segment bytes; valid only for the duration of the call.
 * @param size_bytes Segment size in bytes.
 */
typedef void (*im_efuse_dump_cb_t)(void *ctx, const char *name, uint32_t offset,
                                   const uint8_t *data, uint32_t size_bytes);

/**
 * @brief Read every logical segment and report each one through `emit`.
 *
 * The session this opens is read-only and takes no VDDQ pin, so the entry
 * point never touches a GPIO.
 *
 * @param emit Callback invoked once per segment; must not be NULL.
 * @param ctx Opaque context handed back to `emit`.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_efuse_dump(im_efuse_dump_cb_t emit, void *ctx);

#ifdef __cplusplus
}
#endif

#endif /* IM_EFUSE_H */
