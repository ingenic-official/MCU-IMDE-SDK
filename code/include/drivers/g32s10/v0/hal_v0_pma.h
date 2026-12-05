/**
 * @file hal_v0_pma.h
 * @brief HAL interface for V0 PMA (Physical Memory Attribute) management.
 *
 * V1-side only. V0 PMA registers are read-only from the small core.
 * Configuration APIs are not ISR-safe or internally locked; call them during
 * boot/setup, or only while the affected memory ranges are idle.
 */
#ifndef HAL_V0_PMA_H
#define HAL_V0_PMA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Number of available PMA regions. */
#define HAL_V0_PMA_REGION_COUNT  8U

/** PMA address matching granularity in bytes. */
#define HAL_V0_PMA_MIN_REGION_SIZE_BYTES  4096U

/**
 * @brief Full TOR PMA region configuration.
 */
typedef struct {
    uint32_t index;      /**< PMA region index. */
    uintptr_t end;       /**< Exclusive end address matched as TOR boundary. */
    bool readable;       /**< Enable read access. */
    bool writable;       /**< Enable write access. */
    bool executable;     /**< Enable instruction fetch. */
    bool cached;         /**< Enable data caching. */
} hal_v0_pma_region_config_t;

/**
 * @brief Full NAPOT PMA region configuration.
 */
typedef struct {
    uint32_t index;      /**< PMA region index. */
    uintptr_t start;     /**< Naturally aligned start address. */
    size_t size_bytes;   /**< Power-of-two size in bytes, at least 4096 bytes. */
    bool readable;       /**< Enable read access. */
    bool writable;       /**< Enable write access. */
    bool executable;     /**< Enable instruction fetch. */
    bool cached;         /**< Enable data caching. */
} hal_v0_pma_napot_config_t;

/**
 * @brief Clear all PMA regions to the disabled state.
 * @return IM_OK on success, otherwise an error code.
 * @note See file-level context restrictions for PMA configuration APIs.
 */
error_code_t hal_v0_pma_init(void);

/**
 * @brief Configure one TOR PMA region with full attribute control.
 *
 * @param config Region configuration. Must not be NULL.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when @p config is NULL or
 *         contains an invalid region index, otherwise an error code.
 * @note See file-level context restrictions for PMA configuration APIs.
 */
error_code_t hal_v0_pma_set_region_full(const hal_v0_pma_region_config_t *config);

/**
 * @brief Configure one TOR PMA region with RWX access and optional caching.
 *
 * This is the common case: region covers addresses below @p end with
 * read+write+execute permission and the given cacheability.
 *
 * @param index  PMA region index (0 .. HAL_V0_PMA_REGION_COUNT-1).
 * @param end    Exclusive end address matched as TOR boundary.
 * @param cached True to enable data caching, false for uncached.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for an invalid index,
 *         otherwise an error code.
 * @note See file-level context restrictions for PMA configuration APIs.
 */
error_code_t hal_v0_pma_set_region(uint32_t index, uintptr_t end, bool cached);

/**
 * @brief Configure one NAPOT PMA region with full attribute control.
 *
 * @param config NAPOT region configuration. Must not be NULL.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when @p config is NULL or
 *         contains an invalid region index, size, or alignment, otherwise an
 *         error code.
 * @note @p config->start and @p config->size_bytes must describe a naturally
 *       aligned power-of-two region of at least 4096 bytes; see file-level
 *       context restrictions.
 */
error_code_t hal_v0_pma_set_region_napot_full(const hal_v0_pma_napot_config_t *config);

/**
 * @brief Configure one NAPOT PMA region with RWX access and optional caching.
 *
 * @param index      PMA region index (0 .. HAL_V0_PMA_REGION_COUNT-1).
 * @param start      Naturally aligned start address.
 * @param size_bytes Region size in bytes, power-of-two and at least 4096 bytes.
 * @param cached     True to enable data caching, false for uncached.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for an invalid index, size,
 *         or alignment, otherwise an error code.
 * @note @p start and @p size_bytes must describe a naturally aligned
 *       power-of-two region of at least 4096 bytes; see file-level
 *       context restrictions.
 */
error_code_t hal_v0_pma_set_region_napot(uint32_t index,
                                         uintptr_t start,
                                         size_t size_bytes,
                                         bool cached);

/**
 * @brief Disable one PMA region by clearing its address and config registers.
 * @param index PMA region index (0 .. HAL_V0_PMA_REGION_COUNT-1).
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for an invalid index,
 *         otherwise an error code.
 * @note Ensure the covered range is idle; see file-level context restrictions.
 */
error_code_t hal_v0_pma_clear_region(uint32_t index);

/**
 * @brief Query a TOR PMA region's configured end address and cache attribute.
 *
 * The function decodes the TOR address encoding back to the original end
 * address. Only the cache attribute is returned.
 *
 * @param index PMA region index.
 * @param[out] end_out Exclusive end address on success, NULL allowed.
 * @param[out] cached_out True when caching is enabled, NULL allowed.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for an invalid index,
 *         otherwise an error code.
 * @note Non-blocking query. Serialize with PMA updates when consistency matters.
 */
error_code_t hal_v0_pma_get_region(uint32_t index, uintptr_t *end_out, bool *cached_out);

#ifdef __cplusplus
}
#endif

#endif /* HAL_V0_PMA_H */
