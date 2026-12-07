/**
 * @file hal_vic.h
 * @brief HAL APIs for the G32S10 VIC image input controller.
 */
#ifndef HAL_VIC_H
#define HAL_VIC_H

#include "im_debug.h"
#include "im_error.h"
#include "im_types.h"
#include "ll_vic.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Default switch for optional VIC/ISP debug helper APIs. */
#ifndef CONFIG_VIC_ENABLE_DEBUG_HELPERS
#define CONFIG_VIC_ENABLE_DEBUG_HELPERS (0U)
#endif

/** @brief Maximum image width accepted by the first VIC HAL implementation. */
#define HAL_VIC_MAX_IMAGE_WIDTH   2048U
/** @brief Maximum image height accepted by the first VIC HAL implementation. */
#define HAL_VIC_MAX_IMAGE_HEIGHT  2048U
/** @brief Default VIC output delay field value used by the old VIC driver. */
#define HAL_VIC_DEFAULT_OUTPUT_DELAY  0U
/** @brief Default timeout in milliseconds for reset polling. */
#define HAL_VIC_DEFAULT_TIMEOUT_MS  1000U
/** @brief Minimum VIC output delay accepted by hardware. */
#define HAL_VIC_OUTPUT_DELAY_MIN  0U
/** @brief Maximum VIC output delay accepted by hardware. */
#define HAL_VIC_OUTPUT_DELAY_MAX  0xFFFFU
/** @brief Maximum DVP bus select field value accepted by the reference configuration. */
#define HAL_VIC_DVP_BUS_SELECT_MAX  8U
/** @brief Maximum DVP horizontal blanking field value accepted by hardware. */
#define HAL_VIC_DVP_HORIZONTAL_BLANK_MAX  0xFFFFU
/** @brief Maximum DVP vertical blanking field value accepted by hardware. */
#define HAL_VIC_DVP_VERTICAL_BLANK_MAX  0xFFFFFFFFU
/** @brief Maximum DVP Sony SAV/EAV code field value accepted by hardware. */
#define HAL_VIC_DVP_LINE_CODE_MAX  0xFFFFFFU
/** @brief Maximum MIPI start delay field value accepted by hardware. */
#define HAL_VIC_MIPI_START_DELAY_MAX  0xFU
/** @brief Maximum MIPI vertical crop start-line field value accepted by hardware. */
#define HAL_VIC_MIPI_VCROP_START_LINE_MAX  0xFFFFU
/** @brief Maximum MIPI total-width field value accepted by hardware. */
#define HAL_VIC_MIPI_TOTAL_WIDTH_MAX  0xFFFFU
/** @brief Maximum MIPI horizontal crop start-pixel field value accepted by hardware. */
#define HAL_VIC_MIPI_HCROP_START_PIXEL_MAX  0xFFFFU
/** @brief Maximum MIPI width-in-4-byte-units field value accepted by hardware. */
#define HAL_VIC_MIPI_WIDTH_4BYTE_MAX  0xFFFFU
/** @brief Maximum VIC colorbar frame-count field value accepted by hardware. */
#define HAL_VIC_COLORBAR_FRAME_COUNT_MAX  0x7FFFU
/** @brief Maximum VIC colorbar blanking field value accepted by hardware. */
#define HAL_VIC_COLORBAR_BLANK_MAX  0xFFFFU
/** @brief Old VIC DVP init masks frame-start and frame-reset interrupts. */
#define HAL_VIC_DEFAULT_DVP_INTERRUPT_MASK  \
    (HAL_VIC_IRQ_FRAME_START |              \
     HAL_VIC_IRQ_FRAME_RESET)

/** @brief Old VIC MIPI init starts with 0xFFFFF then unmasks active error/done sources. */
#define HAL_VIC_DEFAULT_MIPI_INTERRUPT_MASK                                      \
    (0xFFFFFU & ~(HAL_VIC_IRQ_FRAME_DONE |                                       \
                  HAL_VIC_IRQ_ASFIFO_OVERFLOW |                                  \
                  HAL_VIC_IRQ_HORIZONTAL_ERROR |                                 \
                  HAL_VIC_IRQ_VERTICAL_ERROR |                                   \
                  HAL_VIC_IRQ_HVF_ERROR |                                        \
                  HAL_VIC_IRQ_DVP_HCOMP_ERROR |                                  \
                  HAL_VIC_IRQ_IMAGE_FIFO_OVERFLOW |                              \
                  HAL_VIC_IRQ_MIPI_HCOMP_ERROR |                                 \
                  HAL_VIC_IRQ_MIPI_VCOMP_ERROR))

/** @brief Default BT656 interrupt mask follows the DVP-style parallel input path. */
#define HAL_VIC_DEFAULT_BT656_INTERRUPT_MASK HAL_VIC_DEFAULT_DVP_INTERRUPT_MASK

