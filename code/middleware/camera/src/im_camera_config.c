/**
 * @file im_camera_config.c
 * @brief VIC camera middleware config validation and HAL config conversion.
 */
#include <string.h>

#include "hal_vic.h"
#include "im_camera_config.h"
#include "im_camera_ae.h"
#include "im_camera_frame.h"
#include "im_utils.h"

/* RESP helpers */

error_code_t camera_configure_resp(camera_device_t *dev)
{
    hal_isp_resp_config_t resp_config;
    isp_regs_t *ispx = dev->isp;

    hal_isp_resp_struct_init(&resp_config);
    resp_config.ispx = ispx;
    resp_config.enable_events.common0 = HAL_ISP_RESP_COMMON0_GPL_WDMA_DONE |
                                        HAL_ISP_RESP_COMMON0_AE_STATIC_DONE;
    resp_config.cpu_events.common0 = HAL_ISP_RESP_COMMON0_GPL_WDMA_DONE |
                                     HAL_ISP_RESP_COMMON0_AE_STATIC_DONE;
    resp_config.clear_all_before_enable = true;

    return hal_isp_resp_configure(&resp_config);
}

static bool camera_vic_status_has_frame_error(uint32_t vic_status)
{
    const uint32_t frame_error_mask =
        HAL_VIC_IRQ_ASFIFO_OVERFLOW |
        HAL_VIC_IRQ_HORIZONTAL_ERROR |
        HAL_VIC_IRQ_VERTICAL_ERROR |
        HAL_VIC_IRQ_HVF_ERROR |
        HAL_VIC_IRQ_DVP_HCOMP_ERROR |
        HAL_VIC_IRQ_IMAGE_FIFO_OVERFLOW |
        HAL_VIC_IRQ_MIPI_HCOMP_ERROR |
        HAL_VIC_IRQ_MIPI_VCOMP_ERROR;

    return (vic_status & frame_error_mask) != 0U;
}

#if defined(CONFIG_DRIVER_CSI)
static bool camera_csi_status_has_frame_error(const camera_device_t *dev)
{
    hal_csi_state_t csi_state;

    if ((dev == NULL) ||
        (dev->sensor_path.input_type != CAMERA_INPUT_MIPI) ||
        (dev->csi == NULL)) {
        return false;
    }

    if (hal_csi_get_status(dev->csi, &csi_state) != IM_OK) {
        return false;
    }

    return csi_state.has_pending_errors;
}
#endif

static void camera_dispatch_resp_events(camera_device_t *dev,
                                        const hal_isp_resp_pending_t *pending,
                                        bool frame_error_detected)
{
    bool drop_completed_frame;

    if (!pending->has_pending) {
        if (frame_error_detected) {
            dev->drop_next_completed_frame = true;
        }
        return;
    }

    if (frame_error_detected) {
        dev->drop_next_completed_frame = true;
    }

    if (pending->common0.gpl_wdma_done) {
        drop_completed_frame = dev->drop_next_completed_frame;
        dev->drop_next_completed_frame = false;
        camera_handle_wdma_done(dev, drop_completed_frame);
    }

    if (pending->common0.ae_static_done) {
        im_camera_ae_isr();
    }
}

void camera_irq_handler(uint32_t irq_id, void *user_ctx)
{
    camera_device_t *dev = (camera_device_t *)user_ctx;
    hal_isp_resp_pending_t pending;
    isp_regs_t *ispx;
    uint32_t vic_status;
    bool frame_error_detected;

    (void)irq_id;

    if (dev == NULL) {
        return;
    }
    ispx = dev->isp;
    vic_status = 0U;

    /*
     * Match the legacy combined VIC ISR order: clear front-end VIC pending
     * sources first, then dispatch RESP events such as GPL_WDMA_DONE.
     */
    if (hal_vic_read_interrupt_status(ispx, &vic_status) == IM_OK) {
        if (vic_status != 0U) {
            (void)hal_vic_clear_interrupt_status(ispx, vic_status);
        }
    }
    frame_error_detected = camera_vic_status_has_frame_error(vic_status);
#if defined(CONFIG_DRIVER_CSI)
    frame_error_detected = frame_error_detected ||
                           camera_csi_status_has_frame_error(dev);
#endif

    if (hal_isp_resp_read_pending(ispx, &pending) != IM_OK) {
        return;
    }

    camera_dispatch_resp_events(dev, &pending, frame_error_detected);
    (void)hal_isp_resp_clear_pending(ispx, &pending);
}

