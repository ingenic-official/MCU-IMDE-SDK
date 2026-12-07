/**
 * @file im_camera_vic.c
 * @brief Public camera capture middleware APIs for the G32S10 VIC path.
 */
#include <stdint.h>
#include <string.h>

#include "im_config.h"

#include "hal_vic.h"
#if defined(CONFIG_DRIVER_CSI)
#include "hal_csi.h"
#include "hal_dphy_rx.h"
#endif
#include "hal_isp_clock.h"
#include "hal_isp_wdma.h"
#include "im_camera_config.h"
#include "im_camera_device.h"
#include "im_camera_frame.h"
#include "im_irq.h"
#include "im_log.h"
#include "im_time.h"

#define CAMERA_MIPI_RX_STOP_SETTLE_DELAY_US 1000U

typedef struct {
    isp_regs_t *isp;
#if defined(CONFIG_DRIVER_CSI)
    csi_regs_t *csi;
    dphy_rx_regs_t *dphy_rx;
#endif
    uint32_t irq_id;
    const char *irq_name;
} camera_hw_resource_t;

static const camera_hw_resource_t s_camera_resources[CAMERA_INSTANCE_COUNT] = {
    {
        .isp = ISP0,
#if defined(CONFIG_DRIVER_CSI)
        .csi = CSI0,
        .dphy_rx = DPHY_RX0,
#endif
        .irq_id = IRQ_ISP0,
        .irq_name = "VIC0",
    },
    {
        .isp = ISP1,
#if defined(CONFIG_DRIVER_CSI)
        .csi = NULL,
        .dphy_rx = NULL,
#endif
        .irq_id = IRQ_ISP1,
        .irq_name = "VIC1",
    },
};

static camera_device_t s_camera_devices[CAMERA_INSTANCE_COUNT];

static error_code_t camera_init(camera_device_t *dev);
static error_code_t camera_configure(camera_device_t *dev,
                                     camera_pixel_format_t output_pixel_format);
static error_code_t camera_wdma_stream_on_reset(isp_regs_t *ispx);
static error_code_t camera_configure_vic_input(camera_device_t *dev);
static error_code_t camera_configure_isp_pipeline(camera_device_t *dev);
static error_code_t camera_apply_saved_wdma_config(camera_device_t *dev);
static error_code_t camera_start_dvp_input(camera_device_t *dev);
static void camera_stop_dvp_input(camera_device_t *dev);
static error_code_t camera_start_mipi_input(camera_device_t *dev);
static void camera_stop_mipi_input(camera_device_t *dev);

static bool camera_index_is_valid(uint32_t index)
{
    return index < CAMERA_INSTANCE_COUNT;
}

static camera_device_t *camera_get_device(uint32_t index)
{
    if (!camera_index_is_valid(index)) {
        return NULL;
    }

    return &s_camera_devices[index];
}

camera_device_t *camera_detect(uint32_t index)
{
    camera_device_t *dev;

    dev = camera_get_device(index);
    if ((dev == NULL) || !dev->is_registered) {
        return NULL;
    }

    return dev;
}

error_code_t camera_register_device(uint32_t index,
                                    const camera_sensor_ops_t *sensor_ops,
                                    const camera_sensor_port_config_t *port_config)
{
    camera_device_t *dev;
    const camera_hw_resource_t *resource;
    error_code_t ret;

    IM_PARAM_CHECK(camera_index_is_valid(index));
    IM_PARAM_CHECK(sensor_ops != NULL);
    IM_PARAM_CHECK(sensor_ops->get_attr != NULL);
    IM_PARAM_CHECK(sensor_ops->stream_on != NULL);
    IM_PARAM_CHECK(port_config != NULL);

    dev = camera_get_device(index);
    if (dev->is_registered) {
        return IM_ERR_ALREADY_REGISTERED;
    }

    if (sensor_ops->init != NULL) {
        ret = sensor_ops->init(sensor_ops->user_ctx, port_config);
        if (ret != IM_OK) {
            return ret;
        }
    }

    resource = &s_camera_resources[index];
    *dev = (camera_device_t) {
        .index = index,
        .isp = resource->isp,
#if defined(CONFIG_DRIVER_CSI)
        .csi = resource->csi,
        .dphy_rx = resource->dphy_rx,
#endif
        .irq_id = resource->irq_id,
        .irq_name = resource->irq_name,
        .sensor = *sensor_ops,
        .is_registered = true,
    };

    return IM_OK;
}