/**
 * @brief VIC DVP data format values.
 */
typedef enum {
    HAL_VIC_DVP_DATA_FORMAT_RAW8 = 0U,          /**< DVP RAW8 input format. */
    HAL_VIC_DVP_DATA_FORMAT_RAW10 = 1U,         /**< DVP RAW10 input format. */
    HAL_VIC_DVP_DATA_FORMAT_RAW12 = 2U,         /**< DVP RAW12 input format. */
    HAL_VIC_DVP_DATA_FORMAT_YUV422_16BIT = 3U,  /**< DVP YUV422 16-bit input format. */
    HAL_VIC_DVP_DATA_FORMAT_YUV422_8BIT = 6U,   /**< DVP YUV422 8-bit input format. */
} hal_vic_dvp_data_format_t;

/**
 * @brief VIC YUV422 byte-order values.
 */
typedef enum {
    HAL_VIC_YUV_ORDER_Y1_V0_Y0_U0 = 0U,  /**< YUV byte order Y1 V0 Y0 U0. */
    HAL_VIC_YUV_ORDER_Y1_U0_Y0_V0 = 1U,  /**< YUV byte order Y1 U0 Y0 V0. */
    HAL_VIC_YUV_ORDER_V0_Y1_U0_Y0 = 2U,  /**< YUV byte order V0 Y1 U0 Y0. */
    HAL_VIC_YUV_ORDER_U0_Y1_V0_Y0 = 3U,  /**< YUV byte order U0 Y1 V0 Y0. */
} hal_vic_yuv_order_t;

/**
 * @brief VIC DVP timing-mode values.
 */
typedef enum {
    HAL_VIC_DVP_TIMING_MODE_HREF = 0U,   /**< DVP HREF timing mode. */
    HAL_VIC_DVP_TIMING_MODE_HSYNC = 1U,  /**< DVP HSYNC timing mode. */
    HAL_VIC_DVP_TIMING_MODE_SONY = 2U,   /**< DVP Sony timing mode. */
} hal_vic_dvp_timing_mode_t;

/**
 * @brief VIC polarity values.
 */
typedef enum {
    HAL_VIC_POLARITY_ACTIVE_HIGH = 0U,  /**< Signal is active high. */
    HAL_VIC_POLARITY_ACTIVE_LOW = 1U,   /**< Signal is active low. */
} hal_vic_polarity_t;

/**
 * @brief VIC RAW alignment values.
 */
typedef enum {
    HAL_VIC_RAW_ALIGN_LOW = 0U,   /**< Align RAW data to low bits. */
    HAL_VIC_RAW_ALIGN_HIGH = 1U,  /**< Align RAW data to high bits. */
} hal_vic_raw_align_t;

/**
 * @brief VIC DVP sample-edge values.
 */
typedef enum {
    HAL_VIC_DVP_SAMPLE_FALLING_EDGE = 0U,  /**< Sample DVP input on the falling PCLK edge. */
    HAL_VIC_DVP_SAMPLE_RISING_EDGE = 1U,   /**< Sample DVP input on the rising PCLK edge. */
} hal_vic_dvp_sample_edge_t;

/**
 * @brief VIC BT656 bus-width values.
 */
typedef enum {
    HAL_VIC_BT656_BUS_WIDTH_8BIT = 0U,   /**< BT656 8-bit bus width. */
    HAL_VIC_BT656_BUS_WIDTH_16BIT = 1U,  /**< BT656 16-bit bus width. */
} hal_vic_bt656_bus_width_t;

/**
 * @brief VIC BT656 SAV/EAV order values.
 */
typedef enum {
    HAL_VIC_BT656_SYNC_EAV_BEFORE_SAV = 0U,  /**< EAV appears before SAV in BT656 timing. */
    HAL_VIC_BT656_SYNC_SAV_BEFORE_EAV = 1U,  /**< SAV appears before EAV in BT656 timing. */
} hal_vic_bt656_sync_order_t;

/**
 * @brief VIC interlaced field-selection values.
 */
typedef enum {
    HAL_VIC_FIELD_ODD = 0U,   /**< Select the odd field. */
    HAL_VIC_FIELD_EVEN = 1U,  /**< Select the even field. */
} hal_vic_field_t;

/**
 * @brief VIC MIPI pixel-format values.
 */
typedef enum {
    HAL_VIC_MIPI_PIXEL_FORMAT_RAW8 = 0U,    /**< MIPI RAW8 pixel format. */
    HAL_VIC_MIPI_PIXEL_FORMAT_RAW10 = 1U,   /**< MIPI RAW10 pixel format. */
    HAL_VIC_MIPI_PIXEL_FORMAT_RAW12 = 2U,   /**< MIPI RAW12 pixel format. */
    HAL_VIC_MIPI_PIXEL_FORMAT_YUV422 = 7U,  /**< MIPI YUV422 pixel format. */
} hal_vic_mipi_pixel_format_t;