/* config helpers */

static bool camera_mipi_input_config_is_valid(const camera_mipi_input_config_t *mipi)
{
    return (mipi != NULL) && (mipi->lane_count != 0U) && (mipi->lane_rate_hz != 0U);
}

static bool camera_wdma_config_is_dual_channel(hal_isp_wdma_dump_data_type_t dump_data_type)
{
    switch (dump_data_type) {
    case HAL_ISP_WDMA_DUMP_DATA_TYPE_YUV420_DUAL:
    case HAL_ISP_WDMA_DUMP_DATA_TYPE_DOL_RAW16_DUAL:
    case HAL_ISP_WDMA_DUMP_DATA_TYPE_YUV422_DUAL:
        return true;
    default:
        return false;
    }
}

static hal_vic_yuv_order_t camera_to_hal_dvp_yuv_order(
    camera_dvp_yuv_order_t order)
{
    switch (order) {
    case CAMERA_DVP_YUV_ORDER_Y1_V0_Y0_U0:
        return HAL_VIC_YUV_ORDER_Y1_V0_Y0_U0;
    case CAMERA_DVP_YUV_ORDER_U0_Y1_V0_Y0:
        return HAL_VIC_YUV_ORDER_U0_Y1_V0_Y0;
    case CAMERA_DVP_YUV_ORDER_V0_Y1_U0_Y0:
        return HAL_VIC_YUV_ORDER_V0_Y1_U0_Y0;
    case CAMERA_DVP_YUV_ORDER_Y1_U0_Y0_V0:
    default:
        return HAL_VIC_YUV_ORDER_Y1_U0_Y0_V0;
    }
}

static hal_vic_polarity_t camera_to_hal_polarity(camera_signal_polarity_t polarity)
{
    return polarity == CAMERA_SIGNAL_ACTIVE_LOW ? HAL_VIC_POLARITY_ACTIVE_LOW :
           HAL_VIC_POLARITY_ACTIVE_HIGH;
}

static hal_vic_dvp_timing_mode_t camera_to_hal_dvp_timing(camera_dvp_timing_t timing)
{
    switch (timing) {
    case CAMERA_DVP_TIMING_HSYNC:
        return HAL_VIC_DVP_TIMING_MODE_HSYNC;
    case CAMERA_DVP_TIMING_SONY:
        return HAL_VIC_DVP_TIMING_MODE_SONY;
    case CAMERA_DVP_TIMING_HREF:
    default:
        return HAL_VIC_DVP_TIMING_MODE_HREF;
    }
}

static hal_vic_dvp_sample_edge_t camera_to_hal_dvp_sample_edge(
    camera_dvp_sample_edge_t sample_edge)
{
    return sample_edge == CAMERA_DVP_SAMPLE_FALLING_EDGE ? HAL_VIC_DVP_SAMPLE_FALLING_EDGE :
           HAL_VIC_DVP_SAMPLE_RISING_EDGE;
}

static hal_vic_dvp_data_format_t camera_to_hal_dvp_data_format(uint32_t pixel_format)
{
    switch (pixel_format) {
    case CAMERA_PIXEL_FORMAT_RAW10:
        return HAL_VIC_DVP_DATA_FORMAT_RAW10;
    case CAMERA_PIXEL_FORMAT_RAW12:
        return HAL_VIC_DVP_DATA_FORMAT_RAW12;
    case CAMERA_PIXEL_FORMAT_YUV422:
    case CAMERA_PIXEL_FORMAT_NV12:
        return HAL_VIC_DVP_DATA_FORMAT_YUV422_8BIT;
    case CAMERA_PIXEL_FORMAT_RAW8:
    case CAMERA_PIXEL_FORMAT_GREY:
    default:
        return HAL_VIC_DVP_DATA_FORMAT_RAW8;
    }
}

