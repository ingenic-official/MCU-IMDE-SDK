/**
 * @file hal_vic.c
 * @brief HAL APIs for the G32S10 VIC image input controller.
 */
#include "hal_vic.h"

#include "hal_cpm.h"
#include "im_check.h"
#include "im_log.h"
#include "im_time.h"
#include "isp_regs.h"

#define HAL_VIC_DEFAULT_PACKET_MASK   0xFFFFU
#define HAL_VIC_CAMERA_MCLK_INSTANCE_COUNT  2U
typedef enum {
    HAL_VIC_INPUT_INTERFACE_BT656 = 0U,
    HAL_VIC_INPUT_INTERFACE_MIPI_CSI = 2U,
    HAL_VIC_INPUT_INTERFACE_DVP = 3U,
} hal_vic_input_interface_t;

typedef enum {
    HAL_VIC_SCAN_MODE_PROGRESSIVE = 0U,
} hal_vic_scan_mode_t;

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_VIC_ENABLE_DEBUG_HELPERS)
static void hal_vic_dump_reg(const char *vic_name, uint32_t offset,
                             const char *reg_name, uint32_t value)
{
    IM_LOGI("%s[0x%04x] %-24s = 0x%08x", vic_name, (unsigned int)offset,
            reg_name, (unsigned int)value);
}

static void hal_vic_dump_indexed_reg(const char *vic_name, uint32_t offset,
                                     const char *reg_name, uint32_t index, uint32_t value)
{
    IM_LOGI("%s[0x%04x] %-20s[%u] = 0x%08x", vic_name, (unsigned int)offset,
            reg_name, (unsigned int)index, (unsigned int)value);
}
#endif

static uint32_t hal_vic_normalize_timeout_ms(uint32_t timeout_ms)
{
    return timeout_ms != 0U ? timeout_ms : HAL_VIC_DEFAULT_TIMEOUT_MS;
}

static bool hal_vic_is_instance(const isp_regs_t *ispx)
{
    return ll_vic_is_instance(ispx);
}

static bool hal_vic_output_delay_is_valid(uint32_t delay)
{
    return delay <= HAL_VIC_OUTPUT_DELAY_MAX;
}

static bool hal_vic_output_vertical_delay_is_valid(uint32_t delay)
{
    return hal_vic_output_delay_is_valid(delay);
}

static bool hal_vic_output_horizontal_delay_is_valid(uint32_t delay)
{
    return hal_vic_output_delay_is_valid(delay);
}

static bool hal_vic_output_frame_end_delay_is_valid(uint32_t delay)
{
    return hal_vic_output_delay_is_valid(delay);
}

static bool hal_vic_dvp_bus_select_is_valid(uint32_t bus_select)
{
    return bus_select <= HAL_VIC_DVP_BUS_SELECT_MAX;
}

static bool hal_vic_dvp_horizontal_front_blank_is_valid(uint32_t blank)
{
    return blank <= HAL_VIC_DVP_HORIZONTAL_BLANK_MAX;
}

static bool hal_vic_dvp_horizontal_back_blank_is_valid(uint32_t blank)
{
    return blank <= HAL_VIC_DVP_HORIZONTAL_BLANK_MAX;
}

static bool hal_vic_dvp_vertical_blank_is_valid(uint32_t blank)
{
    return blank <= HAL_VIC_DVP_VERTICAL_BLANK_MAX;
}

static bool hal_vic_dvp_line_sav_code_is_valid(uint32_t code)
{
    return code <= HAL_VIC_DVP_LINE_CODE_MAX;
}

static bool hal_vic_dvp_line_eav_code_is_valid(uint32_t code)
{
    return code <= HAL_VIC_DVP_LINE_CODE_MAX;
}

static bool hal_vic_mipi_start_delay_is_valid(uint32_t delay)
{
    return delay <= HAL_VIC_MIPI_START_DELAY_MAX;
}

static bool hal_vic_mipi_vcrop_start_line_is_valid(uint32_t line)
{
    return line <= HAL_VIC_MIPI_VCROP_START_LINE_MAX;
}

static bool hal_vic_mipi_total_width_is_valid(uint32_t width)
{
    return width <= HAL_VIC_MIPI_TOTAL_WIDTH_MAX;
}

static bool hal_vic_mipi_hcrop_start_pixel_is_valid(uint32_t pixel)
{
    return pixel <= HAL_VIC_MIPI_HCROP_START_PIXEL_MAX;
}

static bool hal_vic_mipi_width_4byte_is_valid(uint32_t width_4byte)
{
    return width_4byte <= HAL_VIC_MIPI_WIDTH_4BYTE_MAX;
}

static bool hal_vic_camera_mclk_index_is_valid(uint32_t index)
{
    return index < HAL_VIC_CAMERA_MCLK_INSTANCE_COUNT;
}

static error_code_t hal_vic_camera_mclk_id_from_index(uint32_t index,
                                                      hal_cpm_id_t *mclk_id_out)
{
    IM_HAL_PARAM_CHECK(mclk_id_out != NULL);
    IM_HAL_PARAM_CHECK(hal_vic_camera_mclk_index_is_valid(index));

    switch (index) {
    case 0U:
        *mclk_id_out = HAL_CPM_ID_CLK_CGU_CIM0;
        return IM_OK;
    case 1U:
        *mclk_id_out = HAL_CPM_ID_CLK_CGU_CIM1;
        return IM_OK;
    default:
        return IM_ERR_INVALID_PARAM;
    }
}