/**
 * @brief VIC MIPI CSI-2 data-type values.
 */
typedef enum {
    HAL_VIC_MIPI_DATA_TYPE_YUV422_8BIT = 0x1EU,  /**< CSI-2 data type for YUV422 8-bit packets. */
    HAL_VIC_MIPI_DATA_TYPE_RAW8 = 0x2AU,         /**< CSI-2 data type for RAW8 packets. */
    HAL_VIC_MIPI_DATA_TYPE_RAW10 = 0x2BU,        /**< CSI-2 data type for RAW10 packets. */
    HAL_VIC_MIPI_DATA_TYPE_RAW12 = 0x2CU,        /**< CSI-2 data type for RAW12 packets. */
} hal_vic_mipi_data_type_t;

/**
 * @brief VIC MIPI sync-mode values.
 */
typedef enum {
    HAL_VIC_MIPI_SYNC_MODE_HEADER = 0U,  /**< Use MIPI packet header synchronization. */
    HAL_VIC_MIPI_SYNC_MODE_PACKET = 1U,  /**< Use MIPI packet synchronization. */
} hal_vic_mipi_sync_mode_t;

/**
 * @brief VIC MIPI start-channel values.
 */
typedef enum {
    HAL_VIC_MIPI_START_CHANNEL_0 = 0U,  /**< Start work on MIPI channel 0. */
    HAL_VIC_MIPI_START_CHANNEL_1 = 1U,  /**< Start work on MIPI channel 1. */
    HAL_VIC_MIPI_START_CHANNEL_2 = 2U,  /**< Start work on MIPI channel 2. */
    HAL_VIC_MIPI_START_CHANNEL_3 = 3U,  /**< Start work on MIPI channel 3. */
} hal_vic_mipi_start_channel_t;

/**
 * @brief VIC MIPI sensor frame-mode values.
 */
typedef enum {
    HAL_VIC_MIPI_SENSOR_FRAME_MODE_LINEAR = 0U,  /**< Linear sensor frame mode. */
    HAL_VIC_MIPI_SENSOR_FRAME_MODE_1 = 1U,       /**< Sensor frame mode field value 1. */
    HAL_VIC_MIPI_SENSOR_FRAME_MODE_2 = 2U,       /**< Sensor frame mode field value 2. */
    HAL_VIC_MIPI_SENSOR_FRAME_MODE_3 = 3U,       /**< Sensor frame mode field value 3. */
} hal_vic_mipi_sensor_frame_mode_t;

/**
 * @brief VIC output-route values.
 */
typedef enum {
    HAL_VIC_OUTPUT_ROUTE_TIZIANO = 0U,  /**< Route VIC output to the Tiziano ISP path. */
    HAL_VIC_OUTPUT_ROUTE_NONE = 4U,     /**< Disable VIC output routing. */
} hal_vic_output_route_t;

/** @brief Number of programmable VIC colorbar colors. */
#define HAL_VIC_COLORBAR_COLOR_COUNT  VIC_COLOR_BAR_COUNT

/**
 * @brief VIC interrupt masks shared by INT_STA, INT_MASK, and INT_CLR.
 */