static hal_vic_mipi_pixel_format_t camera_to_hal_mipi_pixel_format(uint32_t pixel_format)
{
    switch (pixel_format) {
    case CAMERA_PIXEL_FORMAT_RAW10:
        return HAL_VIC_MIPI_PIXEL_FORMAT_RAW10;
    case CAMERA_PIXEL_FORMAT_RAW12:
        return HAL_VIC_MIPI_PIXEL_FORMAT_RAW12;
    case CAMERA_PIXEL_FORMAT_YUV422:
        return HAL_VIC_MIPI_PIXEL_FORMAT_YUV422;
    case CAMERA_PIXEL_FORMAT_RAW8:
    case CAMERA_PIXEL_FORMAT_GREY:
    case CAMERA_PIXEL_FORMAT_NV12:
    default:
        return HAL_VIC_MIPI_PIXEL_FORMAT_RAW8;
    }
}

static hal_vic_mipi_data_type_t camera_to_hal_mipi_data_type(uint32_t pixel_format)
{
    switch (pixel_format) {
    case CAMERA_PIXEL_FORMAT_RAW10:
        return HAL_VIC_MIPI_DATA_TYPE_RAW10;
    case CAMERA_PIXEL_FORMAT_RAW12:
        return HAL_VIC_MIPI_DATA_TYPE_RAW12;
    case CAMERA_PIXEL_FORMAT_YUV422:
        return HAL_VIC_MIPI_DATA_TYPE_YUV422_8BIT;
    case CAMERA_PIXEL_FORMAT_RAW8:
    case CAMERA_PIXEL_FORMAT_GREY:
    case CAMERA_PIXEL_FORMAT_NV12:
    default:
        return HAL_VIC_MIPI_DATA_TYPE_RAW8;
    }
}

static hal_isp_top_data_type_t camera_to_hal_top_data_type(uint32_t pixel_format)
{
    switch (pixel_format) {
    case CAMERA_PIXEL_FORMAT_RAW10:
        return HAL_ISP_TOP_DATA_TYPE_RAW10;
    case CAMERA_PIXEL_FORMAT_RAW12:
        return HAL_ISP_TOP_DATA_TYPE_RAW12;
    case CAMERA_PIXEL_FORMAT_YUV422:
        return HAL_ISP_TOP_DATA_TYPE_YUV;
    case CAMERA_PIXEL_FORMAT_RAW8:
    case CAMERA_PIXEL_FORMAT_GREY:
    case CAMERA_PIXEL_FORMAT_NV12:
    default:
        return HAL_ISP_TOP_DATA_TYPE_RAW8;
    }
}

static bool camera_input_format_is_raw(uint32_t pixel_format)
{
    return (pixel_format == CAMERA_PIXEL_FORMAT_RAW8) ||
           (pixel_format == CAMERA_PIXEL_FORMAT_RAW10) ||
           (pixel_format == CAMERA_PIXEL_FORMAT_RAW12);
}

