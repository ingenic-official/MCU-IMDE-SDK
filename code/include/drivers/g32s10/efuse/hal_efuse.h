/**
 * @file hal_efuse.h
 * @brief HAL APIs for G32S10 EFUSE segment access and timing setup.
 */
#ifndef HAL_EFUSE_H
#define HAL_EFUSE_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"
#include "im_config.h"
#include "ll_efuse.h"
#include "ll_gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Default switch for optional EFUSE debug helper APIs. */
#ifndef CONFIG_EFUSE_ENABLE_DEBUG_HELPERS
#define CONFIG_EFUSE_ENABLE_DEBUG_HELPERS   (0U)
#endif

/**
 * @brief Logical EFUSE segments supported by the HAL API.
 */
typedef enum hal_efuse_segment_id {
    HAL_EFUSE_SEGMENT_CHIP_ID = 0,
    HAL_EFUSE_SEGMENT_PROT,
    HAL_EFUSE_SEGMENT_SPECIAL,
    HAL_EFUSE_SEGMENT_PROT_BK,
    HAL_EFUSE_SEGMENT_RETENT,
    HAL_EFUSE_SEGMENT_SCBOOT,
    HAL_EFUSE_SEGMENT_OS_KEY,
    HAL_EFUSE_SEGMENT_USER_KEY,
    HAL_EFUSE_SEGMENT_SCBOOT_BK,
    HAL_EFUSE_SEGMENT_PSRAM_INIT_PROT,
    HAL_EFUSE_SEGMENT_PSRAM_TYPE,
    HAL_EFUSE_SEGMENT_PSRAM_CFG_REG,
    HAL_EFUSE_SEGMENT_PSRAM_TPU,
    HAL_EFUSE_SEGMENT_PSRAM_TRST,
    HAL_EFUSE_SEGMENT_PSRAM_TCEM,
    HAL_EFUSE_SEGMENT_PSRAM_THS_INIT,
    HAL_EFUSE_SEGMENT_PSRAM_TDPD_INIT,
    HAL_EFUSE_SEGMENT_PSRAM_THS,
    HAL_EFUSE_SEGMENT_PSRAM_TXPHS,
    HAL_EFUSE_SEGMENT_PSRAM_TXHS,
    HAL_EFUSE_SEGMENT_PSRAM_TDPD,
    HAL_EFUSE_SEGMENT_PSRAM_TXPDPD,
    HAL_EFUSE_SEGMENT_PSRAM_TXDPD,
    HAL_EFUSE_SEGMENT_PSRAM_COMMAND_TIMING,
    HAL_EFUSE_SEGMENT_PSRAM_RW_LATENCY,
    HAL_EFUSE_SEGMENT_PSRAM_MR_INIT,
    HAL_EFUSE_SEGMENT_PSRAM_CSN_DUMMY,
    HAL_EFUSE_SEGMENT_PSRAM_TCQLZ,
    HAL_EFUSE_SEGMENT_PSRAM_MEMORY_SPECIAL,
    HAL_EFUSE_SEGMENT_PSRAM_TRP,
    HAL_EFUSE_SEGMENT_PSRAM_RWDS_CTRL,
    HAL_EFUSE_SEGMENT_PSRAM_TRWR,
    HAL_EFUSE_SEGMENT_PSRAM_RESERVED0,
    HAL_EFUSE_SEGMENT_PSRAM_RESERVED1,
    HAL_EFUSE_SEGMENT_PSRAM_RESERVED2,
    HAL_EFUSE_SEGMENT_RESERVED,
    HAL_EFUSE_SEGMENT_SPECIAL_BK,
    HAL_EFUSE_SEGMENT_OSC_TRIM,
    HAL_EFUSE_SEGMENT_ID_COUNT,
} hal_efuse_segment_id_t;

/** @brief Register block that holds the protection bit of one EFUSE segment. */
typedef enum hal_efuse_protect_source {
    /** Segment has no protection bit. */
    HAL_EFUSE_PROTECT_NONE = 0,
    /** Protection bit lives in the STATE register. */
    HAL_EFUSE_PROTECT_STATE,
    /** Protection bit lives in the PSRAM_STATE register. */
    HAL_EFUSE_PROTECT_PSRAM_STATE,
} hal_efuse_protect_source_t;