typedef enum {
    /** Frame-done interrupt bit. */
    HAL_VIC_IRQ_FRAME_DONE = VIC_IRQ_FRAME_DONE_MASK,
    /** Frame-start interrupt bit. */
    HAL_VIC_IRQ_FRAME_START = VIC_IRQ_FRAME_START_MASK,
    /** Frame-reset interrupt bit. */
    HAL_VIC_IRQ_FRAME_RESET = VIC_IRQ_FRAME_RST_MASK,
    /** ASFIFO overflow interrupt bit. */
    HAL_VIC_IRQ_ASFIFO_OVERFLOW = VIC_IRQ_ASFIFO_OVF_MASK,
    /** Horizontal-size error interrupt bit. */
    HAL_VIC_IRQ_HORIZONTAL_ERROR = VIC_IRQ_HOR_ERR_MASK,
    /** Vertical-size error interrupt bit. */
    HAL_VIC_IRQ_VERTICAL_ERROR = VIC_IRQ_VER_ERR_MASK,
    /** Horizontal and vertical field error interrupt bit. */
    HAL_VIC_IRQ_HVF_ERROR = VIC_IRQ_HVF_ERR_MASK,
    /** DVP horizontal-compare error interrupt bit. */
    HAL_VIC_IRQ_DVP_HCOMP_ERROR = VIC_IRQ_DVP_HCOMP_ERR_MASK,
    /** Image FIFO overflow interrupt bit. */
    HAL_VIC_IRQ_IMAGE_FIFO_OVERFLOW = VIC_IRQ_IMAGE_OVF_MASK,
    /** MIPI horizontal-compare error interrupt bit. */
    HAL_VIC_IRQ_MIPI_HCOMP_ERROR = VIC_IRQ_MIPI_HCOMP_ERR_MASK,
    /** MIPI vertical-compare error interrupt bit. */
    HAL_VIC_IRQ_MIPI_VCOMP_ERROR = VIC_IRQ_MIPI_VCOMP_ERR_MASK,
    /** All supported VIC interrupt bits. */
    HAL_VIC_IRQ_ALL = (HAL_VIC_IRQ_FRAME_DONE |
                       HAL_VIC_IRQ_FRAME_START |
                       HAL_VIC_IRQ_FRAME_RESET |
                       HAL_VIC_IRQ_ASFIFO_OVERFLOW |
                       HAL_VIC_IRQ_HORIZONTAL_ERROR |
                       HAL_VIC_IRQ_VERTICAL_ERROR |
                       HAL_VIC_IRQ_HVF_ERROR |
                       HAL_VIC_IRQ_DVP_HCOMP_ERROR |
                       HAL_VIC_IRQ_IMAGE_FIFO_OVERFLOW |
                       HAL_VIC_IRQ_MIPI_HCOMP_ERROR |
                       HAL_VIC_IRQ_MIPI_VCOMP_ERROR),
} hal_vic_irq_t;

/**
 * @brief VIC route, delay, interrupt, and reset configuration shared by all input modes.
 */
typedef struct {
    /** VIC output route. Use Tiziano for the normal ISP path, or NONE to stop routing. */
    hal_vic_output_route_t route;
    /** Delay before valid data, in clock cycles. */
    uint32_t vertical_delay;
    /** Delay after one valid line, in clock cycles. */
    uint32_t horizontal_delay;
    /** Delay after one frame, in clock cycles. */
    uint32_t frame_end_delay;
    /** Interrupt mask value written to VIC_INT_MASK. Hardware uses 1 as masked. */
    uint32_t interrupt_mask;
    /** Timeout in milliseconds for reset waits. 0 selects default. */
    uint32_t timeout_ms;
} hal_vic_common_config_t;

/**
 * @brief SDK default VIC shared common configuration initializer.
 * @note Users can edit this initializer to change the default values returned
 *       by hal_vic_common_struct_init().
 */
#define HAL_VIC_DEFAULT_COMMON_CONFIG_INIT                                        \
    {                                                                             \
        .route = HAL_VIC_OUTPUT_ROUTE_TIZIANO, /* VIC output route. */            \
        .vertical_delay = HAL_VIC_DEFAULT_OUTPUT_DELAY, /* Vertical delay. */     \
        .horizontal_delay = HAL_VIC_DEFAULT_OUTPUT_DELAY, /* Horizontal delay. */ \
        .frame_end_delay = HAL_VIC_DEFAULT_OUTPUT_DELAY, /* Frame-end delay. */   \
        .interrupt_mask = HAL_VIC_DEFAULT_DVP_INTERRUPT_MASK, /* DVP IRQ mask. */ \
        .timeout_ms = HAL_VIC_DEFAULT_TIMEOUT_MS, /* Reset wait timeout. */       \
    }

/**
 * @brief SDK default VIC MIPI shared common configuration initializer.
 */
#define HAL_VIC_DEFAULT_MIPI_COMMON_CONFIG_INIT                                     \
    {                                                                               \
        .route = HAL_VIC_OUTPUT_ROUTE_TIZIANO, /* VIC output route. */              \
        .vertical_delay = HAL_VIC_DEFAULT_OUTPUT_DELAY, /* Vertical delay. */       \
        .horizontal_delay = HAL_VIC_DEFAULT_OUTPUT_DELAY, /* Horizontal delay. */   \
        .frame_end_delay = HAL_VIC_DEFAULT_OUTPUT_DELAY, /* Frame-end delay. */     \
        .interrupt_mask = HAL_VIC_DEFAULT_MIPI_INTERRUPT_MASK, /* MIPI IRQ mask. */ \
        .timeout_ms = HAL_VIC_DEFAULT_TIMEOUT_MS, /* Reset wait timeout. */         \
    }

/**
 * @brief SDK default VIC BT656 shared common configuration initializer.
 */