error_code_t hal_vic_camera_enable_sensor_mclk(uint32_t index, uint32_t clk_rate_hz)
{
    hal_cpm_id_t mclk_id;
    uint32_t current_rate_hz;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(clk_rate_hz != 0U);

    ret = hal_vic_camera_mclk_id_from_index(index, &mclk_id);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_get_rate_hz(mclk_id, &current_rate_hz);
    if (ret != IM_OK) {
        IM_LOGW("VIC camera MCLK: read CIM%u rate failed ret=%d, reprogram to %u Hz",
                (unsigned int)index, (int)ret, (unsigned int)clk_rate_hz);
    }
    if ((ret != IM_OK) || (current_rate_hz != clk_rate_hz)) {
        ret = hal_cpm_clk_set_rate_hz(mclk_id, clk_rate_hz);
        if (ret != IM_OK) {
            IM_LOGW("VIC camera MCLK: set CIM%u rate to %u Hz failed ret=%d",
                    (unsigned int)index, (unsigned int)clk_rate_hz, (int)ret);
        }
    }

    ret = hal_cpm_clk_enable(mclk_id);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_CIM);
    if (ret != IM_OK) {
        (void)hal_cpm_clk_disable(mclk_id);
    }

    return ret;
}

error_code_t hal_vic_camera_disable_sensor_mclk(uint32_t index)
{
    hal_cpm_id_t mclk_id;
    bool cim0_enabled;
    bool cim1_enabled;
    error_code_t ret;

    ret = hal_vic_camera_mclk_id_from_index(index, &mclk_id);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_disable(mclk_id);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_is_enabled(HAL_CPM_ID_CLK_CGU_CIM0, &cim0_enabled);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_cpm_clk_is_enabled(HAL_CPM_ID_CLK_CGU_CIM1, &cim1_enabled);
    if (ret != IM_OK) {
        return ret;
    }

    if (cim0_enabled || cim1_enabled) {
        return IM_OK;
    }

    return hal_cpm_clk_disable(HAL_CPM_ID_GATE_CIM);
}

static bool hal_vic_colorbar_frame_count_is_valid(uint32_t frame_count)
{
    return frame_count <= HAL_VIC_COLORBAR_FRAME_COUNT_MAX;
}

static bool hal_vic_colorbar_horizontal_blank_is_valid(uint32_t blank)
{
    return blank <= HAL_VIC_COLORBAR_BLANK_MAX;
}

static bool hal_vic_colorbar_vertical_blank_is_valid(uint32_t blank)
{
    return blank <= HAL_VIC_COLORBAR_BLANK_MAX;
}

static bool hal_vic_image_size_is_valid(uint32_t width, uint32_t height)
{
    return (width > 0U) &&
           (height > 0U) &&
           (width <= HAL_VIC_MAX_IMAGE_WIDTH) &&
           (height <= HAL_VIC_MAX_IMAGE_HEIGHT);
}

static bool hal_vic_dvp_format_is_valid(hal_vic_dvp_data_format_t format)
{
    switch (format) {
    case HAL_VIC_DVP_DATA_FORMAT_RAW8:
    case HAL_VIC_DVP_DATA_FORMAT_RAW10:
    case HAL_VIC_DVP_DATA_FORMAT_RAW12:
    case HAL_VIC_DVP_DATA_FORMAT_YUV422_16BIT:
    case HAL_VIC_DVP_DATA_FORMAT_YUV422_8BIT:
        return true;
    default:
        return false;
    }
}

static bool hal_vic_yuv_order_is_valid(hal_vic_yuv_order_t order)
{
    switch (order) {
    case HAL_VIC_YUV_ORDER_Y1_V0_Y0_U0:
    case HAL_VIC_YUV_ORDER_Y1_U0_Y0_V0:
    case HAL_VIC_YUV_ORDER_V0_Y1_U0_Y0:
    case HAL_VIC_YUV_ORDER_U0_Y1_V0_Y0:
        return true;
    default:
        return false;
    }
}

static bool hal_vic_dvp_timing_mode_is_valid(hal_vic_dvp_timing_mode_t mode)
{
    switch (mode) {
    case HAL_VIC_DVP_TIMING_MODE_HREF:
    case HAL_VIC_DVP_TIMING_MODE_HSYNC:
    case HAL_VIC_DVP_TIMING_MODE_SONY:
        return true;
    default:
        return false;
    }
}

static bool hal_vic_polarity_is_valid(hal_vic_polarity_t polarity)
{
    switch (polarity) {
    case HAL_VIC_POLARITY_ACTIVE_HIGH:
    case HAL_VIC_POLARITY_ACTIVE_LOW:
        return true;
    default:
        return false;
    }
}

static bool hal_vic_raw_align_is_valid(hal_vic_raw_align_t align)
{
    switch (align) {
    case HAL_VIC_RAW_ALIGN_LOW:
    case HAL_VIC_RAW_ALIGN_HIGH:
        return true;
    default:
        return false;
    }
}