/** @brief Geometry and attributes of one logical EFUSE segment. */
typedef struct hal_efuse_segment_info {
    /** Printable segment name, never NULL. */
    const char *name;
    /** Byte offset of the segment inside the EFUSE byte address space. */
    uint32_t start_byte;
    /** Segment length in bytes; never zero for a valid segment. */
    uint32_t size_bytes;
    /** Register block holding this segment's protection bit, if any. */
    hal_efuse_protect_source_t protect_source;
    /** Protection bit mask inside `protect_source`; 0 when there is no bit. */
    uint32_t protect_bit;
    /** true when the HAL wraps accesses to this segment in the SPEEN key. */
    bool requires_special_access;
    /**
     * true when the HAL considers this segment programmable. This is a
     * hardware capability, not a recommendation: it says nothing about whether
     * programming a given part is safe or intended.
     */
    bool is_write_supported;
} hal_efuse_segment_info_t;

/**
 * @brief GPIO location used to switch EFUSE VDDQ power during write operations.
 */
typedef struct hal_efuse_gpio {
    /** GPIO port base pointer driving the EFUSE VDDQ enable signal. */
    gpio_regs_t *gpiox;
    /** Single-pin GPIO mask for the EFUSE VDDQ enable signal. */
    uint32_t pin_mask;
} hal_efuse_gpio_t;

/**
 * @brief EFUSE HAL runtime handle owned by the caller.
 */
typedef struct hal_efuse_handle {
    /** EFUSE register block instance operated by this handle. */
    efuse_regs_t *efusex;
    /** GPIO configuration used to switch EFUSE VDDQ during programming. */
    hal_efuse_gpio_t gpio_power;
    /** true after hal_efuse_handle_init() succeeds. */
    bool is_initialized;
    /** true after hal_efuse_set_timing() succeeds. */
    bool is_timing_ready;
} hal_efuse_handle_t;

/**
 * @brief Check whether one logical EFUSE segment ID is supported.
 * @param seg_id Logical segment identifier.
 * @return true when valid, otherwise false.
 * @note This pure query can be called from interrupt context.
 */
bool hal_efuse_segment_is_valid(hal_efuse_segment_id_t seg_id);

/**
 * @brief Get the printable name for one logical EFUSE segment.
 * @param seg_id Logical segment identifier.
 * @return Segment name when valid, otherwise `"UNKNOWN"`.
 * @note This pure query can be called from interrupt context.
 */
const char *hal_efuse_get_segment_name(hal_efuse_segment_id_t seg_id);

/**
 * @brief Look up the read-only attributes of one logical EFUSE segment.
 * @param seg_id Logical segment identifier.
 * @return Pointer to the segment record, or NULL when `seg_id` is invalid.
 *         The record is HAL-owned and stays valid for the lifetime of the
 *         program; callers must not modify it.
 * @note This pure query can be called from interrupt context. A caller that
 *       wants a whole segment passes `size_bytes` to hal_efuse_read_segment()
 *       / hal_efuse_write_segment() as `len_bytes`.
 */
const hal_efuse_segment_info_t *hal_efuse_get_segment_info(hal_efuse_segment_id_t seg_id);

/**
 * @brief Query whether one logical EFUSE segment is write-protected.
 * @param handle EFUSE HAL handle. It must already be initialized and timing-ready.
 * @param seg_id Logical segment identifier.
 * @param is_protected Output flag set to true when the segment's protection bit
 *        is asserted, otherwise false; must not be NULL.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when the handle output pointer
 *         or segment ID is invalid, IM_ERR_NOT_READY when the handle is not
 *         ready, otherwise an error code.
 * @note The protection bit is read from STATE or PSRAM_STATE according to the
 *       segment metadata. Segments without a protection bit report false. This
 *       blocking API must not be called from interrupt context.
 */
error_code_t hal_efuse_segment_is_protected(const hal_efuse_handle_t *handle,
                                            hal_efuse_segment_id_t seg_id,
                                            bool *is_protected);

/**
 * @brief Get the EFUSE instance this HAL drives.
 *
 * Callers that have to name an instance (hal_efuse_handle_init()) use this
 * instead of including the LL register header for the base address macro.
 *
 * @return The chip's single EFUSE register block; never NULL.
 */