#define HAL_VIC_DEFAULT_BT656_COMMON_CONFIG_INIT                                      \
    {                                                                                 \
        .route = HAL_VIC_OUTPUT_ROUTE_TIZIANO, /* VIC output route. */                \
        .vertical_delay = HAL_VIC_DEFAULT_OUTPUT_DELAY, /* Vertical delay. */         \
        .horizontal_delay = HAL_VIC_DEFAULT_OUTPUT_DELAY, /* Horizontal delay. */     \
        .frame_end_delay = HAL_VIC_DEFAULT_OUTPUT_DELAY, /* Frame-end delay. */       \
        .interrupt_mask = HAL_VIC_DEFAULT_BT656_INTERRUPT_MASK, /* BT656 IRQ mask. */ \
        .timeout_ms = HAL_VIC_DEFAULT_TIMEOUT_MS, /* Reset wait timeout. */           \
    }

/**
 * @brief DVP input configuration.
 */
typedef struct {
    /** ISP register block pointer, for example `ISP0` or `ISP1`. */
    isp_regs_t *ispx;
    /** Output image width. */
    uint32_t width;
    /** Output image height. */
    uint32_t height;
    /** DVP input data format. */
    hal_vic_dvp_data_format_t data_format;
    /** YUV byte order, only meaningful for YUV422 input. */
    hal_vic_yuv_order_t yuv_order;
    /** DVP timing mode. */
    hal_vic_dvp_timing_mode_t timing_mode;
    /** HSYNC active polarity. */
    hal_vic_polarity_t hsync_polarity;
    /** VSYNC active polarity. */
    hal_vic_polarity_t vsync_polarity;
    /** DVP PCLK sample edge. */
    hal_vic_dvp_sample_edge_t sample_edge;
    /** RAW data alignment. */
    hal_vic_raw_align_t raw_align;
    /** Bus select for YUV422 8-bit input. */
    uint32_t bus_select;
    /** Horizontal front blank cycles for HSYNC/Sony mode. */
    uint32_t horizontal_front_blank;
    /** Horizontal back blank cycles for HSYNC/Sony mode. */
    uint32_t horizontal_back_blank;
    /** Vertical blank value for HSYNC/Sony mode. */
    uint32_t vertical_blank;
    /** Sony mode line SAV code. */
    uint32_t line_sav_code;
    /** Sony mode line EAV code. */
    uint32_t line_eav_code;
    /** true to enable DVP image size check. */
    bool enable_image_check;
    /** true to enable DVP/BT hcomp. */
    bool enable_hcomp;
    /** Shared route, delay, interrupt, and reset configuration. */
    hal_vic_common_config_t common;
} hal_vic_dvp_config_t;

/**
 * @brief SDK default VIC DVP configuration initializer.
 * @note Users can edit this initializer to change the default values returned
 *       by hal_vic_dvp_struct_init().
 */
#define HAL_VIC_DEFAULT_DVP_CONFIG_INIT                                             \
    {                                                                               \
        .ispx = ISP0, /* Default ISP instance. */                                   \
        .width = 640U, /* Output image width. */                                    \
        .height = 480U, /* Output image height. */                                  \
        .data_format = HAL_VIC_DVP_DATA_FORMAT_YUV422_8BIT, /* DVP input format. */ \
        .yuv_order = HAL_VIC_YUV_ORDER_Y1_U0_Y0_V0, /* YUV byte order. */           \
        .timing_mode = HAL_VIC_DVP_TIMING_MODE_HREF, /* DVP timing mode. */         \
        .hsync_polarity = HAL_VIC_POLARITY_ACTIVE_HIGH, /* HSYNC polarity. */       \
        .vsync_polarity = HAL_VIC_POLARITY_ACTIVE_HIGH, /* VSYNC polarity. */       \
        .sample_edge = HAL_VIC_DVP_SAMPLE_RISING_EDGE, /* PCLK sample edge. */      \
        .raw_align = HAL_VIC_RAW_ALIGN_LOW, /* RAW data alignment. */               \
        .bus_select = 0U, /* YUV422 8-bit bus select. */                            \
        .horizontal_front_blank = 0U, /* Horizontal front blank. */                 \
        .horizontal_back_blank = 0U, /* Horizontal back blank. */                   \
        .vertical_blank = 0U, /* Vertical blank. */                                 \
        .line_sav_code = 0x800800U, /* Sony line SAV code. */                       \
        .line_eav_code = 0x9D09D0U, /* Sony line EAV code. */                       \
        .enable_image_check = false, /* DVP image-size check enable. */             \
        .enable_hcomp = false, /* DVP horizontal compare enable. */                 \
        .common = HAL_VIC_DEFAULT_COMMON_CONFIG_INIT,                               \
    }

/**
 * @brief MIPI CSI input configuration.
 * @note This HAL configures only VIC registers. The caller must initialize the
 *       MIPI CSI/PHY block before starting the sensor stream.
 */