static error_code_t camera_prepare_wdma_config(
    camera_format_context_t *format,
    camera_isp_pipeline_config_t *pipeline)
{
    hal_isp_wdma_static_config_t *wdma_config = &pipeline->wdma;

    memset(wdma_config, 0, sizeof(*wdma_config));
    wdma_config->dump_data_order = 0U;
    wdma_config->stride = format->wdma_stride;

    switch (format->input_pixel_format) {
    case CAMERA_PIXEL_FORMAT_YUV422:
        if (format->output_pixel_format == CAMERA_PIXEL_FORMAT_YUV422) {
            wdma_config->mux_sel = HAL_ISP_WDMA_MUX_SEL_YUV422_PATH;
            wdma_config->dump_data_type = HAL_ISP_WDMA_DUMP_DATA_TYPE_YUV422_DUAL;
            wdma_config->dump_data_order = 1U;
        } else if (format->output_pixel_format == CAMERA_PIXEL_FORMAT_NV12) {
            /*
             * The FPGA VIC flow uses its bypassed DMSC YUV output for NV12.
             * YUV422_PATH is only used for packed YUV422 output.
             */
            wdma_config->mux_sel = HAL_ISP_WDMA_MUX_SEL_DMSC_YUV_PATH;
            wdma_config->dump_data_type = HAL_ISP_WDMA_DUMP_DATA_TYPE_YUV420_DUAL;
        } else {
            return IM_ERR_UNSUPPORTED;
        }
        break;

    case CAMERA_PIXEL_FORMAT_RAW8:
        if (format->output_pixel_format == CAMERA_PIXEL_FORMAT_RAW8) {
            wdma_config->mux_sel = HAL_ISP_WDMA_MUX_SEL_RAW_PATH;
            wdma_config->dump_data_type = HAL_ISP_WDMA_DUMP_DATA_TYPE_RAW8_OR_Y;
        } else if (format->output_pixel_format == CAMERA_PIXEL_FORMAT_NV12) {
            wdma_config->mux_sel = HAL_ISP_WDMA_MUX_SEL_DMSC_YUV_PATH;
            wdma_config->dump_data_type = HAL_ISP_WDMA_DUMP_DATA_TYPE_YUV420_DUAL;
        } else {
            return IM_ERR_UNSUPPORTED;
        }
        break;

    case CAMERA_PIXEL_FORMAT_RAW10:
        if (format->output_pixel_format == CAMERA_PIXEL_FORMAT_RAW10) {
            wdma_config->mux_sel = HAL_ISP_WDMA_MUX_SEL_RAW_PATH;
            wdma_config->dump_data_type = HAL_ISP_WDMA_DUMP_DATA_TYPE_RAW10_12_16_OR_UV;
        } else if (format->output_pixel_format == CAMERA_PIXEL_FORMAT_NV12) {
            wdma_config->mux_sel = HAL_ISP_WDMA_MUX_SEL_DMSC_YUV_PATH;
            wdma_config->dump_data_type = HAL_ISP_WDMA_DUMP_DATA_TYPE_YUV420_DUAL;
        } else {
            return IM_ERR_UNSUPPORTED;
        }
        break;

    case CAMERA_PIXEL_FORMAT_RAW12:
        if (format->output_pixel_format == CAMERA_PIXEL_FORMAT_RAW12) {
            wdma_config->mux_sel = HAL_ISP_WDMA_MUX_SEL_RAW_PATH;
            wdma_config->dump_data_type = HAL_ISP_WDMA_DUMP_DATA_TYPE_RAW10_12_16_OR_UV;
        } else if (format->output_pixel_format == CAMERA_PIXEL_FORMAT_NV12) {
            wdma_config->mux_sel = HAL_ISP_WDMA_MUX_SEL_DMSC_YUV_PATH;
            wdma_config->dump_data_type = HAL_ISP_WDMA_DUMP_DATA_TYPE_YUV420_DUAL;
        } else {
            return IM_ERR_UNSUPPORTED;
        }
        break;

    case CAMERA_PIXEL_FORMAT_GREY:
        if (format->output_pixel_format != CAMERA_PIXEL_FORMAT_GREY) {
            return IM_ERR_UNSUPPORTED;
        }
        wdma_config->mux_sel = HAL_ISP_WDMA_MUX_SEL_RAW_PATH;
        wdma_config->dump_data_type = HAL_ISP_WDMA_DUMP_DATA_TYPE_RAW8_OR_Y;
        break;

    default:
        return IM_ERR_UNSUPPORTED;
    }

    if ((wdma_config->mux_sel == HAL_ISP_WDMA_MUX_SEL_DMSC_YUV_PATH) &&
        camera_input_format_is_raw(format->input_pixel_format)) {
        wdma_config->dump_data_order = 1U;
    }

    format->enable_chroma =
        camera_wdma_config_is_dual_channel(wdma_config->dump_data_type);
    wdma_config->chroma_stride = format->enable_chroma ? format->line_length : 0U;
    return IM_OK;
}