efuse_regs_t *hal_efuse_get_instance(void);

/**
 * @brief Initialize one EFUSE HAL handle with the VDDQ GPIO configuration.
 * @param handle EFUSE HAL handle to initialize; must not be NULL.
 * @param efusex EFUSE register block instance; must not be NULL.
 * @param gpio_power GPIO used to enable EFUSE VDDQ during programming; must
 *        describe a valid single pin. Pass NULL for a read-only handle: reads
 *        need no VDDQ, and write APIs then fail with IM_ERR_NOT_READY.
 * @return IM_OK on success, IM_ERR_BUSY if the handle is already initialized,
 *         otherwise an error code.
 * @note This API only prepares the software handle. Call hal_efuse_set_timing()
 *       before read/write operations. This blocking API must not be called
 *       from interrupt context.
 */
error_code_t hal_efuse_handle_init(hal_efuse_handle_t *handle,
                                   efuse_regs_t *efusex,
                                   const hal_efuse_gpio_t *gpio_power);

/**
 * @brief Deinitialize one EFUSE HAL handle and reset its software state.
 * @param handle EFUSE HAL handle to deinitialize; must not be NULL.
 * @return IM_OK on success, otherwise an error code.
 * @note When the handle is initialized, this API first drives the configured
 *       VDDQ GPIO low, then clears the software handle. A handle initialized
 *       without a VDDQ pin skips that step. It does not access EFUSE registers.
 *       This blocking API must not be called from interrupt context.
 */
error_code_t hal_efuse_handle_deinit(hal_efuse_handle_t *handle);

/**
 * @brief Dump all named EFUSE registers with INFO log level.
 * @param handle EFUSE HAL handle. It must already be initialized and timing-ready.
 * @return IM_OK on success, otherwise an error code.
 * @note The EFUSE register block must be accessible before this function reads it.
 * @note Write-only hardware registers are skipped by this diagnostic dump.
 * @note This blocking diagnostic API must not be called from interrupt context.
 */
error_code_t hal_efuse_regs_dump(const hal_efuse_handle_t *handle);

/**
 * @brief Read bytes through the fixed EFUSE AHB mapped window.
 * @param start_byte EFUSE byte offset corresponding to the mapped window.
 *        The supported range is `0x00..0xff`.
 * @param buf_out Output buffer receiving the mapped bytes; must not be NULL.
 * @param len_bytes Number of bytes to read. The requested range must stay
 *        inside the mapped window and must not be zero.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when the buffer or range is
 *         invalid.
 * @note The caller must ensure that the EFUSE clock is enabled before calling
 *       this API. The mapped window is hardware-specific and reads outside
 *       it may stall the bus. This blocking API must not be called from
 *       interrupt context.
 * @note The window has its own base, EFUSE_MAPPED_IOBASE (0x13540200); it is
 *       not EFUSE_IOBASE + 0x200, the register block at 0x134A0000 is a
 *       different region.
 */
error_code_t hal_efuse_segment_mapped_read(uint32_t start_byte,
                                           uint8_t *buf_out,
                                           uint32_t len_bytes);

/**
 * @brief Read bytes from the beginning of one EFUSE segment.
 * @param handle EFUSE HAL handle. It must already be initialized and timing-ready.
 * @param seg_id Logical segment identifier.
 * @param buf_out Output buffer receiving the segment data. Caller allocates it;
 *        it is only modified during this call and must not be NULL.
 * @param len_bytes Number of bytes to read. Must be in the range `1..seg_size`.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when the selected USER_KEY or
 *         OS_KEY has read protection enabled, otherwise an error code.
 * @note This blocking API waits for EFUSE hardware completion and must not be
 *       called from interrupt context.
 */
error_code_t hal_efuse_read_segment(const hal_efuse_handle_t *handle,
                                    hal_efuse_segment_id_t seg_id,
                                    uint8_t *buf_out,
                                    uint32_t len_bytes);