static error_code_t camera_init(camera_device_t *dev)
{
    IM_PARAM_CHECK(dev != NULL);
    if (!dev->is_registered) {
        return IM_ERR_NOT_READY;
    }
    if (camera_device_is_initialized(dev)) {
        return IM_OK;
    }

    os_mutex_init(&dev->lock);
    os_critical_thread_cond_init(&dev->wait);
    INIT_LIST_HEAD(&dev->free_list);
    INIT_LIST_HEAD(&dev->usable_list);
    dev->state = CAMERA_DEVICE_STATE_INITIALIZED;
    return IM_OK;
}

error_code_t camera_open(camera_device_t *dev)
{
    camera_sensor_attr_t sensor_attr;
    error_code_t ret;

    IM_PARAM_CHECK(dev != NULL);
    if (!dev->is_registered) {
        return IM_ERR_NOT_READY;
    }
    if (camera_device_is_opened(dev)) {
        return IM_OK;
    }
    if (camera_device_is_initialized(dev)) {
        return IM_ERR_BUSY;
    }

    ret = hal_isp_clock_enable();
    if (ret != IM_OK) {
        IM_LOGE("camera[%u]: ISP clock enable failed ret=%d",
                (unsigned int)dev->index, (int)ret);
        return ret;
    }

    ret = camera_init(dev);
    if (ret != IM_OK) {
        (void)hal_isp_clock_disable();
        return ret;
    }

    ret = camera_prepare_sensor_attr(&dev->sensor, &sensor_attr);
    if (ret != IM_OK) {
        camera_close(dev);
        return ret;
    }

    os_mutex_lock(&dev->lock);
    dev->sensor_attr = sensor_attr;
    os_mutex_unlock(&dev->lock);

    ret = camera_configure(dev, sensor_attr.output_pixel_format);
    if (ret != IM_OK) {
        camera_close(dev);
        return ret;
    }
    if (dev->isp == NULL) {
        camera_close(dev);
        return IM_ERR_UNSUPPORTED;
    }

    os_mutex_lock(&dev->lock);
    if (!camera_sensor_attr_is_valid(&dev->sensor_attr) || !camera_device_is_configured(dev)) {
        os_mutex_unlock(&dev->lock);
        camera_close(dev);
        return IM_ERR_NOT_READY;
    }

    ret = IM_OK;
    if (dev->sensor.power_on != NULL) {
        ret = dev->sensor.power_on(dev->sensor.user_ctx);
    }
    if (ret == IM_OK) {
        dev->state = CAMERA_DEVICE_STATE_OPENED;
    }
    os_mutex_unlock(&dev->lock);
    if (ret != IM_OK) {
        camera_close(dev);
        return ret;
    }

    return IM_OK;
}

error_code_t camera_set_format(camera_device_t *dev,
                               camera_pixel_format_t output_pixel_format)
{
    error_code_t ret;

    IM_PARAM_CHECK(dev != NULL);
    if (!camera_device_is_initialized(dev)) {
        return IM_ERR_NOT_READY;
    }
    if (dev->isp == NULL) {
        return IM_ERR_UNSUPPORTED;
    }

    os_mutex_lock(&dev->lock);
    if (camera_device_is_streaming(dev)) {
        os_mutex_unlock(&dev->lock);
        return IM_ERR_BUSY;
    }
    if (dev->format.output_pixel_format == output_pixel_format) {
        os_mutex_unlock(&dev->lock);
        return IM_OK;
    }

    if (camera_device_is_ready(dev)) {
        (void)sys_irq_release(dev->irq_id);
    }
    camera_release_buffers(dev);

    ret = camera_prepare_config(&dev->sensor_attr,
                                output_pixel_format,
                                &dev->format,
                                &dev->sensor_path,
                                &dev->isp_pipeline);
    if (ret == IM_OK) {
        ret = camera_allocate_buffers(dev, &dev->format);
    }
    if (ret == IM_OK) {
        ret = sys_irq_request(dev->irq_id, camera_irq_handler, dev->irq_name, dev);
    }
    if (ret != IM_OK) {
        camera_release_buffers(dev);
    }

    os_mutex_unlock(&dev->lock);
    return ret;
}

