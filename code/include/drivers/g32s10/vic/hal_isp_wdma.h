/**
 * @file hal_isp_wdma.h
 * @brief HAL APIs for the G32S10 GPL_WDMA block.
 */
#ifndef HAL_ISP_WDMA_H
#define HAL_ISP_WDMA_H

#include "im_debug.h"
#include "im_error.h"
#include "im_types.h"
#include "ll_isp_wdma.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Required GPL_WDMA start-address alignment in bytes. */
#define HAL_ISP_WDMA_ADDRESS_ALIGNMENT 8U
/** @brief Maximum GPL_WDMA start address accepted by hardware. */
#define HAL_ISP_WDMA_ADDRESS_MAX 0x1FFFFFF8U
/** @brief Required GPL_WDMA stride alignment in bytes. */
#define HAL_ISP_WDMA_STRIDE_ALIGNMENT 8U
/** @brief Maximum GPL_WDMA stride accepted by hardware. */
#define HAL_ISP_WDMA_STRIDE_MAX 0xFFF8U
/** @brief Maximum DUMP_DATA_ORDER field value accepted by hardware. */
#define HAL_ISP_WDMA_DUMP_DATA_ORDER_MAX 0x7U
/** @brief Maximum DMA priority-level field value accepted by hardware. */
#define HAL_ISP_WDMA_PRIORITY_LEVEL_MAX 0x3U
/** @brief Maximum DMA priority-limit field value accepted by hardware. */
#define HAL_ISP_WDMA_PRIORITY_LIMIT_MAX 0x1FFU
/** @brief GPL_WDMA address FIFO depth in entries. */
#define HAL_ISP_WDMA_ADDRESS_FIFO_DEPTH ISP_WDMA_ADDRESS_FIFO_DEPTH

/**
 * @brief WDMA dump data type values.
 */
typedef enum {
    HAL_ISP_WDMA_DUMP_DATA_TYPE_RAW8_OR_Y = 0U,          /**< Dump RAW8 or single-plane Y data. */
    HAL_ISP_WDMA_DUMP_DATA_TYPE_RAW10_12_16_OR_UV = 1U,  /**< Dump RAW10/RAW12/RAW16 or UV data. */
    HAL_ISP_WDMA_DUMP_DATA_TYPE_RAW32_OR_RGB888 = 2U,    /**< Dump RAW32 or RGB888 data. */
    HAL_ISP_WDMA_DUMP_DATA_TYPE_YUV420_DUAL = 4U,        /**< Dump dual-channel YUV420 data. */
    HAL_ISP_WDMA_DUMP_DATA_TYPE_DOL_RAW16_DUAL = 5U,     /**< Dump dual-channel DOL RAW16 data. */
    HAL_ISP_WDMA_DUMP_DATA_TYPE_YUV422_DUAL = 6U,        /**< Dump dual-channel YUV422 data. */
} hal_isp_wdma_dump_data_type_t;

/**
 * @brief WDMA dump source values used by the VIC pipeline.
 */
typedef enum {
    HAL_ISP_WDMA_MUX_SEL_RAW_PATH = 1U,       /**< Dump from the raw path. */
    HAL_ISP_WDMA_MUX_SEL_YUV422_PATH = 2U,    /**< Dump from the YUV422 path. */
    HAL_ISP_WDMA_MUX_SEL_DMSC_YUV_PATH = 3U,  /**< Dump from the DMSC YUV output path. */
} hal_isp_wdma_mux_sel_t;

/**
 * @brief GPL_WDMA static register configuration fields.
 */
typedef struct {
    /** MUX_SEL field value selecting the dump source position. */
    hal_isp_wdma_mux_sel_t mux_sel;
    /** DUMP_DATA_TYPE field value. Use hal_isp_wdma_dump_data_type_t values. */
    hal_isp_wdma_dump_data_type_t dump_data_type;
    /** DUMP_DATA_ORDER field value selecting UV or RGB byte order. */
    uint32_t dump_data_order;
    /** Y or single-plane stride in bytes. Must be 8-byte aligned or 0. */
    uint32_t stride;
    /** UV stride in bytes for dual-channel modes. Must be 8-byte aligned or 0. */
    uint32_t chroma_stride;
    /** Y or single-plane DMA write priority level field value. */
    uint32_t y_priority_level;
    /** Y or single-plane DMA write priority limit field value. */
    uint32_t y_priority_limit;
    /** UV DMA write priority level field value. */
    uint32_t chroma_priority_level;
    /** UV DMA write priority limit field value. */
    uint32_t chroma_priority_limit;
} hal_isp_wdma_static_config_t;

