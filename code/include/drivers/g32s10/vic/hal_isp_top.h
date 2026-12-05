/**
 * @file hal_isp_top.h
 * @brief HAL APIs for the G32S10 TOP block used by the camera pipeline.
 */
#ifndef HAL_ISP_TOP_H
#define HAL_ISP_TOP_H

#include "im_debug.h"
#include "im_error.h"
#include "im_types.h"
#include "ll_isp_top.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Minimum frame width accepted by TOP HAL. */
#define HAL_ISP_TOP_MIN_FRAME_WIDTH 640U
/** @brief Minimum frame height accepted by TOP HAL. */
#define HAL_ISP_TOP_MIN_FRAME_HEIGHT 360U
/** @brief Required frame width and height alignment in pixels. */
#define HAL_ISP_TOP_FRAME_ALIGNMENT 4U
/** @brief Maximum frame width supported by TOP HAL. */
#define HAL_ISP_TOP_MAX_FRAME_WIDTH 1920U
/** @brief Maximum frame height supported by TOP HAL. */
#define HAL_ISP_TOP_MAX_FRAME_HEIGHT 1080U
/** @brief Maximum BAYER_TYPE field value accepted by hardware. */
#define HAL_ISP_TOP_BAYER_TYPE_MAX 0x1FU
/** @brief Maximum ISP_AE_POS_SEL field value accepted by hardware. */
#define HAL_ISP_TOP_STATISTICS_POSITION_MAX 0x7U
/** @brief Maximum IPC/NML line-space field value accepted by hardware. */
#define HAL_ISP_TOP_LINE_SPACE_MAX 0xFFFFU
/** @brief Maximum DMSC write-selection field value accepted by hardware. */
#define HAL_ISP_TOP_SHADOW_WRITE_SELECT_MAX 1U

/**
 * @brief TOP input data type values.
 */
typedef enum {
    HAL_ISP_TOP_DATA_TYPE_RAW8 = 0U,   /**< RAW8 input data type. */
    HAL_ISP_TOP_DATA_TYPE_RAW10 = 1U,  /**< RAW10 input data type. */
    HAL_ISP_TOP_DATA_TYPE_RAW12 = 2U,  /**< RAW12 input data type. */
    HAL_ISP_TOP_DATA_TYPE_YUV = 3U,    /**< YUV input data type. */
} hal_isp_top_data_type_t;

/**
 * @brief TOP shadow write target values.
 */
typedef enum {
    HAL_ISP_TOP_SHADOW_SELECT_ACTIVE = 0U,  /**< Write configuration directly to active registers. */
    HAL_ISP_TOP_SHADOW_SELECT_SHADOW = 1U,  /**< Write configuration to shadow registers. */
} hal_isp_top_shadow_select_t;

/**
 * @brief HAL configuration for one TOP instance.
 */
typedef struct {
    /** ISP register block pointer, for example `ISP0` or `ISP1`. */
    isp_regs_t *ispx;
    /** Frame width, HAL_ISP_TOP_MIN_FRAME_WIDTH through HAL_ISP_TOP_MAX_FRAME_WIDTH. */
    uint32_t width;
    /** Frame height, HAL_ISP_TOP_MIN_FRAME_HEIGHT through HAL_ISP_TOP_MAX_FRAME_HEIGHT. */
    uint32_t height;
    /** DATA_TYPE field value. */
    hal_isp_top_data_type_t data_type;
    /** BAYER_TYPE field value: 0 RGGB, 1 BGGR, 2 GRBG, 3 GBRG. */
    uint32_t bayer_type;
    /** true to bypass DMSC in the TOP pipeline. */
    bool bypass_dmsc;
    /** true to replace raw-domain input with the TOP raw test pattern. */
    bool enable_raw_test_pattern;
    /** true to replace RGB-domain data with the TOP RGB test pattern. */
    bool enable_rgb_test_pattern;
    /** true to replace YUV-domain data with the TOP YUV test pattern. */
    bool enable_yuv_test_pattern;
    /** ISP_AE_POS_SEL field value. */
    uint32_t statistics_position;
    /** ISP_IPC_LINE_SPACE field value. */
    uint32_t ipc_line_space;
    /** NML_LINE_SPACE field value. */
    uint32_t normal_line_space;
    /** SHD_SEL value. */
    hal_isp_top_shadow_select_t shadow_select;
    /** DMSC REG_CON bit 9 write-selection value. */
    uint32_t shadow_write_select;
    /** true to request pipeline stop after overflow. */
    bool enable_overflow_stop;
    /** true to trigger one shadow update after programming registers. */
    bool trigger_shadow;
} hal_isp_top_config_t;

