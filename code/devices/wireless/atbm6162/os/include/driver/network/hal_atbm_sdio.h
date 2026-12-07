/**
 * @file hal_atbm_sdio.h
 * @brief ATBM SDIO diagnostic header — stub for Phase 3.
 *
 * The full diagnostic implementation requires the SDIO host driver
 * and will be enabled in Phase 7 (BSP integration).
 */
#ifndef HAL_ATBM_SDIO_H
#define HAL_ATBM_SDIO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct hal_atbm_sdio_result {
    uint32_t requested_count;
    uint32_t success_count;
    uint32_t failure_count;
    uint32_t first_value;
    uint32_t last_value;
    uint32_t elapsed_ms;
    int      first_error;
} hal_atbm_sdio_result_t;

int hal_atbm_sdio_read_hif_config(uint32_t count,
                                  hal_atbm_sdio_result_t *result);

#ifdef __cplusplus
}
#endif

#endif /* HAL_ATBM_SDIO_H */