typedef struct {
    /** ISP register block pointer, for example `ISP0` or `ISP1`. */
    isp_regs_t *ispx;
    /** VIC output image width after crop. */
    uint32_t output_width;
    /** VIC output image height after crop. */
    uint32_t output_height;
    /** Total input line width before horizontal crop. 0 uses output_width. */
    uint32_t total_width;
    /** Horizontal crop start pixel. */
    uint32_t hcrop_start_pixel;
    /** Vertical crop start line. */
    uint32_t vcrop_start_line;
    /** VIC MIPI pixel format. */
    hal_vic_mipi_pixel_format_t pixel_format;
    /** CSI-2 data type used when data type check is enabled. */
    hal_vic_mipi_data_type_t data_type;
    /** MIPI sync mode. */
    hal_vic_mipi_sync_mode_t sync_mode;
    /** Sensor start delay field. */
    uint32_t start_delay;
    /** Work start channel. G32S10 normally uses channel 0. */
    hal_vic_mipi_start_channel_t start_channel;
    /** Sensor frame mode. G32S10 normally uses linear. */
    hal_vic_mipi_sensor_frame_mode_t sensor_frame_mode;
    /** true to enable MIPI data type check. */
    bool enable_data_type_check;
    /** true to enable MIPI horizontal compare. */
    bool enable_horizontal_compare;
    /** true to enable MIPI vertical compare. */
    bool enable_vertical_compare;
    /** Shared route, delay, interrupt, and reset configuration. */
    hal_vic_common_config_t common;
} hal_vic_mipi_config_t;

/**
 * @brief SDK default VIC MIPI configuration initializer.
 * @note Users can edit this initializer to change the default values returned
 *       by hal_vic_mipi_struct_init().
 */
#define HAL_VIC_DEFAULT_MIPI_CONFIG_INIT                                              \
    {                                                                                 \
        .ispx = ISP0, /* Default ISP instance. */                                     \
        .output_width = 640U, /* Output image width after crop. */                    \
        .output_height = 480U, /* Output image height after crop. */                  \
        .total_width = 640U, /* Total input line width before crop. */                \
        .hcrop_start_pixel = 0U, /* Horizontal crop start pixel. */                   \
        .vcrop_start_line = 0U, /* Vertical crop start line. */                       \
        .pixel_format = HAL_VIC_MIPI_PIXEL_FORMAT_RAW10, /* MIPI pixel format. */     \
        .data_type = HAL_VIC_MIPI_DATA_TYPE_RAW10, /* CSI-2 data type. */             \
        .sync_mode = HAL_VIC_MIPI_SYNC_MODE_HEADER, /* MIPI sync mode. */             \
        .start_delay = 0U, /* Sensor start delay. */                                  \
        .start_channel = HAL_VIC_MIPI_START_CHANNEL_0, /* Work start channel. */      \
        .sensor_frame_mode = HAL_VIC_MIPI_SENSOR_FRAME_MODE_LINEAR, /* Frame mode. */ \
        .enable_data_type_check = true, /* MIPI data-type check enable. */            \
        .enable_horizontal_compare = true, /* MIPI horizontal compare enable. */      \
        .enable_vertical_compare = false, /* MIPI vertical compare enable. */         \
        .common = HAL_VIC_DEFAULT_MIPI_COMMON_CONFIG_INIT,                            \
    }

/**
 * @brief BT656 input configuration.
 */
typedef struct {
    /** ISP register block pointer, for example `ISP0` or `ISP1`. */
    isp_regs_t *ispx;
    /** Output image width. */
    uint32_t width;
    /** Output image height. */
    uint32_t height;
    /** BT656 bus width. */
    hal_vic_bt656_bus_width_t bus_width;
    /** BT656 SAV/EAV order. */
    hal_vic_bt656_sync_order_t sync_order;
    /** YUV byte order. */
    hal_vic_yuv_order_t yuv_order;
    /** Start field, normally odd for progressive input. */
    hal_vic_field_t start_field;
    /** true to enable DVP/BT hcomp. */
    bool enable_hcomp;
    /** Shared route, delay, interrupt, and reset configuration. */
    hal_vic_common_config_t common;
} hal_vic_bt656_config_t;

/**
 * @brief SDK default VIC BT656 configuration initializer.
 * @note Users can edit this initializer to change the default values returned
 *       by hal_vic_bt656_struct_init().
 */
#define HAL_VIC_DEFAULT_BT656_CONFIG_INIT                                      \
    {                                                                          \
        .ispx = ISP0, /* Default ISP instance. */                              \
        .width = 640U, /* Output image width. */                               \
        .height = 480U, /* Output image height. */                             \
        .bus_width = HAL_VIC_BT656_BUS_WIDTH_8BIT, /* BT656 bus width. */      \
        .sync_order = HAL_VIC_BT656_SYNC_EAV_BEFORE_SAV, /* SAV/EAV order. */  \
        .yuv_order = HAL_VIC_YUV_ORDER_Y1_U0_Y0_V0, /* YUV byte order. */      \
        .start_field = HAL_VIC_FIELD_ODD, /* Start field. */                   \
        .enable_hcomp = false, /* BT656 horizontal compare enable. */          \
        .common = HAL_VIC_DEFAULT_BT656_COMMON_CONFIG_INIT,                    \
    }