static bool hal_vic_sample_edge_is_valid(hal_vic_dvp_sample_edge_t edge)
{
    switch (edge) {
    case HAL_VIC_DVP_SAMPLE_FALLING_EDGE:
    case HAL_VIC_DVP_SAMPLE_RISING_EDGE:
        return true;
    default:
        return false;
    }
}

static bool hal_vic_bt656_bus_width_is_valid(hal_vic_bt656_bus_width_t width)
{
    switch (width) {
    case HAL_VIC_BT656_BUS_WIDTH_8BIT:
    case HAL_VIC_BT656_BUS_WIDTH_16BIT:
        return true;
    default:
        return false;
    }
}

static bool hal_vic_bt656_sync_order_is_valid(hal_vic_bt656_sync_order_t order)
{
    switch (order) {
    case HAL_VIC_BT656_SYNC_EAV_BEFORE_SAV:
    case HAL_VIC_BT656_SYNC_SAV_BEFORE_EAV:
        return true;
    default:
        return false;
    }
}

static bool hal_vic_field_type_is_valid(hal_vic_field_t field)
{
    switch (field) {
    case HAL_VIC_FIELD_ODD:
    case HAL_VIC_FIELD_EVEN:
        return true;
    default:
        return false;
    }
}

static bool hal_vic_mipi_pixel_format_is_valid(hal_vic_mipi_pixel_format_t format)
{
    switch (format) {
    case HAL_VIC_MIPI_PIXEL_FORMAT_RAW8:
    case HAL_VIC_MIPI_PIXEL_FORMAT_RAW10:
    case HAL_VIC_MIPI_PIXEL_FORMAT_RAW12:
    case HAL_VIC_MIPI_PIXEL_FORMAT_YUV422:
        return true;
    default:
        return false;
    }
}

static bool hal_vic_mipi_data_type_is_valid(hal_vic_mipi_data_type_t data_type)
{
    switch (data_type) {
    case HAL_VIC_MIPI_DATA_TYPE_YUV422_8BIT:
    case HAL_VIC_MIPI_DATA_TYPE_RAW8:
    case HAL_VIC_MIPI_DATA_TYPE_RAW10:
    case HAL_VIC_MIPI_DATA_TYPE_RAW12:
        return true;
    default:
        return false;
    }
}

static bool hal_vic_mipi_sync_mode_is_valid(hal_vic_mipi_sync_mode_t mode)
{
    switch (mode) {
    case HAL_VIC_MIPI_SYNC_MODE_HEADER:
    case HAL_VIC_MIPI_SYNC_MODE_PACKET:
        return true;
    default:
        return false;
    }
}

static bool hal_vic_mipi_start_channel_is_valid(hal_vic_mipi_start_channel_t channel)
{
    switch (channel) {
    case HAL_VIC_MIPI_START_CHANNEL_0:
    case HAL_VIC_MIPI_START_CHANNEL_1:
    case HAL_VIC_MIPI_START_CHANNEL_2:
    case HAL_VIC_MIPI_START_CHANNEL_3:
        return true;
    default:
        return false;
    }
}

static bool hal_vic_mipi_sensor_frame_mode_is_valid(hal_vic_mipi_sensor_frame_mode_t mode)
{
    switch (mode) {
    case HAL_VIC_MIPI_SENSOR_FRAME_MODE_LINEAR:
    case HAL_VIC_MIPI_SENSOR_FRAME_MODE_1:
    case HAL_VIC_MIPI_SENSOR_FRAME_MODE_2:
    case HAL_VIC_MIPI_SENSOR_FRAME_MODE_3:
        return true;
    default:
        return false;
    }
}

static bool hal_vic_colorbar_config_is_valid(const hal_vic_colorbar_config_t *config)
{
    return (config != NULL) &&
           hal_vic_is_instance(config->ispx) &&
           hal_vic_colorbar_frame_count_is_valid(config->frame_count) &&
           hal_vic_colorbar_horizontal_blank_is_valid(config->horizontal_blank) &&
           hal_vic_colorbar_vertical_blank_is_valid(config->vertical_blank);
}

static bool hal_vic_output_route_is_valid(hal_vic_output_route_t route)
{
    switch (route) {
    case HAL_VIC_OUTPUT_ROUTE_TIZIANO:
    case HAL_VIC_OUTPUT_ROUTE_NONE:
        return true;
    default:
        return false;
    }
}

static bool hal_vic_common_config_is_valid(const hal_vic_common_config_t *config)
{
    return (config != NULL) &&
           hal_vic_output_route_is_valid(config->route) &&
           hal_vic_output_vertical_delay_is_valid(config->vertical_delay) &&
           hal_vic_output_horizontal_delay_is_valid(config->horizontal_delay) &&
           hal_vic_output_frame_end_delay_is_valid(config->frame_end_delay);
}

static bool hal_vic_dvp_timing_blanking_is_valid(const hal_vic_dvp_config_t *config)
{
    if ((config->timing_mode != HAL_VIC_DVP_TIMING_MODE_HSYNC) &&
        (config->timing_mode != HAL_VIC_DVP_TIMING_MODE_SONY)) {
        return true;
    }

    return hal_vic_dvp_horizontal_front_blank_is_valid(config->horizontal_front_blank) &&
           hal_vic_dvp_horizontal_back_blank_is_valid(config->horizontal_back_blank) &&
           hal_vic_dvp_vertical_blank_is_valid(config->vertical_blank);
}