void camera_close(camera_device_t *dev)
{
    if (dev == NULL) {
        return;
    }
    if (!camera_device_is_initialized(dev)) {
        return;
    }

    os_mutex_lock(&dev->lock);
    if (camera_device_is_streaming(dev)) {
        (void)sys_irq_disable(dev->irq_id);
        (void)hal_isp_wdma_reset(dev->isp);
        camera_stop_dvp_input(dev);
        camera_stop_mipi_input(dev);
        dev->state = CAMERA_DEVICE_STATE_OPENED;
    }
    if (camera_device_is_ready(dev)) {
        (void)sys_irq_release(dev->irq_id);
    }
    if (camera_device_is_opened(dev) && (dev->sensor.power_off != NULL)) {
        dev->sensor.power_off(dev->sensor.user_ctx);
    }
    camera_release_buffers(dev);
    (void)hal_isp_clock_disable();
    memset(&dev->sensor_attr, 0, sizeof(dev->sensor_attr));
    dev->state = CAMERA_DEVICE_STATE_UNINITIALIZED;
    os_mutex_unlock(&dev->lock);
    os_mutex_uninit(&dev->lock);
}

error_code_t camera_set_fps(camera_device_t *dev, uint32_t fps)
{
    error_code_t ret;

    IM_PARAM_CHECK(dev != NULL);
    IM_PARAM_CHECK(fps != 0U);
    if (!camera_device_is_initialized(dev)) {
        return IM_ERR_NOT_READY;
    }

    os_mutex_lock(&dev->lock);
    if (dev->sensor.set_fps == NULL) {
        os_mutex_unlock(&dev->lock);
        return IM_ERR_NOT_READY;
    }

    ret = dev->sensor.set_fps(dev->sensor.user_ctx, fps);
    os_mutex_unlock(&dev->lock);

    return ret;
}

error_code_t camera_get_fps(camera_device_t *dev, uint32_t *fps_out)
{
    error_code_t ret;

    IM_PARAM_CHECK(dev != NULL);
    IM_PARAM_CHECK(fps_out != NULL);
    if (!camera_device_is_initialized(dev)) {
        return IM_ERR_NOT_READY;
    }

    os_mutex_lock(&dev->lock);
    if (dev->sensor.get_fps == NULL) {
        os_mutex_unlock(&dev->lock);
        return IM_ERR_NOT_READY;
    }

    ret = dev->sensor.get_fps(dev->sensor.user_ctx, fps_out);
    os_mutex_unlock(&dev->lock);

    return ret;
}

error_code_t camera_set_gain(camera_device_t *dev, uint32_t gain)
{
    error_code_t ret;

    IM_PARAM_CHECK(dev != NULL);
    if (!camera_device_is_initialized(dev)) {
        return IM_ERR_NOT_READY;
    }

    os_mutex_lock(&dev->lock);
    if (dev->sensor.set_gain == NULL) {
        os_mutex_unlock(&dev->lock);
        return IM_ERR_NOT_READY;
    }

    ret = dev->sensor.set_gain(dev->sensor.user_ctx, gain);
    os_mutex_unlock(&dev->lock);

    return ret;
}

error_code_t camera_get_gain(camera_device_t *dev, uint32_t *gain_out)
{
    error_code_t ret;

    IM_PARAM_CHECK(dev != NULL);
    IM_PARAM_CHECK(gain_out != NULL);
    if (!camera_device_is_initialized(dev)) {
        return IM_ERR_NOT_READY;
    }

    os_mutex_lock(&dev->lock);
    if (dev->sensor.get_gain == NULL) {
        os_mutex_unlock(&dev->lock);
        return IM_ERR_NOT_READY;
    }

    ret = dev->sensor.get_gain(dev->sensor.user_ctx, gain_out);
    os_mutex_unlock(&dev->lock);

    return ret;
}

error_code_t camera_set_exposure(camera_device_t *dev, uint32_t exposure)
{
    error_code_t ret;

    IM_PARAM_CHECK(dev != NULL);
    if (!camera_device_is_initialized(dev)) {
        return IM_ERR_NOT_READY;
    }

    os_mutex_lock(&dev->lock);
    if (dev->sensor.set_exposure == NULL) {
        os_mutex_unlock(&dev->lock);
        return IM_ERR_NOT_READY;
    }

    ret = dev->sensor.set_exposure(dev->sensor.user_ctx, exposure);
    os_mutex_unlock(&dev->lock);

    return ret;
}