/**
 * @brief Read bytes from the beginning of one EFUSE segment.
 * @param handle EFUSE HAL handle. It must already be initialized and timing-ready.
 * @param seg_id Logical segment identifier.
 * @param buf_out Output buffer receiving the segment data. Caller allocates it;
 *        it is only modified during this call and must not be NULL.
 * @param len_bytes Number of bytes to read. Must be in the range `1..seg_size`.
 * @param use_backup true to access the backup/REDN EFUSE path, false to use
 *        the normal EFUSE path.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when the selected USER_KEY or
 *         OS_KEY has read protection enabled, otherwise an error code.
 * @note This blocking API waits for EFUSE hardware completion and must not be
 *       called from interrupt context.
 */
error_code_t hal_efuse_read_segment_ex(const hal_efuse_handle_t *handle,
                                       hal_efuse_segment_id_t seg_id,
                                       uint8_t *buf_out,
                                       uint32_t len_bytes,
                                       bool use_backup);

/**
 * @brief Read a byte range from one EFUSE segment.
 * @param handle EFUSE HAL handle. It must already be initialized and timing-ready.
 * @param seg_id Logical segment identifier.
 * @param start_byte Start offset in bytes from the beginning of the segment.
 *        Must be less than the segment size when `size_bytes` is nonzero;
 *        `start_byte == seg_size` is allowed only for a zero-length read.
 * @param size_bytes Number of bytes to read. Zero is allowed. The requested
 *        range must not exceed the segment size.
 * @param buf_out Output buffer receiving the requested bytes. Caller allocates it;
 *        it is only modified during this call. NULL is allowed only when
 *        `size_bytes` is zero.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when the range is outside
 *         the segment, IM_ERR_UNSUPPORTED when the selected USER_KEY or
 *         OS_KEY has read protection enabled, otherwise an error code.
 * @note This blocking API waits for EFUSE hardware completion and must not be
 *       called from interrupt context.
 */
error_code_t hal_efuse_read(const hal_efuse_handle_t *handle,
                            hal_efuse_segment_id_t seg_id,
                            uint32_t start_byte,
                            uint32_t size_bytes,
                            uint8_t *buf_out);

/**
 * @brief Read a byte range from one EFUSE segment.
 * @param handle EFUSE HAL handle. It must already be initialized and timing-ready.
 * @param seg_id Logical segment identifier.
 * @param start_byte Start offset in bytes from the beginning of the segment.
 * @param size_bytes Number of bytes to read. Zero is allowed.
 * @param buf_out Output buffer receiving the requested bytes. NULL is allowed
 *        only when `size_bytes` is zero.
 * @param use_backup true to access the backup/REDN EFUSE path, false to use
 *        the normal EFUSE path.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when the selected USER_KEY or
 *         OS_KEY has read protection enabled, otherwise an error code.
 * @note This blocking API waits for EFUSE hardware completion and must not be
 *       called from interrupt context.
 */
error_code_t hal_efuse_read_ex(const hal_efuse_handle_t *handle,
                               hal_efuse_segment_id_t seg_id,
                               uint32_t start_byte,
                               uint32_t size_bytes,
                               uint8_t *buf_out,
                               bool use_backup);

/**
 * @brief Program bytes starting at the beginning of one EFUSE segment.
 * @param handle EFUSE HAL handle. It must already be initialized and timing-ready.
 * @param seg_id Logical segment identifier.
 * @param buf Input buffer containing the bytes to program; must not be NULL.
 * @param len_bytes Number of bytes to write. Must be in the range `1..seg_size`.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when the segment cannot be written,
 *         otherwise an error code.
 * @note This API reads the requested segment range first. Bits that are already
 *       1 are not programmed again; bits that are still 0 follow the
 *       corresponding input bit. Verification expects the final range to equal
 *       old contents OR input contents. EFUSE programming is irreversible.
 * @note This blocking API waits for EFUSE hardware completion and must not be
 *       called from interrupt context.
 */
error_code_t hal_efuse_write_segment(const hal_efuse_handle_t *handle,
                                     hal_efuse_segment_id_t seg_id,
                                     const uint8_t *buf,
                                     uint32_t len_bytes);