/**
 * @brief One YCbCr color used by the VIC colorbar generator.
 */
typedef struct {
    /** Y component value. */
    uint8_t y;
    /** Cb component value. */
    uint8_t cb;
    /** Cr component value. */
    uint8_t cr;
} hal_vic_colorbar_color_t;

/**
 * @brief VIC BF colorbar configuration.
 * @note The BF colorbar is valid only for DVP/BT modes and replaces the input
 *       hsync, vsync, and data when enabled.
 */
typedef struct {
    /** ISP register block pointer, for example `ISP0` or `ISP1`. */
    isp_regs_t *ispx;
    /** true to generate frames continuously. */
    bool frame_infinite;
    /** Frame count used when frame_infinite is false. */
    uint32_t frame_count;
    /** Generated line interval. */
    uint32_t horizontal_blank;
    /** Generated frame interval. */
    uint32_t vertical_blank;
    /** Optional first-set colors for VIC_WHITE_BAR through VIC_MAGENTA_BAR. */
    hal_vic_colorbar_color_t colors[HAL_VIC_COLORBAR_COLOR_COUNT];
    /** Optional second-set colors for VIC_WHITE_BAR2 through VIC_MAGENTA_BAR2. */
    hal_vic_colorbar_color_t colors2[HAL_VIC_COLORBAR_COLOR_COUNT];
    /** true when colors[] and colors2[] contain values that should be written. */
    bool program_colors;
    /** true to only replace DVP data. false replaces sync and data. */
    bool replace_data_only;
} hal_vic_colorbar_config_t;

/** @brief SDK default VIC colorbar YCbCr color table. */
#define HAL_VIC_DEFAULT_COLORBAR_COLORS_INIT \
    {                                        \
        {0xEBU, 0x80U, 0x80U},               \
        {0x10U, 0x80U, 0x80U},               \
        {0x29U, 0xF0U, 0x6EU},               \
        {0x91U, 0x36U, 0x22U},               \
        {0x51U, 0x5AU, 0xF0U},               \
        {0xAAU, 0xA6U, 0x10U},               \
        {0xD2U, 0x10U, 0x92U},               \
        {0x6AU, 0xCAU, 0xDEU},               \
    }

/**
 * @brief SDK default VIC colorbar configuration initializer.
 * @note Users can edit this initializer to change the default values returned
 *       by hal_vic_colorbar_struct_init().
 */
#define HAL_VIC_DEFAULT_COLORBAR_CONFIG_INIT                                     \
    {                                                                            \
        .ispx = ISP0, /* Default ISP instance. */                                \
        .frame_infinite = true, /* Generate frames continuously. */              \
        .frame_count = 0U, /* Finite frame count. */                             \
        .horizontal_blank = 0U, /* Generated line interval. */                   \
        .vertical_blank = 0U, /* Generated frame interval. */                    \
        .colors = HAL_VIC_DEFAULT_COLORBAR_COLORS_INIT, /* First color set. */   \
        .colors2 = HAL_VIC_DEFAULT_COLORBAR_COLORS_INIT, /* Second color set. */ \
        .program_colors = true, /* Program default color tables. */              \
        .replace_data_only = false, /* Replace sync and data. */                 \
    }

/**
 * @brief Check whether an ISP instance pointer is supported by VIC HAL.
 * @param ispx ISP register block pointer.
 * @return true when `ispx` is `ISP0` or `ISP1`, otherwise false.
 */
/**
 * @brief Fill a VIC common configuration payload with SDK default values.
 * @param config VIC common configuration payload to fill.
 */
void hal_vic_common_struct_init(hal_vic_common_config_t *config);

/**
 * @brief Fill a VIC DVP configuration payload with SDK default values.
 * @param config DVP configuration payload to fill.
 * @note The caller can override fields in `config` before calling hal_vic_configure_dvp().
 */
void hal_vic_dvp_struct_init(hal_vic_dvp_config_t *config);

/**
 * @brief Fill a VIC MIPI configuration payload with SDK default values.
 * @param config MIPI configuration payload to fill.
 * @note This API does not initialize the external MIPI CSI or PHY block.
 */
void hal_vic_mipi_struct_init(hal_vic_mipi_config_t *config);

/**
 * @brief Fill a VIC BT656 configuration payload with SDK default values.
 * @param config BT656 configuration payload to fill.
 */
