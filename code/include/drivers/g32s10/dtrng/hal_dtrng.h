/**
 * @file hal_dtrng.h
 * @brief HAL APIs for G32S10 DTRNG control.
 */
#ifndef HAL_DTRNG_H
#define HAL_DTRNG_H

#include "im_error.h"
#include "im_config.h"
#include "ll_dtrng.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a DTRNG instance pointer is supported.
 * @param INSTANCE DTRNG register block pointer.
 */
#define HAL_IS_DTRNG_ALL_INSTANCE(INSTANCE)   ll_dtrng_is_instance(INSTANCE)

/** @brief Default DTRNG line-enable field value. */
#define HAL_DTRNG_DEFAULT_LINE_ENABLE     DTRNG_LINE_ENABLE_ALL
/** @brief Default DTRNG divider field value. */
#define HAL_DTRNG_DEFAULT_DIV_NUM         (0U)
/** @brief Fixed DTRNG poll timeout in microseconds. */
#define HAL_DTRNG_TIMEOUT_US              (10U)
/** @brief Maximum DTRNG line-enable field value. */
#define HAL_DTRNG_LINE_ENABLE_MAX         DTRNG_LINE_ENABLE_ALL
/** @brief Maximum DTRNG divider field value. */
#define HAL_DTRNG_DIV_NUM_MAX             DTRNG_DIV_NUM_MAX

/** @brief Default switch for optional DTRNG debug helper APIs. */
#ifndef CONFIG_DTRNG_ENABLE_DEBUG_HELPERS
#define CONFIG_DTRNG_ENABLE_DEBUG_HELPERS (0U)
#endif

/**
 * @brief DTRNG initialization payload.
 */
typedef struct {
    /** Entropy line enable field, 0 through HAL_DTRNG_LINE_ENABLE_MAX. */
    uint32_t line_enable;
    /** Divider field, 0 through HAL_DTRNG_DIV_NUM_MAX. */
    uint32_t div_num;
    /** Non-zero to mask the DTRNG interrupt output. */
    uint8_t interrupt_mask;
} hal_dtrng_init_t;

/**
 * @brief Fill a DTRNG initialization payload with SDK default values.
 * @param init DTRNG initialization payload to fill.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dtrng_init_config_default(hal_dtrng_init_t *init);

/**
 * @brief Initialize the DTRNG peripheral from an initialization payload.
 * @param dtrngx DTRNG register block pointer.
 * @param init DTRNG initialization payload.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dtrng_init(dtrng_regs_t *dtrngx,
                            const hal_dtrng_init_t *init);

/**
 * @brief Deinitialize the DTRNG peripheral and disable generation.
 * @param dtrngx DTRNG register block pointer.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dtrng_deinit(dtrng_regs_t *dtrngx);

/**
 * @brief Configure the entropy line-enable field.
 * @param dtrngx DTRNG register block pointer.
 * @param line_enable Entropy line-enable field, 0 through HAL_DTRNG_LINE_ENABLE_MAX.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dtrng_line_enable_set(dtrng_regs_t *dtrngx,
                                       uint32_t line_enable);

/**
 * @brief Read the configured entropy line-enable field.
 * @param dtrngx DTRNG register block pointer.
 * @param line_enable_out Output line-enable field value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dtrng_line_enable_get(const dtrng_regs_t *dtrngx,
                                       uint32_t *line_enable_out);

/**
 * @brief Configure the DTRNG divider field.
 * @param dtrngx DTRNG register block pointer.
 * @param div_num Divider field, 0 through HAL_DTRNG_DIV_NUM_MAX.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dtrng_div_num_set(dtrng_regs_t *dtrngx,
                                   uint32_t div_num);

/**
 * @brief Read the configured DTRNG divider field.
 * @param dtrngx DTRNG register block pointer.
 * @param div_num_out Output divider field value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dtrng_div_num_get(const dtrng_regs_t *dtrngx,
                                   uint32_t *div_num_out);

/**
 * @brief Generate and read one random word in polling mode.
 * @param dtrngx DTRNG register block pointer.
 * @param random_out Output random word.
 * @return IM_OK on success, IM_ERR_TIMEOUT on timeout, otherwise an error code.
 * @note This API requires the SDK systick time base to be initialized.
 */
error_code_t hal_dtrng_random_get(dtrng_regs_t *dtrngx,
                                  uint32_t *random_out);

/**
 * @brief Dump named DTRNG registers with INFO log level.
 * @param dtrngx DTRNG register block pointer.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when debug helpers are
 *         disabled, otherwise an error code.
 */
error_code_t hal_dtrng_regs_dump(dtrng_regs_t *dtrngx);

#ifdef __cplusplus
}
#endif

#endif /* HAL_DTRNG_H */