error_code_t camera_get_exposure(camera_device_t *dev, uint32_t *exposure_out)
{
    error_code_t ret;

    IM_PARAM_CHECK(dev != NULL);
    IM_PARAM_CHECK(exposure_out != NULL);
    if (!camera_device_is_initialized(dev)) {
        return IM_ERR_NOT_READY;
    }

    os_mutex_lock(&dev->lock);
    if (dev->sensor.get_exposure == NULL) {
        os_mutex_unlock(&dev->lock);
        return IM_ERR_NOT_READY;
    }

    ret = dev->sensor.get_exposure(dev->sensor.user_ctx, exposure_out);
    os_mutex_unlock(&dev->lock);

    return ret;
}

static error_code_t camera_configure(camera_device_t *dev,
                                     camera_pixel_format_t output_pixel_format)
{
    error_code_t ret;

    IM_PARAM_CHECK(dev != NULL);
    if (!camera_device_is_initialized(dev)) {
        return IM_ERR_NOT_READY;
    }
    if (dev->isp == NULL) {
        return IM_ERR_UNSUPPORTED;
    }

    os_mutex_lock(&dev->lock);
    if (camera_device_is_streaming(dev)) {
        os_mutex_unlock(&dev->lock);
        return IM_ERR_BUSY;
    }

    if (dev->state != CAMERA_DEVICE_STATE_INITIALIZED) {
        os_mutex_unlock(&dev->lock);
        return IM_ERR_BUSY;
    }

    if (!camera_sensor_attr_is_valid(&dev->sensor_attr)) {
        os_mutex_unlock(&dev->lock);
        return IM_ERR_NOT_READY;
    }

    camera_release_buffers(dev);

    ret = camera_prepare_config(&dev->sensor_attr,
                                output_pixel_format,
                                &dev->format,
                                &dev->sensor_path,
                                &dev->isp_pipeline);
    if (ret != IM_OK) {
        os_mutex_unlock(&dev->lock);
        return ret;
    }

    ret = camera_allocate_buffers(dev, &dev->format);
    if (ret == IM_OK) {
        ret = sys_irq_request(dev->irq_id, camera_irq_handler, dev->irq_name, dev);
    }

    if (ret != IM_OK) {
        camera_release_buffers(dev);
    } else {
        dev->state = CAMERA_DEVICE_STATE_READY;
    }

    os_mutex_unlock(&dev->lock);
    return ret;
}

error_code_t camera_start(camera_device_t *dev)
{
    error_code_t ret;
    bool mipi_started = false;
    bool streaming_state_set = false;

    IM_PARAM_CHECK(dev != NULL);
    if (!camera_device_is_configured(dev)) {
        return IM_ERR_NOT_READY;
    }

    os_mutex_lock(&dev->lock);
    if (camera_device_is_streaming(dev)) {
        os_mutex_unlock(&dev->lock);
        return IM_OK;
    }
    if (!camera_device_is_opened(dev)) {
        os_mutex_unlock(&dev->lock);
        return IM_ERR_NOT_READY;
    }

    camera_reset_lists(dev);
    ret = IM_OK;
    if (dev->sensor_path.input_type == CAMERA_INPUT_DVP &&
        dev->sensor.enable_pclk != NULL) {
        ret = dev->sensor.enable_pclk(dev->sensor.user_ctx);
    }
    if (ret == IM_OK) {
        ret = camera_configure_isp_pipeline(dev);
    }
    if (ret == IM_OK) {
        ret = camera_configure_resp(dev);
    }
    if (ret == IM_OK) {
        ret = camera_configure_vic_input(dev);
    }
    if (ret == IM_OK) {
        ret = camera_wdma_stream_on_reset(dev->isp);
    }
    if (ret == IM_OK) {
        ret = camera_apply_saved_wdma_config(dev);
    }
    if (ret == IM_OK) {
        ret = camera_prime_wdma(dev);
    }
    if (ret == IM_OK) {
        switch (dev->sensor_path.input_type) {
        case CAMERA_INPUT_DVP:
            /* Arm the capture interrupt before enabling the sensor output. */
            break;
        case CAMERA_INPUT_MIPI:
            ret = camera_start_mipi_input(dev);
            mipi_started = ret == IM_OK;
            break;
        case CAMERA_INPUT_BT656:
            /*
             * BT656 has no separate sensor/receiver start sequence here. Its
             * VIC input path is configured above; the common WDMA setup above
             * starts frame capture.
             */
            break;
        default:
            ret = IM_ERR_INVALID_PARAM;
            break;
        }
    }
    if (ret == IM_OK) {
        dev->state = CAMERA_DEVICE_STATE_STREAMING;
        streaming_state_set = true;
    }
    if (ret == IM_OK) {
        ret = sys_irq_enable(dev->irq_id);
    }
    if (ret == IM_OK && dev->sensor_path.input_type == CAMERA_INPUT_DVP) {
        ret = camera_start_dvp_input(dev);
    }
    if (ret != IM_OK) {
        if (dev->sensor_path.input_type == CAMERA_INPUT_DVP) {
            (void)sys_irq_disable(dev->irq_id);
            camera_stop_dvp_input(dev);
        }
        if (mipi_started) {
            camera_stop_mipi_input(dev);
        }
        if (streaming_state_set) {
            dev->state = CAMERA_DEVICE_STATE_OPENED;
        }
        (void)hal_isp_wdma_reset(dev->isp);
        camera_reset_lists(dev);
    }

    os_mutex_unlock(&dev->lock);
    return ret;
}