static bool hal_vic_dvp_sony_code_is_valid(const hal_vic_dvp_config_t *config)
{
    if (config->timing_mode != HAL_VIC_DVP_TIMING_MODE_SONY) {
        return true;
    }

    return hal_vic_dvp_line_sav_code_is_valid(config->line_sav_code) &&
           hal_vic_dvp_line_eav_code_is_valid(config->line_eav_code);
}

static bool hal_vic_dvp_config_is_valid(const hal_vic_dvp_config_t *config)
{
    return (config != NULL) &&
           hal_vic_is_instance(config->ispx) &&
           hal_vic_image_size_is_valid(config->width, config->height) &&
           hal_vic_dvp_format_is_valid(config->data_format) &&
           hal_vic_yuv_order_is_valid(config->yuv_order) &&
           hal_vic_dvp_timing_mode_is_valid(config->timing_mode) &&
           hal_vic_polarity_is_valid(config->hsync_polarity) &&
           hal_vic_polarity_is_valid(config->vsync_polarity) &&
           hal_vic_sample_edge_is_valid(config->sample_edge) &&
           hal_vic_raw_align_is_valid(config->raw_align) &&
           hal_vic_dvp_bus_select_is_valid(config->bus_select) &&
           hal_vic_dvp_timing_blanking_is_valid(config) &&
           hal_vic_dvp_sony_code_is_valid(config) &&
           hal_vic_common_config_is_valid(&config->common);
}

static bool hal_vic_bt656_config_is_valid(const hal_vic_bt656_config_t *config)
{
    return (config != NULL) &&
           hal_vic_is_instance(config->ispx) &&
           hal_vic_image_size_is_valid(config->width, config->height) &&
           hal_vic_bt656_bus_width_is_valid(config->bus_width) &&
           hal_vic_bt656_sync_order_is_valid(config->sync_order) &&
           hal_vic_yuv_order_is_valid(config->yuv_order) &&
           hal_vic_field_type_is_valid(config->start_field) &&
           hal_vic_common_config_is_valid(&config->common);
}

static uint32_t hal_vic_calc_dvp_active_cycles(const hal_vic_dvp_config_t *config)
{
    if (config->data_format == HAL_VIC_DVP_DATA_FORMAT_YUV422_8BIT) {
        return config->width * 2U;
    }

    return config->width;
}

static uint32_t hal_vic_calc_bt656_active_cycles(const hal_vic_bt656_config_t *config)
{
    if (config->bus_width == HAL_VIC_BT656_BUS_WIDTH_16BIT) {
        return config->width;
    }

    return config->width * 2U;
}

static uint32_t hal_vic_calc_mipi_active_cycles(uint32_t output_width)
{
    return output_width * 2U;
}

static uint32_t hal_vic_mipi_bits_per_pixel(hal_vic_mipi_pixel_format_t format)
{
    switch (format) {
    case HAL_VIC_MIPI_PIXEL_FORMAT_RAW8:
        return 8U;
    case HAL_VIC_MIPI_PIXEL_FORMAT_RAW10:
        return 10U;
    case HAL_VIC_MIPI_PIXEL_FORMAT_RAW12:
        return 12U;
    case HAL_VIC_MIPI_PIXEL_FORMAT_YUV422:
        return 16U;
    default:
        return 0U;
    }
}

static uint32_t hal_vic_calc_mipi_width_4byte(uint32_t total_width, uint32_t bits_per_pixel)
{
    return ((total_width * bits_per_pixel) + 31U) / 32U;
}

static bool hal_vic_mipi_crop_is_valid(const hal_vic_mipi_config_t *config)
{
    uint32_t bits_per_pixel;
    uint32_t total_width;
    uint32_t width_4byte;

    bits_per_pixel = hal_vic_mipi_bits_per_pixel(config->pixel_format);
    if (bits_per_pixel == 0U) {
        return false;
    }

    total_width = config->total_width != 0U ? config->total_width :
                                           config->output_width;
    if (!hal_vic_mipi_total_width_is_valid(total_width) ||
        !hal_vic_mipi_hcrop_start_pixel_is_valid(config->hcrop_start_pixel) ||
        (config->hcrop_start_pixel > total_width) ||
        ((total_width - config->hcrop_start_pixel) < config->output_width)) {
        return false;
    }

    width_4byte = hal_vic_calc_mipi_width_4byte(total_width, bits_per_pixel);
    return hal_vic_mipi_width_4byte_is_valid(width_4byte);
}