/**
 * @brief SDK default WDMA static register-field initializer.
 * @note Users can edit this initializer to change the default static WDMA
 *       values returned by hal_isp_wdma_struct_init().
 */
#define HAL_ISP_WDMA_DEFAULT_STATIC_CONFIG_INIT                                     \
    {                                                                               \
        .mux_sel = HAL_ISP_WDMA_MUX_SEL_DMSC_YUV_PATH, /* Dump source. */           \
        .dump_data_type = HAL_ISP_WDMA_DUMP_DATA_TYPE_YUV420_DUAL, /* Data type. */ \
        .dump_data_order = 0U, /* Data byte order. */                               \
        .stride = 0U, /* Y or single-plane stride. */                               \
        .chroma_stride = 0U, /* UV stride. */                                       \
        .y_priority_level = 0U, /* Y DMA priority level. */                         \
        .y_priority_limit = 0U, /* Y DMA priority limit. */                         \
        .chroma_priority_level = 0U, /* UV DMA priority level. */                   \
        .chroma_priority_limit = 0U, /* UV DMA priority limit. */                   \
    }

/**
 * @brief HAL configuration for one GPL_WDMA instance.
 */
typedef struct {
    /** ISP register block pointer, for example `ISP0` or `ISP1`. */
    isp_regs_t *ispx;
    /** Static WDMA register fields to program. */
    hal_isp_wdma_static_config_t static_config;
} hal_isp_wdma_config_t;

/**
 * @brief SDK default WDMA configuration initializer.
 * @note Users can edit this initializer to change the default values returned
 *       by hal_isp_wdma_struct_init().
 */
#define HAL_ISP_WDMA_DEFAULT_CONFIG_INIT                          \
    {                                                             \
        .ispx = ISP0, /* Default ISP instance. */                 \
        .static_config = HAL_ISP_WDMA_DEFAULT_STATIC_CONFIG_INIT, \
    }

/**
 * @brief Physical buffer addresses for one GPL_WDMA frame.
 */
typedef struct {
    /** ISP register block pointer, for example `ISP0` or `ISP1`. */
    isp_regs_t *ispx;
    /** Y or single-plane physical start address. Must be 8-byte aligned. */
    uint32_t start_address;
    /** UV physical start address for dual-channel modes. Must be 8-byte aligned. */
    uint32_t chroma_start_address;
    /** true to program C_START_ADDR before START_ADDR. */
    bool enable_chroma;
} hal_isp_wdma_frame_config_t;

/**
 * @brief SDK default WDMA frame-buffer configuration initializer.
 * @note Users can edit this initializer to change the default values returned
 *       by hal_isp_wdma_frame_struct_init().
 */
#define HAL_ISP_WDMA_DEFAULT_FRAME_CONFIG_INIT                  \
    {                                                           \
        .ispx = ISP0, /* Default ISP instance. */               \
        .start_address = 0U, /* Y or single-plane address. */   \
        .chroma_start_address = 0U, /* UV address. */           \
        .enable_chroma = false, /* Program UV address first. */ \
    }

/**
 * @brief Decoded GPL_WDMA completion/status information.
 */
typedef struct {
    /** DONE_ADDR value reported by hardware for Y or single-plane data. */
    uint32_t done_address;
    /** C_DONE_ADDR value reported by hardware for UV data. */
    uint32_t chroma_done_address;
    /** true when DUMP_EN indicates WDMA has started work. */
    bool dump_enabled;
} hal_isp_wdma_done_info_t;

/**
 * @brief Decoded state of one GPL_WDMA address FIFO from a DBG_0x_0x register.
 * @note The register reports FIFO occupancy three ways: data count, free
 *       count, and the full/empty flags. Those views must agree with each
 *       other. When they do not, the read is not trustworthy and `valid` is
 *       false; callers must not act on `full` in that case.
 */
typedef struct {
    /** Raw DBG_00_00 through DBG_03_03 register value. */
    uint32_t raw;
    /** Address FIFO stored-data count, 0 through 4. */
    uint32_t data_count;
    /** Address FIFO free-entry count, 0 through 4. */
    uint32_t free_count;
    /** true when the address FIFO full flag is set. */
    bool full;
    /** true when the address FIFO empty flag is set. */
    bool empty;
    /** true when the decoded fields are mutually consistent. */
    bool valid;
} hal_isp_wdma_address_fifo_state_t;