static void camera_prepare_dvp_sensor_path_config(const camera_sensor_attr_t *sensor_attr,
                                                  const camera_format_context_t *format,
                                                  hal_vic_dvp_config_t *vic_config)
{
    const camera_dvp_input_config_t *dvp = &sensor_attr->input.bus.dvp;

    hal_vic_dvp_struct_init(vic_config);
    vic_config->width = format->width;
    vic_config->height = format->height;
    vic_config->data_format = camera_to_hal_dvp_data_format(format->input_pixel_format);
    vic_config->yuv_order = camera_to_hal_dvp_yuv_order(dvp->yuv_order);
    vic_config->timing_mode = camera_to_hal_dvp_timing(dvp->timing);
    vic_config->hsync_polarity = camera_to_hal_polarity(dvp->hsync_polarity);
    vic_config->vsync_polarity = camera_to_hal_polarity(dvp->vsync_polarity);
    vic_config->sample_edge = camera_to_hal_dvp_sample_edge(dvp->sample_edge);
}

#if defined(CONFIG_DRIVER_CSI)
static error_code_t camera_prepare_csi_config(const camera_mipi_input_config_t *mipi,
                                              hal_csi_config_t *csi_config)
{
    error_code_t ret;

    ret = hal_csi_struct_init(csi_config);
    if (ret != IM_OK) {
        return ret;
    }

    csi_config->lane_count = mipi->lane_count;
    csi_config->check_version = false;
    csi_config->unmask_errors = false;

    return IM_OK;
}

static error_code_t camera_prepare_dphy_rx_config(const camera_mipi_input_config_t *mipi,
                                                  hal_dphy_rx_mipi_config_t *dphy_rx_config)
{
    error_code_t ret;

    ret = hal_dphy_rx_mipi_struct_init(dphy_rx_config);
    if (ret != IM_OK) {
        return ret;
    }

    dphy_rx_config->lane_rate_hz = mipi->lane_rate_hz;
    dphy_rx_config->use_explicit_settle_range = false;
    dphy_rx_config->continuous_clock = false;
    dphy_rx_config->enable_calibration = false;
    dphy_rx_config->enable_data0_msb = false;

    return IM_OK;
}

error_code_t camera_prepare_mipi_rx_config(const camera_mipi_input_config_t *mipi,
                                           hal_csi_config_t *csi_config_out,
                                           hal_dphy_rx_mipi_config_t *dphy_rx_config_out)
{
    error_code_t ret;

    IM_PARAM_CHECK(camera_mipi_input_config_is_valid(mipi));
    IM_PARAM_CHECK(csi_config_out != NULL);
    IM_PARAM_CHECK(dphy_rx_config_out != NULL);

    ret = camera_prepare_csi_config(mipi, csi_config_out);
    if (ret != IM_OK) {
        return ret;
    }

    ret = camera_prepare_dphy_rx_config(mipi, dphy_rx_config_out);
    if (ret != IM_OK) {
        return ret;
    }

    return IM_OK;
}
#endif

static void camera_prepare_mipi_sensor_path_config(const camera_sensor_attr_t *sensor_attr,
                                                   const camera_format_context_t *format,
                                                   hal_vic_mipi_config_t *vic_config)
{
    const camera_mipi_input_config_t *mipi = &sensor_attr->input.bus.mipi;

    hal_vic_mipi_struct_init(vic_config);
    vic_config->output_width = format->width;
    vic_config->output_height = format->height;
    vic_config->total_width = mipi->total_width != 0U ? mipi->total_width : format->width;
    vic_config->hcrop_start_pixel = mipi->hcrop_start_pixel;
    vic_config->vcrop_start_line = mipi->vcrop_start_line;
    vic_config->pixel_format = camera_to_hal_mipi_pixel_format(format->input_pixel_format);
    vic_config->data_type = camera_to_hal_mipi_data_type(format->input_pixel_format);
    vic_config->sync_mode = HAL_VIC_MIPI_SYNC_MODE_HEADER;
    vic_config->start_delay = mipi->start_delay;
    vic_config->start_channel = (hal_vic_mipi_start_channel_t)mipi->start_channel;
    vic_config->sensor_frame_mode = HAL_VIC_MIPI_SENSOR_FRAME_MODE_LINEAR;
    vic_config->enable_data_type_check = mipi->enable_data_type_check;
    vic_config->enable_horizontal_compare = mipi->enable_horizontal_compare;
    vic_config->enable_vertical_compare = mipi->enable_vertical_compare;
}