static bool hal_vic_mipi_config_is_valid(const hal_vic_mipi_config_t *config)
{
    return (config != NULL) &&
           hal_vic_is_instance(config->ispx) &&
           hal_vic_image_size_is_valid(config->output_width, config->output_height) &&
           hal_vic_mipi_pixel_format_is_valid(config->pixel_format) &&
           hal_vic_mipi_data_type_is_valid(config->data_type) &&
           hal_vic_mipi_sync_mode_is_valid(config->sync_mode) &&
           hal_vic_mipi_start_channel_is_valid(config->start_channel) &&
           hal_vic_mipi_sensor_frame_mode_is_valid(config->sensor_frame_mode) &&
           hal_vic_mipi_start_delay_is_valid(config->start_delay) &&
           hal_vic_mipi_vcrop_start_line_is_valid(config->vcrop_start_line) &&
           hal_vic_common_config_is_valid(&config->common) &&
           hal_vic_mipi_crop_is_valid(config);
}

static error_code_t hal_vic_wait_reset_done(isp_regs_t *ispx, uint32_t timeout_ms)
{
    uint64_t start_us;
    uint64_t timeout_us;

    timeout_us = (uint64_t)hal_vic_normalize_timeout_ms(timeout_ms) * 1000ULL;
    start_us = sys_time_get_us();
    while (!ll_vic_reset_done(ispx)) {
        if ((sys_time_get_us() - start_us) >= timeout_us) {
            IM_LOGE("VIC reset timeout ctrl=0x%08x", (unsigned int)ispx->vic.ctrl);
            return IM_ERR_TIMEOUT;
        }
    }

    return IM_OK;
}

static void hal_vic_apply_frame_config(isp_regs_t *ispx,
                                       hal_vic_input_interface_t interface, uint32_t width,
                                       uint32_t height, uint32_t active_cycles)
{
    ll_vic_intf_set(ispx, (uint8_t)interface);
    ll_vic_res_width_set(ispx, width);
    ll_vic_res_height_set(ispx, height);
    ll_vic_hact_set(ispx, active_cycles);
    ll_vic_vld_frame_height_set(ispx, height);
    ll_vic_vld_frame_width_set(ispx, width);
    ll_vic_pck_mask_set(ispx, HAL_VIC_DEFAULT_PACKET_MASK);
}

static error_code_t hal_vic_apply_common_config(isp_regs_t *ispx,
                                                const hal_vic_common_config_t *config)
{
    if (!hal_vic_common_config_is_valid(config)) {
        return IM_ERR_INVALID_PARAM;
    }

    ll_vic_irq_status_clear(ispx, config->interrupt_mask);
    ll_vic_irq_mask_set(ispx, config->interrupt_mask);
    ll_vic_out_vertical_delay_set(ispx, config->vertical_delay);
    ll_vic_out_horizontal_delay_set(ispx, config->horizontal_delay);
    ll_vic_out_route_set(ispx, (uint8_t)config->route);
    ll_vic_fend_delay_set(ispx, config->frame_end_delay);

    return IM_OK;
}

void hal_vic_common_struct_init(hal_vic_common_config_t *config)
{
    static const hal_vic_common_config_t default_config = HAL_VIC_DEFAULT_COMMON_CONFIG_INIT;

    IM_HAL_PARAM_CHECK_RETURN_VOID(config != NULL);

    *config = default_config;
}

void hal_vic_dvp_struct_init(hal_vic_dvp_config_t *config)
{
    static const hal_vic_dvp_config_t default_config = HAL_VIC_DEFAULT_DVP_CONFIG_INIT;

    IM_HAL_PARAM_CHECK_RETURN_VOID(config != NULL);

    *config = default_config;
}

void hal_vic_mipi_struct_init(hal_vic_mipi_config_t *config)
{
    static const hal_vic_mipi_config_t default_config = HAL_VIC_DEFAULT_MIPI_CONFIG_INIT;

    IM_HAL_PARAM_CHECK_RETURN_VOID(config != NULL);

    *config = default_config;
}

void hal_vic_bt656_struct_init(hal_vic_bt656_config_t *config)
{
    static const hal_vic_bt656_config_t default_config = HAL_VIC_DEFAULT_BT656_CONFIG_INIT;

    IM_HAL_PARAM_CHECK_RETURN_VOID(config != NULL);

    *config = default_config;
}

void hal_vic_colorbar_struct_init(hal_vic_colorbar_config_t *config)
{
    static const hal_vic_colorbar_config_t default_config = HAL_VIC_DEFAULT_COLORBAR_CONFIG_INIT;

    IM_HAL_PARAM_CHECK_RETURN_VOID(config != NULL);

    *config = default_config;
}

error_code_t hal_vic_reset(isp_regs_t *ispx, uint32_t timeout_ms)
{
    IM_HAL_PARAM_CHECK(hal_vic_is_instance(ispx));

    ll_vic_reset(ispx);
    return hal_vic_wait_reset_done(ispx, timeout_ms);
}

error_code_t hal_vic_apply_register_update(isp_regs_t *ispx)
{
    IM_HAL_PARAM_CHECK(hal_vic_is_instance(ispx));

    ll_vic_update_enable(ispx);
    return IM_OK;
}

