/**
 * @file hal_isp_dmsc.h
 * @brief HAL APIs for the G32S10 DMSC block.
 */
#ifndef HAL_ISP_DMSC_H
#define HAL_ISP_DMSC_H

#include "im_debug.h"
#include "im_error.h"
#include "im_types.h"
#include "ll_isp_dmsc.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief OUT_OPT field value selecting 3x3 interpolation. */
#define HAL_ISP_DMSC_OUTPUT_OPTION_3X3 0U
/** @brief OUT_OPT field value selecting 2x2 interpolation. */
#define HAL_ISP_DMSC_OUTPUT_OPTION_2X2 1U
/** @brief Maximum raw OUT_OPT field value accepted by hardware. */
#define HAL_ISP_DMSC_OUTPUT_OPTION_MAX 3U
/** @brief Maximum INPUT_MODE field value accepted by hardware. */
#define HAL_ISP_DMSC_INPUT_MODE_MAX 1U
/** @brief Maximum RESMODE_UV field value accepted by hardware. */
#define HAL_ISP_DMSC_UV_RESOLUTION_MODE_MAX 7U
/** @brief Maximum R/G/B offset field value accepted by hardware. */
#define HAL_ISP_DMSC_RGB_OFFSET_MAX 0x1FFU
/** @brief Maximum 8-bit matrix field value accepted by hardware. */
#define HAL_ISP_DMSC_MATRIX_8BIT_MAX 0xFFU
/** @brief Maximum 9-bit matrix field value accepted by hardware. */
#define HAL_ISP_DMSC_MATRIX_9BIT_MAX 0x1FFU
/** @brief Maximum 10-bit matrix field value accepted by hardware. */
#define HAL_ISP_DMSC_MATRIX_10BIT_MAX 0x3FFU
/** @brief Maximum Y/UV offset field value accepted by hardware. */
#define HAL_ISP_DMSC_OFFSET_MAX 0xFFU
/** @brief Maximum Y/UV clip field value accepted by hardware. */
#define HAL_ISP_DMSC_CLIP_MAX 0xFFU

/**
 * @brief HAL configuration for one DMSC instance.
 */
typedef struct {
    /** ISP register block pointer, for example `ISP0` or `ISP1`. */
    isp_regs_t *ispx;
    /** OUT_OPT field value. 1 selects 2x2; other valid values select 3x3. */
    uint32_t output_option;
    /** INPUT_MODE field value. */
    uint32_t input_mode;
    /** RESMODE_UV field value. */
    uint32_t uv_resolution_mode;
    /** R_OFFSET field value. */
    uint32_t r_offset;
    /** G_OFFSET field value. */
    uint32_t g_offset;
    /** B_OFFSET field value. */
    uint32_t b_offset;
    /** MATRIX_00 field value. */
    uint32_t matrix_00;
    /** MATRIX_01 field value. */
    uint32_t matrix_01;
    /** MATRIX_02 field value. */
    uint32_t matrix_02;
    /** MATRIX_10 field value. */
    uint32_t matrix_10;
    /** MATRIX_11 field value. */
    uint32_t matrix_11;
    /** MATRIX_12 field value. */
    uint32_t matrix_12;
    /** MATRIX_20 field value. */
    uint32_t matrix_20;
    /** MATRIX_21 field value. */
    uint32_t matrix_21;
    /** MATRIX_22 field value. */
    uint32_t matrix_22;
    /** Y_OFFSET field value. */
    uint32_t y_offset;
    /** UV_OFFSET field value. */
    uint32_t uv_offset;
    /** Y_CLIP_MIN field value. */
    uint32_t y_clip_min;
    /** Y_CLIP_MAX field value. */
    uint32_t y_clip_max;
    /** UV_CLIP_MIN field value. */
    uint32_t uv_clip_min;
    /** UV_CLIP_MAX field value. */
    uint32_t uv_clip_max;
} hal_isp_dmsc_config_t;

/**
 * @brief SDK default DMSC configuration initializer.
 * @note Users can edit this initializer to change the default values returned
 *       by hal_isp_dmsc_struct_init().
 */