static void camera_prepare_bt656_sensor_path_config(const camera_format_context_t *format,
                                                    hal_vic_bt656_config_t *vic_config)
{
    hal_vic_bt656_struct_init(vic_config);
    vic_config->width = format->width;
    vic_config->height = format->height;
}

static void camera_prepare_isp_configs(
    const camera_sensor_attr_t *sensor_attr,
    camera_pixel_format_t output_pixel_format,
    camera_isp_pipeline_config_t *pipeline)
{
    hal_isp_top_config_t *top_config = &pipeline->top;

    memset(pipeline, 0, sizeof(*pipeline));

    hal_isp_top_struct_init(top_config);
    top_config->width = sensor_attr->width;
    top_config->height = sensor_attr->height;
    top_config->data_type = camera_to_hal_top_data_type(sensor_attr->input_pixel_format);
    top_config->bayer_type = (uint32_t)sensor_attr->bayer_pattern;
    top_config->bypass_dmsc =
        (output_pixel_format != CAMERA_PIXEL_FORMAT_NV12) ||
        !camera_input_format_is_raw(sensor_attr->input_pixel_format);
    top_config->statistics_position =
        camera_input_format_is_raw(sensor_attr->input_pixel_format) ? 1U : 0U;

    hal_isp_ipc_struct_init(&pipeline->ipc);
    hal_isp_dmsc_struct_init(&pipeline->dmsc);
}

static bool camera_pixel_format_is_valid(uint32_t pixel_format)
{
    switch (pixel_format) {
    case CAMERA_PIXEL_FORMAT_RAW8:
    case CAMERA_PIXEL_FORMAT_RAW10:
    case CAMERA_PIXEL_FORMAT_RAW12:
    case CAMERA_PIXEL_FORMAT_GREY:
    case CAMERA_PIXEL_FORMAT_NV12:
    case CAMERA_PIXEL_FORMAT_YUV422:
        return true;
    default:
        return false;
    }
}

static bool camera_input_pixel_format_is_valid(camera_pixel_format_t pixel_format)
{
    switch (pixel_format) {
    case CAMERA_PIXEL_FORMAT_RAW8:
    case CAMERA_PIXEL_FORMAT_RAW10:
    case CAMERA_PIXEL_FORMAT_RAW12:
    case CAMERA_PIXEL_FORMAT_GREY:
    case CAMERA_PIXEL_FORMAT_YUV422:
        return true;
    default:
        return false;
    }
}

static bool camera_yuv422_byte_order_is_valid(camera_yuv422_byte_order_t byte_order)
{
    return byte_order <= CAMERA_YUV422_BYTE_ORDER_VYUY;
}

static bool camera_input_config_is_valid(const camera_sensor_attr_t *sensor_attr)
{
    if (!camera_input_pixel_format_is_valid(sensor_attr->input_pixel_format)) {
        return false;
    }
    if ((sensor_attr->input_pixel_format == CAMERA_PIXEL_FORMAT_YUV422) &&
        !camera_yuv422_byte_order_is_valid(sensor_attr->input_yuv422_byte_order)) {
        return false;
    }

    switch (sensor_attr->input.type) {
    case CAMERA_INPUT_DVP:
    case CAMERA_INPUT_BT656:
        return true;
    case CAMERA_INPUT_MIPI:
        return camera_mipi_input_config_is_valid(&sensor_attr->input.bus.mipi);
    default:
        return false;
    }
}