error_code_t hal_vic_configure_dvp(const hal_vic_dvp_config_t *config)
{
    error_code_t ret;
    uint32_t active_cycles;

    IM_HAL_PARAM_CHECK(hal_vic_dvp_config_is_valid(config));

    active_cycles = hal_vic_calc_dvp_active_cycles(config);

    ret = hal_vic_reset(config->ispx, config->common.timeout_ms);
    if (ret != IM_OK) {
        return ret;
    }

    hal_vic_apply_frame_config(config->ispx, HAL_VIC_INPUT_INTERFACE_DVP,
                               config->width, config->height, active_cycles);

    ll_vic_dvp_fmt_set(config->ispx, (uint8_t)config->data_format);
    ll_vic_dvp_yuv_set(config->ispx, (uint8_t)config->yuv_order);
    ll_vic_dvp_mode_set(config->ispx, (uint8_t)config->timing_mode);
    ll_vic_dvp_hsync_pol_set(config->ispx, (uint8_t)config->hsync_polarity);
    ll_vic_dvp_vsync_pol_set(config->ispx, (uint8_t)config->vsync_polarity);
    ll_vic_dvp_scan_set(config->ispx, HAL_VIC_SCAN_MODE_PROGRESSIVE);
    ll_vic_dvp_field_set(config->ispx, HAL_VIC_FIELD_ODD);
    ll_vic_dvp_raw_align_set(config->ispx, (uint8_t)config->raw_align);
    ll_vic_dvp_edge_set(config->ispx, (uint8_t)config->sample_edge);

    if (config->data_format == HAL_VIC_DVP_DATA_FORMAT_YUV422_8BIT) {
        ll_vic_dvp_bus_set(config->ispx, (uint8_t)config->bus_select);
    }

    if ((config->timing_mode == HAL_VIC_DVP_TIMING_MODE_HSYNC) ||
        (config->timing_mode == HAL_VIC_DVP_TIMING_MODE_SONY)) {
        ll_vic_hfb_set(config->ispx, config->horizontal_front_blank);
        ll_vic_hbb_set(config->ispx, config->horizontal_back_blank);
        ll_vic_dvp_vblank_set(config->ispx, config->vertical_blank);
    }

    if (config->timing_mode == HAL_VIC_DVP_TIMING_MODE_SONY) {
        ll_vic_vld_line_sav_set(config->ispx, config->line_sav_code);
        ll_vic_vld_line_eav_set(config->ispx, config->line_eav_code);
    }

    if (config->enable_image_check) {
        ll_vic_dvp_img_check_enable(config->ispx);
    } else {
        ll_vic_dvp_img_check_disable(config->ispx);
    }

    if (config->enable_hcomp) {
        ll_vic_dvp_hcomp_enable(config->ispx);
    } else {
        ll_vic_dvp_hcomp_disable(config->ispx);
    }

    ret = hal_vic_apply_common_config(config->ispx, &config->common);
    if (ret != IM_OK) {
        return ret;
    }

    return hal_vic_apply_register_update(config->ispx);
}

error_code_t hal_vic_configure_mipi(const hal_vic_mipi_config_t *config)
{
    error_code_t ret;
    uint32_t bits_per_pixel;
    uint32_t total_width;
    uint32_t width_4byte;
    uint32_t active_cycles;

    IM_HAL_PARAM_CHECK(hal_vic_mipi_config_is_valid(config));

    bits_per_pixel = hal_vic_mipi_bits_per_pixel(config->pixel_format);
    IM_HAL_INTERNAL_CHECK_RETURN(bits_per_pixel != 0U, IM_ERR_INVALID_PARAM);

    total_width = config->total_width != 0U ? config->total_width :
                                           config->output_width;

    width_4byte = hal_vic_calc_mipi_width_4byte(total_width, bits_per_pixel);

    active_cycles = hal_vic_calc_mipi_active_cycles(config->output_width);

    ret = hal_vic_reset(config->ispx, config->common.timeout_ms);
    if (ret != IM_OK) {
        return ret;
    }

    hal_vic_apply_frame_config(config->ispx, HAL_VIC_INPUT_INTERFACE_MIPI_CSI,
                               config->output_width, config->output_height, active_cycles);

    ll_vic_mipi_fmt_set(config->ispx, (uint8_t)config->pixel_format);
    ll_vic_mipi_width4_set(config->ispx, width_4byte);
    ll_vic_mipi_hcrop_all_width_set(config->ispx, total_width);
    ll_vic_mipi_hcrop_start_pixel_set(config->ispx, config->hcrop_start_pixel);
    ll_vic_mipi_vcrop_set(config->ispx, config->vcrop_start_line);
    ll_vic_mipi_dt_set(config->ispx, (uint8_t)config->data_type);

    if (config->enable_data_type_check) {
        ll_vic_mipi_dt_check_enable(config->ispx);
    } else {
        ll_vic_mipi_dt_check_disable(config->ispx);
    }

    if (config->enable_horizontal_compare) {
        ll_vic_mipi_hcomp_enable(config->ispx);
    } else {
        ll_vic_mipi_hcomp_disable(config->ispx);
    }

    if (config->enable_vertical_compare) {
        ll_vic_mipi_vcomp_enable(config->ispx);
    } else {
        ll_vic_mipi_vcomp_disable(config->ispx);
    }

    ll_vic_mipi_sync_set(config->ispx, (uint8_t)config->sync_mode);
    ll_vic_mipi_start_delay_set(config->ispx, (uint8_t)config->start_delay);
    ll_vic_mipi_start_ch_set(config->ispx, (uint8_t)config->start_channel);
    ll_vic_mipi_frame_set(config->ispx, (uint8_t)config->sensor_frame_mode);

    ret = hal_vic_apply_common_config(config->ispx, &config->common);
    if (ret != IM_OK) {
        return ret;
    }

    return hal_vic_apply_register_update(config->ispx);
}