/**
 * @brief Program bytes starting at the beginning of one EFUSE segment.
 * @param handle EFUSE HAL handle. It must already be initialized and timing-ready.
 * @param seg_id Logical segment identifier.
 * @param buf Input buffer containing the bytes to program; must not be NULL.
 * @param len_bytes Number of bytes to write. Must be in the range `1..seg_size`.
 * @param use_backup true to access the backup/REDN EFUSE path, false to use
 *        the normal EFUSE path.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when the segment cannot be written,
 *         otherwise an error code.
 * @note This API reads the requested segment range first. Bits that are already
 *       1 are not programmed again; bits that are still 0 follow the
 *       corresponding input bit. Verification expects the final range to equal
 *       old contents OR input contents. EFUSE programming is irreversible.
 * @note This blocking API waits for EFUSE hardware completion and must not be
 *       called from interrupt context.
 */
error_code_t hal_efuse_write_segment_ex(const hal_efuse_handle_t *handle,
                                        hal_efuse_segment_id_t seg_id,
                                        const uint8_t *buf,
                                        uint32_t len_bytes,
                                        bool use_backup);

/**
 * @brief Program a byte range within one EFUSE segment.
 * @param handle EFUSE HAL handle. It must already be initialized and timing-ready.
 * @param seg_id Logical segment identifier.
 * @param buf Input buffer containing the replacement bytes. It must not be
 *        NULL when `size_bytes` is nonzero.
 * @param start_byte Start offset in bytes from the beginning of the segment.
 *        Must be less than the segment size when `size_bytes` is nonzero;
 *        `start_byte == seg_size` is allowed only for a zero-length write.
 * @param size_bytes Number of bytes to write. Zero is allowed. The requested
 *        range must not exceed the segment size.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when the range is outside
 *         the segment, IM_ERR_UNSUPPORTED when the segment cannot be written,
 *         otherwise an error code.
 * @note This API reads the whole segment first. For each bit in the requested
 *       byte range, bits that are already 1 are not programmed again; bits that
 *       are still 0 follow the corresponding input bit. Verification expects
 *       the final range to equal old contents OR input contents. EFUSE
 *       programming is irreversible. When `size_bytes` is zero, this API
 *       returns IM_OK without accessing or programming EFUSE hardware.
 * @note This blocking API waits for EFUSE hardware completion and must not be
 *       called from interrupt context.
 */
error_code_t hal_efuse_write(const hal_efuse_handle_t *handle,
                             hal_efuse_segment_id_t seg_id,
                             const uint8_t *buf,
                             uint32_t start_byte,
                             uint32_t size_bytes);

/**
 * @brief Program a byte range within one EFUSE segment.
 * @param handle EFUSE HAL handle. It must already be initialized and timing-ready.
 * @param seg_id Logical segment identifier.
 * @param buf Input buffer containing the replacement bytes. It must not be
 *        NULL when `size_bytes` is nonzero.
 * @param start_byte Start offset in bytes from the beginning of the segment.
 * @param size_bytes Number of bytes to write. Zero is allowed.
 * @param use_backup true to access the backup/REDN EFUSE path, false to use
 *        the normal EFUSE path.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when the range is outside
 *         the segment, IM_ERR_UNSUPPORTED when the segment cannot be written,
 *         otherwise an error code.
 * @note This API reads the whole segment first. For each bit in the requested
 *       byte range, bits that are already 1 are not programmed again; bits that
 *       are still 0 follow the corresponding input bit. Verification expects
 *       the final range to equal old contents OR input contents. EFUSE
 *       programming is irreversible. When `size_bytes` is zero, this API
 *       returns IM_OK without accessing or programming EFUSE hardware.
 * @note This blocking API waits for EFUSE hardware completion and must not be
 *       called from interrupt context.
 */
error_code_t hal_efuse_write_ex(const hal_efuse_handle_t *handle,
                                hal_efuse_segment_id_t seg_id,
                                const uint8_t *buf,
                                uint32_t start_byte,
                                uint32_t size_bytes,
                                bool use_backup);

/**
 * @brief Configure EFUSE timing registers for the current clock rate.
 * @param handle EFUSE HAL handle.
 * @param rate_hz Input clock rate in Hz used by the EFUSE controller.
 * @return IM_OK on success, otherwise an error code.
 * @note This API configures EFUSE timing registers and must not be called from
 *       interrupt context.
 */
error_code_t hal_efuse_set_timing(hal_efuse_handle_t *handle, uint32_t rate_hz);

#ifdef __cplusplus
}
#endif

#endif /* HAL_EFUSE_H */