error_code_t camera_stop(camera_device_t *dev)
{
    IM_PARAM_CHECK(dev != NULL);
    if (!camera_device_is_initialized(dev)) {
        return IM_ERR_NOT_READY;
    }

    os_mutex_lock(&dev->lock);
    if (camera_device_is_streaming(dev)) {
        (void)sys_irq_disable(dev->irq_id);
        (void)hal_isp_wdma_reset(dev->isp);
        camera_stop_dvp_input(dev);
        camera_stop_mipi_input(dev);
        dev->state = CAMERA_DEVICE_STATE_OPENED;
        camera_reset_lists(dev);
        os_critical_thread_cond_broadcast(&dev->wait);
    }
    os_mutex_unlock(&dev->lock);

    return IM_OK;
}

void *camera_wait_frame(camera_device_t *dev, uint32_t timeout_ms)
{
    camera_frame_info_t frame;

    if (dev == NULL) {
        return NULL;
    }
    if (!camera_device_is_streaming(dev)) {
        return NULL;
    }

    if (camera_dequeue_frame(dev, &frame, timeout_ms) != IM_OK) {
        return NULL;
    }

    return frame.vaddr;
}

error_code_t camera_wait_frame_info(camera_device_t *dev,
                                    camera_frame_info_t *frame_out,
                                    uint32_t timeout_ms)
{
    IM_PARAM_CHECK(dev != NULL);
    IM_PARAM_CHECK(frame_out != NULL);
    if (!camera_device_is_streaming(dev)) {
        return IM_ERR_NOT_READY;
    }

    return camera_dequeue_frame(dev, frame_out, timeout_ms);
}

error_code_t camera_put_frame(camera_device_t *dev, void *buffer)
{
    IM_PARAM_CHECK(dev != NULL);
    IM_PARAM_CHECK(buffer != NULL);
    return camera_enqueue_buffer(dev, buffer);
}
/* pipeline helpers */

static error_code_t camera_wdma_stream_on_reset(isp_regs_t *ispx)
{
    return hal_isp_wdma_reset(ispx);
}

static error_code_t camera_mipi_rx_start(camera_device_t *dev)
{
#if CAMERA_MIPI_RX_HAL_ENABLED
    hal_csi_config_t csi_config;
    hal_dphy_rx_mipi_config_t dphy_rx_config;
    const camera_mipi_input_config_t *mipi;
    csi_regs_t *csix;
    dphy_rx_regs_t *phyx;
    error_code_t ret;

    IM_PARAM_CHECK(dev != NULL);
    csix = dev->csi;
    phyx = dev->dphy_rx;
    if ((csix == NULL) || (phyx == NULL)) {
        return IM_ERR_UNSUPPORTED;
    }

    mipi = &dev->sensor_attr.input.bus.mipi;
    ret = camera_prepare_mipi_rx_config(mipi, &csi_config, &dphy_rx_config);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_csi_init(csix, &csi_config);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_dphy_rx_configure_mipi(phyx, &dphy_rx_config);
    if (ret != IM_OK) {
        hal_csi_deinit(csix);
        return ret;
    }

    ret = hal_csi_wait_lanes_stop(csix);
    if (ret != IM_OK) {
        IM_LOGW("VIC camera MIPI: lanes not stopped before sensor stream ret=%d", (int)ret);
    }

    return IM_OK;
#else
    (void)dev;
    return IM_ERR_UNSUPPORTED;
#endif
}