error_code_t hal_vic_configure_colorbar(const hal_vic_colorbar_config_t *config)
{
    IM_HAL_PARAM_CHECK(hal_vic_colorbar_config_is_valid(config));

    ll_vic_bf_colorbar_disable(config->ispx);
    ll_vic_bf_colorbar_replace_disable(config->ispx);
    ll_vic_bf_colorbar_hblank_set(config->ispx, config->horizontal_blank);
    ll_vic_bf_colorbar_vblank_set(config->ispx, config->vertical_blank);
    if (config->frame_infinite) {
        ll_vic_bf_colorbar_frame_infinite_enable(config->ispx);
    } else {
        ll_vic_bf_colorbar_frame_infinite_disable(config->ispx);
    }
    ll_vic_bf_colorbar_frame_num_set(config->ispx, config->frame_count);

    if (config->program_colors) {
        for (uint32_t i = 0U; i < HAL_VIC_COLORBAR_COLOR_COUNT; i++) {
            uint32_t value = ll_vic_colorbar_pack_ycbcr(config->colors[i].y, config->colors[i].cb,
                                                        config->colors[i].cr);
            uint32_t value2 = ll_vic_colorbar_pack_ycbcr(config->colors2[i].y,
                                                         config->colors2[i].cb,
                                                         config->colors2[i].cr);
            ll_vic_colorbar_value_set(config->ispx, i, value);
            ll_vic_colorbar2_value_set(config->ispx, i, value2);
        }
    }

    if (config->replace_data_only) {
        ll_vic_bf_colorbar_replace_enable(config->ispx);
    } else {
        ll_vic_bf_colorbar_replace_disable(config->ispx);
        ll_vic_bf_colorbar_enable(config->ispx);
    }

    return hal_vic_apply_register_update(config->ispx);
}

error_code_t hal_vic_disable_colorbar(isp_regs_t *ispx)
{
    IM_HAL_PARAM_CHECK(hal_vic_is_instance(ispx));

    ll_vic_bf_colorbar_disable(ispx);
    ll_vic_bf_colorbar_replace_disable(ispx);
    return hal_vic_apply_register_update(ispx);
}

error_code_t hal_vic_configure_bt656(const hal_vic_bt656_config_t *config)
{
    error_code_t ret;
    uint32_t active_cycles;

    IM_HAL_PARAM_CHECK(hal_vic_bt656_config_is_valid(config));

    active_cycles = hal_vic_calc_bt656_active_cycles(config);

    ret = hal_vic_reset(config->ispx, config->common.timeout_ms);
    if (ret != IM_OK) {
        return ret;
    }

    hal_vic_apply_frame_config(config->ispx, HAL_VIC_INPUT_INTERFACE_BT656,
                               config->width, config->height, active_cycles);

    ll_vic_bt_width_set(config->ispx, (uint8_t)config->bus_width);
    ll_vic_bt_sync_set(config->ispx, (uint8_t)config->sync_order);
    ll_vic_dvp_yuv_set(config->ispx, (uint8_t)config->yuv_order);
    ll_vic_dvp_scan_set(config->ispx, HAL_VIC_SCAN_MODE_PROGRESSIVE);
    ll_vic_dvp_field_set(config->ispx, (uint8_t)config->start_field);

    if (config->enable_hcomp) {
        ll_vic_dvp_hcomp_enable(config->ispx);
    } else {
        ll_vic_dvp_hcomp_disable(config->ispx);
    }

    ret = hal_vic_apply_common_config(config->ispx, &config->common);
    if (ret != IM_OK) {
        return ret;
    }

    return hal_vic_apply_register_update(config->ispx);
}

error_code_t hal_vic_start(isp_regs_t *ispx)
{
    IM_HAL_PARAM_CHECK(hal_vic_is_instance(ispx));

    ll_vic_start(ispx);
    return IM_OK;
}

error_code_t hal_vic_stop(isp_regs_t *ispx)
{
    IM_HAL_PARAM_CHECK(hal_vic_is_instance(ispx));

    ll_vic_stop(ispx);
    return IM_OK;
}

error_code_t hal_vic_read_interrupt_status(const isp_regs_t *ispx, uint32_t *status_out)
{
    IM_HAL_PARAM_CHECK(status_out != NULL);
    IM_HAL_PARAM_CHECK(hal_vic_is_instance(ispx));

    *status_out = ll_vic_irq_status_get(ispx);
    return IM_OK;
}

error_code_t hal_vic_clear_interrupt_status(isp_regs_t *ispx, uint32_t mask)
{
    IM_HAL_PARAM_CHECK(hal_vic_is_instance(ispx));

    ll_vic_irq_status_clear(ispx, mask);
    return IM_OK;
}

error_code_t hal_vic_read_work_state(const isp_regs_t *ispx, uint32_t *state_out)
{
    IM_HAL_PARAM_CHECK(state_out != NULL);
    IM_HAL_PARAM_CHECK(hal_vic_is_instance(ispx));

    *state_out = ll_vic_state_get(ispx);
    return IM_OK;
}

