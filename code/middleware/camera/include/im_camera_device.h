/**
 * @file im_camera_device.h
 * @brief Shared VIC camera device types and helpers.
 */
#ifndef IM_CAMERA_DEVICE_H
#define IM_CAMERA_DEVICE_H

#include <stddef.h>
#include <stdint.h>

#include "im_config.h"

#include "hal_isp_ae.h"
#include "hal_isp_dmsc.h"
#include "hal_isp_ipc.h"
#include "hal_isp_resp.h"
#include "hal_isp_top.h"
#include "hal_isp_wdma.h"
#include "hal_vic.h"
#if defined(CONFIG_DRIVER_CSI)
#include "hal_csi.h"
#include "hal_dphy_rx.h"
#endif
#include "im_check.h"
#include "im_error.h"
#include "im_types.h"
#include "lib/im_list.h"
#include "im_camera_vic.h"
#include "os/os.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CAMERA_INSTANCE_COUNT        2U
#define CAMERA_FRAME_BUFFER_COUNT    3U
#define CAMERA_ALIGN_SIZE            8U
#define CAMERA_FRAME_ALIGN_SIZE      4096U
#define CAMERA_WAIT_FRAME_TIMEOUT_MS 3000U

#if defined(CONFIG_DRIVER_CSI)
#define CAMERA_MIPI_RX_HAL_ENABLED 1
#else
#define CAMERA_MIPI_RX_HAL_ENABLED 0
#endif

typedef enum {
    CAMERA_FRAME_STATUS_FREE = 0U,
    CAMERA_FRAME_STATUS_TRANS,
    CAMERA_FRAME_STATUS_USABLE,
    CAMERA_FRAME_STATUS_USER,
} camera_frame_status_t;

typedef struct camera_frame camera_frame_t;

typedef struct {
    uint32_t width;
    uint32_t height;
    camera_pixel_format_t input_pixel_format;
    camera_pixel_format_t output_pixel_format;
    camera_yuv422_byte_order_t output_yuv422_byte_order;
    camera_input_type_t input_type;
    uint32_t line_length;
    uint32_t wdma_stride;
    uint32_t frame_size;
    uint32_t frame_align_size;
    uint32_t uv_data_offset;
    bool enable_chroma;
} camera_format_context_t;

typedef struct {
    camera_input_type_t input_type;
    union {
        hal_vic_dvp_config_t dvp;
        hal_vic_mipi_config_t mipi;
        hal_vic_bt656_config_t bt656;
    } input;
} camera_sensor_path_config_t;

typedef struct {
    hal_isp_top_config_t top;
    hal_isp_ipc_config_t ipc;
    hal_isp_dmsc_config_t dmsc;
    hal_isp_wdma_static_config_t wdma;
} camera_isp_pipeline_config_t;

typedef enum {
    CAMERA_DEVICE_STATE_UNINITIALIZED = 0U,
    CAMERA_DEVICE_STATE_INITIALIZED,
    CAMERA_DEVICE_STATE_READY,
    CAMERA_DEVICE_STATE_OPENED,
    CAMERA_DEVICE_STATE_STREAMING,
} camera_device_state_t;

struct camera_device {
    uint32_t index;
    isp_regs_t *isp;
#if defined(CONFIG_DRIVER_CSI)
    csi_regs_t *csi;
    dphy_rx_regs_t *dphy_rx;
#endif
    uint32_t irq_id;
    const char *irq_name;
    struct mutex lock;
    critical_thread_cond_t wait;
    camera_device_state_t state;
    camera_format_context_t format;
    camera_frame_t *frames;
    void *mem;
    uint32_t frame_count;
    struct list_head free_list;
    struct list_head usable_list;
    camera_frame_t *dma_frame;
    uint32_t available_frame_count;
    bool wait_timeout;
    bool drop_next_completed_frame;
    camera_frame_stats_t frame_stats;
    camera_sensor_attr_t sensor_attr;
    camera_sensor_path_config_t sensor_path;
    camera_isp_pipeline_config_t isp_pipeline;
    camera_sensor_ops_t sensor;
    bool is_registered;
};

/**
 * @brief Check whether a camera device is initialized.
 * @param dev Camera device object.
 * @return true when initialized, otherwise false.
 */
static inline bool camera_device_is_initialized(const camera_device_t *dev)
{
    return (dev != NULL) && (dev->state >= CAMERA_DEVICE_STATE_INITIALIZED);
}

/**
 * @brief Check whether a camera device is ready for open.
 * @param dev Camera device object.
 * @return true when sensor/config/buffers are ready, otherwise false.
 */
static inline bool camera_device_is_ready(const camera_device_t *dev)
{
    return (dev != NULL) && (dev->state >= CAMERA_DEVICE_STATE_READY);
}

/**
 * @brief Check whether a camera device has been opened.
 * @param dev Camera device object.
 * @return true when opened, otherwise false.
 */
static inline bool camera_device_is_opened(const camera_device_t *dev)
{
    return (dev != NULL) && (dev->state >= CAMERA_DEVICE_STATE_OPENED);
}

/**
 * @brief Check whether a camera device has buffers allocated.
 * @param dev Camera device object.
 * @return true when configured, otherwise false.
 */
static inline bool camera_device_is_configured(const camera_device_t *dev)
{
    return camera_device_is_ready(dev) && (dev->frames != NULL) && (dev->mem != NULL) &&
           (dev->frame_count != 0U);
}

/**
 * @brief Check whether a camera device is streaming.
 * @param dev Camera device object.
 * @return true when streaming, otherwise false.
 */
static inline bool camera_device_is_streaming(const camera_device_t *dev)
{
    return (dev != NULL) && (dev->state == CAMERA_DEVICE_STATE_STREAMING);
}

#ifdef __cplusplus
}
#endif

#endif /* IM_CAMERA_DEVICE_H */