static void camera_mipi_rx_stop(camera_device_t *dev)
{
#if CAMERA_MIPI_RX_HAL_ENABLED
    csi_regs_t *csix;
    dphy_rx_regs_t *phyx;

    if ((dev == NULL) || (dev->sensor_path.input_type != CAMERA_INPUT_MIPI)) {
        return;
    }

    csix = dev->csi;
    phyx = dev->dphy_rx;
    if ((csix == NULL) || (phyx == NULL)) {
        return;
    }

    (void)hal_dphy_rx_shutdown(phyx);
    hal_csi_deinit(csix);
#else
    (void)dev;
#endif
}

static error_code_t camera_configure_vic_input(camera_device_t *dev)
{
    isp_regs_t *ispx = dev->isp;

    switch (dev->sensor_path.input_type) {
    case CAMERA_INPUT_DVP: {
        hal_vic_dvp_config_t dvp_config = dev->sensor_path.input.dvp;

        dvp_config.ispx = ispx;
        dvp_config.width = dev->format.width;
        dvp_config.height = dev->format.height;
        return hal_vic_configure_dvp(&dvp_config);
    }

    case CAMERA_INPUT_MIPI: {
        hal_vic_mipi_config_t mipi_config = dev->sensor_path.input.mipi;

        mipi_config.ispx = ispx;
        mipi_config.output_width = dev->format.width;
        mipi_config.output_height = dev->format.height;
        if (mipi_config.total_width < dev->format.width) {
            mipi_config.total_width = dev->format.width;
        }
        return hal_vic_configure_mipi(&mipi_config);
    }

    case CAMERA_INPUT_BT656: {
        hal_vic_bt656_config_t bt656_config = dev->sensor_path.input.bt656;

        bt656_config.ispx = ispx;
        bt656_config.width = dev->format.width;
        bt656_config.height = dev->format.height;
        return hal_vic_configure_bt656(&bt656_config);
    }

    default:
        return IM_ERR_INVALID_PARAM;
    }
}

static error_code_t camera_configure_isp_pipeline(camera_device_t *dev)
{
    hal_isp_top_config_t top_config = dev->isp_pipeline.top;
    hal_isp_ipc_config_t ipc_config = dev->isp_pipeline.ipc;
    isp_regs_t *ispx = dev->isp;
    error_code_t ret;

    top_config.ispx = ispx;
    top_config.width = dev->format.width;
    top_config.height = dev->format.height;
    ret = hal_isp_top_configure(&top_config);
    if (ret != IM_OK) {
        return ret;
    }

    /* The legacy camera path only controls DMSC through TOP bypass. */

    ipc_config.ispx = ispx;
    ret = hal_isp_ipc_configure(&ipc_config);
    if (ret != IM_OK) {
        return ret;
    }

    return IM_OK;
}

static error_code_t camera_apply_saved_wdma_config(camera_device_t *dev)
{
    hal_isp_wdma_config_t wdma_config;

    hal_isp_wdma_struct_init(&wdma_config);
    wdma_config.ispx = dev->isp;
    wdma_config.static_config = dev->isp_pipeline.wdma;

    return hal_isp_wdma_configure(&wdma_config);
}

static error_code_t camera_start_dvp_input(camera_device_t *dev)
{
    error_code_t ret;

    if (dev->sensor.stream_on == NULL) {
        return IM_ERR_NOT_READY;
    }

    if (dev->sensor.enable_pclk == NULL) {
        ret = dev->sensor.stream_on(dev->sensor.user_ctx);
        if (ret != IM_OK) {
            return ret;
        }

        ret = hal_vic_start(dev->isp);
        if (ret != IM_OK && dev->sensor.stream_off != NULL) {
            dev->sensor.stream_off(dev->sensor.user_ctx);
        }
        return ret;
    }

    ret = hal_vic_start(dev->isp);
    if (ret != IM_OK) {
        return ret;
    }

    return dev->sensor.stream_on(dev->sensor.user_ctx);
}