/**
 * @brief Decoded state of the two GPL_WDMA start-address FIFOs.
 * @note Only the start-address FIFOs are exposed here, because those are the
 *       ones the specification requires software to check before every
 *       address write.
 */
typedef struct {
    /** DBG_00_00 Y start-address FIFO state, fed by START_ADDR. */
    hal_isp_wdma_address_fifo_state_t y_start;
    /** DBG_01_01 C start-address FIFO state, fed by C_START_ADDR. */
    hal_isp_wdma_address_fifo_state_t chroma_start;
} hal_isp_wdma_address_fifo_t;

/**
 * @brief Fill a WDMA static configuration payload with SDK default values.
 * @param config WDMA configuration payload to fill.
 * @note The default path is DMSC YUV output in YUV420 dual-channel mode.
 */
void hal_isp_wdma_struct_init(hal_isp_wdma_config_t *config);

/**
 * @brief Fill a WDMA frame configuration payload with SDK default values.
 * @param frame_config WDMA frame configuration payload to fill.
 */
void hal_isp_wdma_frame_struct_init(hal_isp_wdma_frame_config_t *frame_config);

/**
 * @brief Configure static GPL_WDMA registers.
 * @param config WDMA static configuration payload.
 * @return IM_OK on success, otherwise an error code.
 * @note Stride fields must be 8-byte aligned when non-zero.
 */
error_code_t hal_isp_wdma_configure(const hal_isp_wdma_config_t *config);

/**
 * @brief Start one GPL_WDMA frame by programming output buffer addresses.
 * @param frame_config WDMA frame buffer configuration payload.
 * @param static_config Static configuration re-applied after a FIFO reset;
 *        must not be NULL.
 * @return IM_OK on success, otherwise an error code.
 * @note In dual-channel mode, C_START_ADDR is written before START_ADDR.
 * @note DBG_00_00/DBG_01_01 are checked before the write as the specification
 *       requires: when full, the FIFO is reset and `static_config` re-applied.
 *       An inconsistent decoding disables the check and warns once.
 */
error_code_t hal_isp_wdma_start_frame(const hal_isp_wdma_frame_config_t *frame_config,
                                      const hal_isp_wdma_static_config_t *static_config);

/**
 * @brief Read the decoded state of the GPL_WDMA start-address FIFOs.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @param fifo_out Output decoded FIFO state.
 * @return IM_OK on success, otherwise an error code.
 * @note This API reads DBG_00_00 and DBG_01_01 and marks each decoded state
 *       `valid` only when its data count, free count, and flags agree.
 */
error_code_t hal_isp_wdma_read_address_fifo(const isp_regs_t *ispx,
                                            hal_isp_wdma_address_fifo_t *fifo_out);

/**
 * @brief Set the GPL_WDMA software-reset request bit.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_wdma_request_reset(isp_regs_t *ispx);

/**
 * @brief Clear the GPL_WDMA software-reset request bit.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_wdma_clear_reset(isp_regs_t *ispx);

/**
 * @brief Pulse GPL_WDMA software reset with the SDK reset delay.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_wdma_reset(isp_regs_t *ispx);

/**
 * @brief Read whether GPL_WDMA is currently dumping data.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @param busy_out Output busy state. true means DUMP_EN is set.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_wdma_is_busy(const isp_regs_t *ispx, bool *busy_out);

/**
 * @brief Read GPL_WDMA frame completion information.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @param done_out Output decoded done information.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_wdma_read_done(const isp_regs_t *ispx, hal_isp_wdma_done_info_t *done_out);

/**
 * @brief Dump all named GPL_WDMA registers with INFO log level.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @return IM_OK on success, otherwise an error code.
 * @note This API returns IM_ERR_UNSUPPORTED unless CONFIG_SDK_ENABLE_DEBUG_HELPERS
 *       and CONFIG_VIC_ENABLE_DEBUG_HELPERS are both enabled.
 */
error_code_t hal_isp_wdma_regs_dump(const isp_regs_t *ispx);

#ifdef __cplusplus
}
#endif

#endif /* HAL_ISP_WDMA_H */