error_code_t hal_vic_regs_dump(const isp_regs_t *ispx)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_VIC_ENABLE_DEBUG_HELPERS)
    const char *name;
    uint32_t index;

    IM_HAL_PARAM_CHECK(hal_vic_is_instance(ispx));

    name = ispx == ISP0 ? "VIC0" : "VIC1";
    IM_LOGI("%s register dump begin", name);

    hal_vic_dump_reg(name, 0x010U, "CTRL", ispx->vic.ctrl);
    hal_vic_dump_reg(name, 0x014U, "RES", ispx->vic.res);
    hal_vic_dump_reg(name, 0x018U, "FRM_ECC", ispx->vic.frm_ecc);
    hal_vic_dump_reg(name, 0x01CU, "IN_INTF", ispx->vic.in_intf);
    hal_vic_dump_reg(name, 0x020U, "IN_DVP", ispx->vic.in_dvp);
    hal_vic_dump_reg(name, 0x024U, "IN_CSI_FMT", ispx->vic.in_csi_fmt);
    hal_vic_dump_reg(name, 0x028U, "IN_HOR_PARA0", ispx->vic.in_hor_para0);
    hal_vic_dump_reg(name, 0x02CU, "IN_HOR_PARA1", ispx->vic.in_hor_para1);
    hal_vic_dump_reg(name, 0x030U, "IN_VER_PARA0", ispx->vic.in_ver_para0);
    hal_vic_dump_reg(name, 0x034U, "IN_VER_PARA1", ispx->vic.in_ver_para1);
    hal_vic_dump_reg(name, 0x038U, "IN_VER_PARA2", ispx->vic.in_ver_para2);
    hal_vic_dump_reg(name, 0x03CU, "IN_VER_PARA3", ispx->vic.in_ver_para3);
    hal_vic_dump_reg(name, 0x040U, "BF_BAR_CTRL", ispx->vic.bf_bar_ctrl);
    hal_vic_dump_reg(name, 0x044U, "BF_BAR_BLANK", ispx->vic.bf_bar_blank);
    hal_vic_dump_reg(name, 0x050U, "PCK_MASK", ispx->vic.pck_mask);
    hal_vic_dump_reg(name, 0x060U, "VLD_LINE_SAV", ispx->vic.vld_line_sav);
    hal_vic_dump_reg(name, 0x064U, "VLD_LINE_EAV", ispx->vic.vld_line_eav);
    hal_vic_dump_reg(name, 0x070U, "VLD_FRM_SAV", ispx->vic.vld_frm_sav);
    hal_vic_dump_reg(name, 0x074U, "VLD_FRM_EAV", ispx->vic.vld_frm_eav);
    hal_vic_dump_reg(name, 0x080U, "DVP_CLK_SEL", ispx->vic.dvp_clk_sel);
    hal_vic_dump_reg(name, 0x08CU, "W_STATE", ispx->vic.w_state);
    hal_vic_dump_reg(name, 0x090U, "VC_CONTROL_CH0_PIX", ispx->vic.vc_control_ch0_pix);
    hal_vic_dump_reg(name, 0x0A0U, "VC_CONTROL_CH0_LINE", ispx->vic.vc_control_ch0_line);

    for (index = 0U; index < VIC_COLOR_BAR_COUNT; ++index) {
        hal_vic_dump_indexed_reg(name, 0x0C0U + (index * 4U),
                                 "COLOR_BAR", index, ispx->vic.color_bar[index]);
    }
    for (index = 0U; index < VIC_COLOR_BAR_COUNT; ++index) {
        hal_vic_dump_indexed_reg(name, 0x0E0U + (index * 4U),
                                 "COLOR_BAR2", index, ispx->vic.color_bar2[index]);
    }

    hal_vic_dump_reg(name, 0x100U, "MIPI_ALL_WIDTH_4BYTE", ispx->vic.mipi_all_width_4byte);
    hal_vic_dump_reg(name, 0x104U, "MIPI_VCROP_DEL01", ispx->vic.mipi_vcrop_del01);
    hal_vic_dump_reg(name, 0x10CU, "MIPI_SENSOR_CONTROL", ispx->vic.mipi_sensor_control);
    hal_vic_dump_reg(name, 0x110U, "MIPI_HCROP_CH0", ispx->vic.mipi_hcrop_ch0);
    hal_vic_dump_reg(name, 0x1A4U, "VC_CONTROL_DELAY", ispx->vic.vc_control_delay);
    hal_vic_dump_reg(name, 0x1A8U, "VC_CONTROL_ROUTE", ispx->vic.vc_control_route);
    hal_vic_dump_reg(name, 0x1B0U, "VC_CONTROL_DELAY_BLK", ispx->vic.vc_control_delay_blk);
    hal_vic_dump_reg(name, 0x1E0U, "INT_STA", ispx->vic.int_sta);
    hal_vic_dump_reg(name, 0x1E8U, "INT_MASK", ispx->vic.int_mask);

    IM_LOGI("%s register dump end", name);
    return IM_OK;
#else
    (void)ispx;
    return IM_ERR_UNSUPPORTED;
#endif
}