static uint32_t camera_min_line_length(uint32_t width, uint32_t pixel_format)
{
    switch (pixel_format) {
    case CAMERA_PIXEL_FORMAT_RAW8:
    case CAMERA_PIXEL_FORMAT_GREY:
    case CAMERA_PIXEL_FORMAT_NV12:
        return width;
    case CAMERA_PIXEL_FORMAT_YUV422:
        return width * 2U;
    case CAMERA_PIXEL_FORMAT_RAW10:
    case CAMERA_PIXEL_FORMAT_RAW12:
    default:
        return width * 2U;
    }
}

static uint32_t camera_default_line_length(uint32_t width, uint32_t pixel_format)
{
    switch (pixel_format) {
    case CAMERA_PIXEL_FORMAT_NV12:
        return IM_ALIGN_UP(width, 16U);
    case CAMERA_PIXEL_FORMAT_YUV422:
        return IM_ALIGN_UP(width, 8U) * 2U;
    case CAMERA_PIXEL_FORMAT_RAW8:
    case CAMERA_PIXEL_FORMAT_GREY:
        return IM_ALIGN_UP(width, 8U);
    case CAMERA_PIXEL_FORMAT_RAW10:
    case CAMERA_PIXEL_FORMAT_RAW12:
    default:
        return IM_ALIGN_UP(width, 8U) * 2U;
    }
}

static uint32_t camera_default_frame_size(uint32_t line_length,
                                          uint32_t height,
                                          uint32_t pixel_format)
{
    uint32_t y_size;

    y_size = line_length * height;
    if (pixel_format == CAMERA_PIXEL_FORMAT_NV12) {
        return y_size + (y_size / 2U);
    }
    if (pixel_format == CAMERA_PIXEL_FORMAT_YUV422) {
        return y_size;
    }

    return y_size;
}

static uint32_t camera_min_frame_size(uint32_t width, uint32_t height, uint32_t pixel_format)
{
    return camera_default_frame_size(camera_min_line_length(width, pixel_format),
                                     height,
                                     pixel_format);
}

static uint32_t camera_default_uv_offset(uint32_t line_length,
                                         uint32_t height,
                                         uint32_t pixel_format)
{
    if (pixel_format == CAMERA_PIXEL_FORMAT_NV12) {
        return line_length * height;
    }

    (void)line_length;
    (void)height;
    return 0U;
}

static bool camera_uv_offset_is_valid(uint32_t line_length,
                                      uint32_t height,
                                      uint32_t pixel_format,
                                      uint32_t uv_data_offset)
{
    if (pixel_format == CAMERA_PIXEL_FORMAT_NV12) {
        return uv_data_offset == (line_length * height);
    }

    (void)line_length;
    (void)height;
    return uv_data_offset == 0U;
}

bool camera_sensor_attr_is_valid(const camera_sensor_attr_t *sensor_attr)
{
    if ((sensor_attr == NULL) || (sensor_attr->width == 0U) || (sensor_attr->height == 0U)) {
        return false;
    }

    if (!camera_pixel_format_is_valid(sensor_attr->input_pixel_format)) {
        return false;
    }

    if ((uint32_t)sensor_attr->bayer_pattern >
        (uint32_t)CAMERA_BAYER_PATTERN_GBRG) {
        return false;
    }

    if (!camera_input_config_is_valid(sensor_attr)) {
        return false;
    }

    return true;
}