#define HAL_ISP_DMSC_DEFAULT_CONFIG_INIT                                     \
    {                                                                        \
        .ispx = ISP0, /* Default ISP instance. */                            \
        .output_option = HAL_ISP_DMSC_OUTPUT_OPTION_3X3, /* OUT_OPT value. */\
        .input_mode = 0U, /* INPUT_MODE field value. */                      \
        .uv_resolution_mode = 0U, /* RESMODE_UV field value. */              \
        .r_offset = 0U, /* R offset. */                                      \
        .g_offset = 0U, /* G offset. */                                      \
        .b_offset = 0U, /* B offset. */                                      \
        .matrix_00 = 0U, /* Color matrix coefficient 00. */                  \
        .matrix_01 = 0U, /* Color matrix coefficient 01. */                  \
        .matrix_02 = 0U, /* Color matrix coefficient 02. */                  \
        .matrix_10 = 0U, /* Color matrix coefficient 10. */                  \
        .matrix_11 = 0U, /* Color matrix coefficient 11. */                  \
        .matrix_12 = 0U, /* Color matrix coefficient 12. */                  \
        .matrix_20 = 0U, /* Color matrix coefficient 20. */                  \
        .matrix_21 = 0U, /* Color matrix coefficient 21. */                  \
        .matrix_22 = 0U, /* Color matrix coefficient 22. */                  \
        .y_offset = 0U, /* Y output offset. */                               \
        .uv_offset = 0U, /* UV output offset. */                             \
        .y_clip_min = 0U, /* Y clip minimum. */                              \
        .y_clip_max = 0xFFU, /* Y clip maximum. */                           \
        .uv_clip_min = 0U, /* UV clip minimum. */                            \
        .uv_clip_max = 0xFFU, /* UV clip maximum. */                         \
    }

/**
 * @brief Decoded DMSC DEBUG_0 state.
 */
typedef struct {
    /** Output FIFO stored-data count. */
    uint32_t fifo_data_count;
    /** Output FIFO free-entry count. */
    uint32_t fifo_free_count;
} hal_isp_dmsc_debug0_t;

/**
 * @brief Decoded DMSC DEBUG_1 state.
 */
typedef struct {
    /** Output timing state-machine value. */
    uint32_t transfer_state;
    /** true when output FIFO underflow is asserted. */
    bool fifo_underflow;
    /** true when output FIFO overflow is asserted. */
    bool fifo_overflow;
    /** true when output FIFO empty is asserted. */
    bool fifo_empty;
    /** true when output FIFO full is asserted. */
    bool fifo_full;
    /** true when input back-pressure is asserted. */
    bool input_backpressure;
} hal_isp_dmsc_debug1_t;

/**
 * @brief Fill a DMSC configuration payload with SDK default values.
 * @param config_out DMSC configuration payload to fill.
 * @note The caller can override fields in `config_out` before calling hal_isp_dmsc_configure().
 */
void hal_isp_dmsc_struct_init(hal_isp_dmsc_config_t *config_out);

/**
 * @brief Configure one DMSC instance.
 * @param config DMSC configuration payload.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_dmsc_configure(const hal_isp_dmsc_config_t *config);

/**
 * @brief Read decoded DMSC DEBUG_0 FIFO counters.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @param debug_out Output decoded DEBUG_0 state.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_dmsc_read_debug0(const isp_regs_t *ispx, hal_isp_dmsc_debug0_t *debug_out);

/**
 * @brief Read decoded DMSC DEBUG_1 state.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @param debug_out Output decoded DEBUG_1 state.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_dmsc_read_debug1(const isp_regs_t *ispx, hal_isp_dmsc_debug1_t *debug_out);

/**
 * @brief Dump all named DMSC registers with INFO log level.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @return IM_OK on success, otherwise an error code.
 * @note This API returns IM_ERR_UNSUPPORTED unless CONFIG_SDK_ENABLE_DEBUG_HELPERS
 *       and CONFIG_VIC_ENABLE_DEBUG_HELPERS are both enabled.
 */
error_code_t hal_isp_dmsc_regs_dump(const isp_regs_t *ispx);

#ifdef __cplusplus
}
#endif

#endif /* HAL_ISP_DMSC_H */