/**
 * @brief SDK default TOP configuration initializer.
 * @note Users can edit this initializer to change the default values returned
 *       by hal_isp_top_struct_init().
 */
#define HAL_ISP_TOP_DEFAULT_CONFIG_INIT                                               \
    {                                                                                 \
        .ispx = ISP0, /* Default ISP instance. */                                     \
        .width = 640U, /* Frame width. */                                             \
        .height = 480U, /* Frame height. */                                           \
        .data_type = HAL_ISP_TOP_DATA_TYPE_YUV, /* Input data type. */                \
        .bayer_type = 1U, /* Bayer pattern field value. */                            \
        .bypass_dmsc = true, /* Bypass DMSC in TOP pipeline. */                       \
        .enable_raw_test_pattern = false, /* RAW test pattern enable. */              \
        .enable_rgb_test_pattern = false, /* RGB test pattern enable. */              \
        .enable_yuv_test_pattern = false, /* YUV test pattern enable. */              \
        .statistics_position = 0U, /* AE statistics position select. */               \
        .ipc_line_space = 0U, /* IPC line-space field value. */                       \
        .normal_line_space = 0U, /* Normal line-space field value. */                 \
        .shadow_select = HAL_ISP_TOP_SHADOW_SELECT_ACTIVE, /* Shadow write target. */ \
        .shadow_write_select = 0U, /* DMSC shadow write-selection value. */           \
        .enable_overflow_stop = false, /* Stop pipeline on overflow. */               \
        .trigger_shadow = false, /* Trigger TOP shadow after configure. */            \
    }

/**
 * @brief Fill a TOP configuration payload with SDK default values.
 * @param config TOP configuration payload to fill.
 * @note The caller can override fields in `config` before calling hal_isp_top_configure().
 */
void hal_isp_top_struct_init(hal_isp_top_config_t *config);

/**
 * @brief Trigger TOP software reset.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_top_reset(isp_regs_t *ispx);

/**
 * @brief Configure one TOP instance.
 * @param config TOP configuration payload.
 * @return IM_OK on success, otherwise an error code.
 * @note Frame width and height must be multiples of HAL_ISP_TOP_FRAME_ALIGNMENT.
 */
error_code_t hal_isp_top_configure(const hal_isp_top_config_t *config);

/**
 * @brief Enable AE statistics collection from TOP.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_top_enable_ae_statistics(isp_regs_t *ispx);

/**
 * @brief Disable AE statistics collection from TOP.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_top_disable_ae_statistics(isp_regs_t *ispx);

/**
 * @brief Enable AE histogram collection from TOP.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_top_enable_histogram(isp_regs_t *ispx);

/**
 * @brief Disable AE histogram collection from TOP.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_top_disable_histogram(isp_regs_t *ispx);

/**
 * @brief Request TOP pipeline stop.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_top_stop(isp_regs_t *ispx);

/**
 * @brief Trigger one TOP shadow-register update.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_top_trigger_shadow(isp_regs_t *ispx);

/**
 * @brief Read TOP stop-state register.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @param state_out Output raw stop-state value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_top_read_stop_state(const isp_regs_t *ispx, uint32_t *state_out);

/**
 * @brief Dump all named TOP registers with INFO log level.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @return IM_OK on success, otherwise an error code.
 * @note This API returns IM_ERR_UNSUPPORTED unless CONFIG_SDK_ENABLE_DEBUG_HELPERS
 *       and CONFIG_VIC_ENABLE_DEBUG_HELPERS are both enabled.
 */
error_code_t hal_isp_top_regs_dump(const isp_regs_t *ispx);

#ifdef __cplusplus
}
#endif

#endif /* HAL_ISP_TOP_H */