void hal_vic_bt656_struct_init(hal_vic_bt656_config_t *config);

/**
 * @brief Fill a VIC colorbar configuration payload with SDK default values.
 * @param config Colorbar configuration payload to fill.
 */
void hal_vic_colorbar_struct_init(hal_vic_colorbar_config_t *config);

/**
 * @brief Request VIC global reset and wait until hardware clears the reset bit.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @param timeout_ms Timeout in milliseconds. Zero selects HAL_VIC_DEFAULT_TIMEOUT_MS.
 * @return IM_OK on success, IM_ERR_TIMEOUT on timeout, otherwise an error code.
 */
error_code_t hal_vic_reset(isp_regs_t *ispx, uint32_t timeout_ms);

/**
 * @brief Request VIC register update.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_vic_apply_register_update(isp_regs_t *ispx);

/**
 * @brief Configure VIC for DVP input.
 * @param config DVP configuration payload.
 * @return IM_OK on success, otherwise an error code.
 * @note This API resets VIC, programs DVP registers, and applies one register update.
 */
error_code_t hal_vic_configure_dvp(const hal_vic_dvp_config_t *config);

/**
 * @brief Configure VIC for MIPI CSI input.
 * @param config MIPI configuration payload.
 * @return IM_OK on success, otherwise an error code.
 * @note The caller must initialize MIPI CSI and PHY blocks before starting the sensor stream.
 */
error_code_t hal_vic_configure_mipi(const hal_vic_mipi_config_t *config);

/**
 * @brief Configure VIC for BT656 input.
 * @param config BT656 configuration payload.
 * @return IM_OK on success, otherwise an error code.
 * @note This API resets VIC, programs BT656 registers, and applies one register update.
 */
error_code_t hal_vic_configure_bt656(const hal_vic_bt656_config_t *config);

/**
 * @brief Configure and enable the VIC BF colorbar generator.
 * @param config Colorbar configuration payload.
 * @return IM_OK on success, otherwise an error code.
 * @note The BF colorbar is intended for DVP or BT656 style input timing.
 *       When replace_data_only is false, the generated hsync, vsync, and data
 *       are used. When true, only DVP data is replaced.
 */
error_code_t hal_vic_configure_colorbar(const hal_vic_colorbar_config_t *config);

/**
 * @brief Disable the VIC BF colorbar generator.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_vic_disable_colorbar(isp_regs_t *ispx);

/**
 * @brief Start VIC capture work.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_vic_start(isp_regs_t *ispx);

/**
 * @brief Stop VIC capture work.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_vic_stop(isp_regs_t *ispx);

/**
 * @brief Enable the sensor MCLK used by one CIM/VIC camera port.
 * @param index CIM index. 0 selects CIM0 MCLK, 1 selects CIM1 MCLK.
 * @param clk_rate_hz Requested MCLK rate in Hz.
 * @return IM_OK on success, otherwise an error code.
 * @note This follows the old VIC camera clock ownership model: the VIC layer
 *       sets the CIM CGU rate, enables the selected CIM clock, then opens the
 *       shared CIM gate. The rate is reprogrammed even when the CIM clock is
 *       already running, so calling this once is enough to bring a reset-state
 *       CIM clock down to the requested rate.
 */
error_code_t hal_vic_camera_enable_sensor_mclk(uint32_t index, uint32_t clk_rate_hz);

/**
 * @brief Disable the sensor MCLK used by one CIM/VIC camera port.
 * @param index CIM index. 0 selects CIM0 MCLK, 1 selects CIM1 MCLK.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_vic_camera_disable_sensor_mclk(uint32_t index);

/**
 * @brief Read raw VIC interrupt status.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @param status_out Output raw VIC_INT_STA value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_vic_read_interrupt_status(const isp_regs_t *ispx, uint32_t *status_out);

/**
 * @brief Clear selected VIC interrupt status bits.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @param mask VIC interrupt mask. Use HAL_VIC_IRQ_* values.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_vic_clear_interrupt_status(isp_regs_t *ispx, uint32_t mask);

/**
 * @brief Read raw VIC work-state register.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @param state_out Output raw work-state value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_vic_read_work_state(const isp_regs_t *ispx, uint32_t *state_out);

/**
 * @brief Dump all named VIC registers with INFO log level.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @return IM_OK on success, otherwise an error code.
 * @note This API returns IM_ERR_UNSUPPORTED unless CONFIG_SDK_ENABLE_DEBUG_HELPERS
 *       and CONFIG_VIC_ENABLE_DEBUG_HELPERS are both enabled.
 */
error_code_t hal_vic_regs_dump(const isp_regs_t *ispx);

#ifdef __cplusplus
}
#endif

#endif /* HAL_VIC_H */