static void camera_stop_dvp_input(camera_device_t *dev)
{
    if (dev->sensor_path.input_type != CAMERA_INPUT_DVP) {
        return;
    }

    (void)hal_vic_stop(dev->isp);

    if (dev->sensor.stream_off != NULL) {
        dev->sensor.stream_off(dev->sensor.user_ctx);
    }
}

static error_code_t camera_start_mipi_input(camera_device_t *dev)
{
    error_code_t ret;

    if (dev->sensor.stream_on == NULL) {
        return IM_ERR_NOT_READY;
    }
    ret = camera_mipi_rx_start(dev);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_vic_start(dev->isp);
    if (ret != IM_OK) {
        camera_mipi_rx_stop(dev);
        return ret;
    }

    ret = dev->sensor.stream_on(dev->sensor.user_ctx);
    if (ret != IM_OK) {
        (void)hal_vic_stop(dev->isp);
        sys_time_delay_us(CAMERA_MIPI_RX_STOP_SETTLE_DELAY_US);
        camera_mipi_rx_stop(dev);
        return ret;
    }
    return IM_OK;
}

static void camera_stop_mipi_input(camera_device_t *dev)
{
    if (dev->sensor_path.input_type != CAMERA_INPUT_MIPI) {
        return;
    }

    (void)hal_vic_stop(dev->isp);
    sys_time_delay_us(CAMERA_MIPI_RX_STOP_SETTLE_DELAY_US);
    camera_mipi_rx_stop(dev);

    if (dev->sensor.stream_off != NULL) {
        dev->sensor.stream_off(dev->sensor.user_ctx);
    }
}

/* diag helpers */

uint32_t camera_get_available_frame_count(camera_device_t *dev)
{
    uint32_t count;

    if (dev == NULL) {
        return 0U;
    }
    os_enter_critical();
    count = dev->available_frame_count;
    os_exit_critical();

    return count;
}

bool camera_is_streaming(camera_device_t *dev)
{
    bool is_streaming;

    if (dev == NULL) {
        return false;
    }
    os_enter_critical();
    is_streaming = camera_device_is_streaming(dev);
    os_exit_critical();

    return is_streaming;
}

error_code_t camera_get_frame_error(camera_device_t *dev)
{
    error_code_t ret;

    IM_PARAM_CHECK(dev != NULL);
    os_enter_critical();
    if (dev->wait_timeout) {
        ret = IM_ERR_TIMEOUT;
    } else if (!camera_device_is_configured(dev) || !camera_device_is_streaming(dev)) {
        ret = IM_ERR_NOT_READY;
    } else {
        ret = IM_OK;
    }
    os_exit_critical();

    return ret;
}

error_code_t camera_get_status(camera_device_t *dev, camera_status_t *status_out)
{
    IM_PARAM_CHECK(dev != NULL);
    IM_PARAM_CHECK(status_out != NULL);
    os_enter_critical();
    memset(status_out, 0, sizeof(*status_out));
    status_out->width = dev->format.width;
    status_out->height = dev->format.height;
    status_out->pixel_format = dev->format.output_pixel_format;
    status_out->yuv422_byte_order = dev->format.output_yuv422_byte_order;
    status_out->line_length = dev->format.line_length;
    status_out->frame_size = dev->format.frame_size;
    status_out->frame_align_size = dev->format.frame_align_size;
    status_out->uv_data_offset = dev->format.uv_data_offset;
    status_out->frame_count = dev->frame_count;
    status_out->mapped_mem = dev->mem;
    status_out->paddr = camera_get_buffer_phys_base(dev);
    os_exit_critical();

    return IM_OK;
}

error_code_t camera_get_frame_stats(camera_device_t *dev, camera_frame_stats_t *stats_out)
{
    IM_PARAM_CHECK(dev != NULL);
    IM_PARAM_CHECK(stats_out != NULL);
    os_enter_critical();
    *stats_out = dev->frame_stats;
    os_exit_critical();

    return IM_OK;
}