error_code_t camera_prepare_sensor_attr(const camera_sensor_ops_t *sensor_ops,
                                        camera_sensor_attr_t *sensor_attr_out)
{
    error_code_t ret;

    IM_PARAM_CHECK(sensor_ops != NULL);
    IM_PARAM_CHECK(sensor_attr_out != NULL);

    if (sensor_ops->get_attr == NULL) {
        return IM_ERR_NOT_READY;
    }

    ret = sensor_ops->get_attr(sensor_ops->user_ctx, sensor_attr_out);
    if (ret != IM_OK) {
        return ret;
    }

    if (!camera_sensor_attr_is_valid(sensor_attr_out)) {
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

static error_code_t camera_prepare_format_context(const camera_sensor_attr_t *sensor_attr,
                                                  camera_pixel_format_t output_pixel_format,
                                                  camera_format_context_t *format_out)
{
    uint32_t line_length;
    uint32_t frame_size;
    uint32_t frame_align_size;
    uint32_t uv_data_offset;
    IM_PARAM_CHECK(sensor_attr != NULL);
    IM_PARAM_CHECK(format_out != NULL);

    if (!camera_pixel_format_is_valid(output_pixel_format)) {
        return IM_ERR_INVALID_PARAM;
    }
    line_length = camera_default_line_length(sensor_attr->width, output_pixel_format);
    frame_size = camera_default_frame_size(line_length, sensor_attr->height, output_pixel_format);
    uv_data_offset = camera_default_uv_offset(line_length, sensor_attr->height,
                                              output_pixel_format);
    frame_align_size = IM_ALIGN_UP(frame_size, CAMERA_FRAME_ALIGN_SIZE);

    if ((line_length & (CAMERA_ALIGN_SIZE - 1U)) != 0U ||
        (line_length < camera_min_line_length(sensor_attr->width, output_pixel_format)) ||
        (frame_size & (CAMERA_ALIGN_SIZE - 1U)) != 0U ||
        (frame_size < camera_min_frame_size(sensor_attr->width, sensor_attr->height,
                                            output_pixel_format)) ||
        (frame_align_size < frame_size) ||
        ((uv_data_offset != 0U) && (uv_data_offset >= frame_size)) ||
        !camera_uv_offset_is_valid(line_length, sensor_attr->height,
                                   output_pixel_format, uv_data_offset)) {
        return IM_ERR_INVALID_PARAM;
    }

    memset(format_out, 0, sizeof(*format_out));
    format_out->width = sensor_attr->width;
    format_out->height = sensor_attr->height;
    format_out->input_pixel_format = sensor_attr->input_pixel_format;
    format_out->output_pixel_format = output_pixel_format;
    /* G32S10 packed-YUV422 WDMA output is currently canonical YUYV. */
    format_out->output_yuv422_byte_order = CAMERA_YUV422_BYTE_ORDER_YUYV;
    format_out->input_type = sensor_attr->input.type;
    format_out->line_length = line_length;
    format_out->wdma_stride = line_length;
    format_out->frame_size = frame_size;
    format_out->frame_align_size = frame_align_size;
    format_out->uv_data_offset = uv_data_offset;

    return IM_OK;
}

error_code_t camera_prepare_config(const camera_sensor_attr_t *sensor_attr,
                                   camera_pixel_format_t output_pixel_format,
                                   camera_format_context_t *format_out,
                                   camera_sensor_path_config_t *sensor_path_out,
                                   camera_isp_pipeline_config_t *isp_pipeline_out)
{
    error_code_t ret;

    IM_PARAM_CHECK(sensor_attr != NULL);
    IM_PARAM_CHECK(format_out != NULL);
    IM_PARAM_CHECK(sensor_path_out != NULL);
    IM_PARAM_CHECK(isp_pipeline_out != NULL);

    ret = camera_prepare_format_context(sensor_attr, output_pixel_format, format_out);
    if (ret != IM_OK) {
        return ret;
    }

    memset(sensor_path_out, 0, sizeof(*sensor_path_out));
    sensor_path_out->input_type = sensor_attr->input.type;
    switch (sensor_attr->input.type) {
    case CAMERA_INPUT_DVP:
        camera_prepare_dvp_sensor_path_config(sensor_attr,
                                              format_out,
                                              &sensor_path_out->input.dvp);
        break;
    case CAMERA_INPUT_MIPI:
        camera_prepare_mipi_sensor_path_config(sensor_attr,
                                               format_out,
                                               &sensor_path_out->input.mipi);
        break;
    case CAMERA_INPUT_BT656:
        camera_prepare_bt656_sensor_path_config(format_out,
                                                &sensor_path_out->input.bt656);
        break;
    default:
        return IM_ERR_INVALID_PARAM;
    }

    camera_prepare_isp_configs(sensor_attr, output_pixel_format, isp_pipeline_out);
    ret = camera_prepare_wdma_config(format_out, isp_pipeline_out);
    if (ret != IM_OK) {
        return ret;
    }

    return IM_OK;
}
