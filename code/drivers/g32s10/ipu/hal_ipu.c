/**
 * @file hal_ipu.c
 * @brief Hardware-only HAL implementation for G32S10 IPU.
 */
#include "hal_ipu.h"

#include <string.h>

#include "hal_cpm.h"
#include "im_check.h"
#include "im_log.h"
#include "im_time.h"
#include "im_utils.h"
#include "ll_ipu.h"

#define IPU_DEFAULT_TIMEOUT_MS 1000U

typedef struct {
    ipu_regs_t *ipux;
    volatile uint32_t pending_irq;
    hal_ipu_irq_callback_t irq_callback;
    void *irq_callback_ctx;
    bool initialized;
} hal_ipu_state_t;

static hal_ipu_state_t s_ipu_state;

static bool ipu_is_valid(const ipu_regs_t *ipux)
{
    return s_ipu_state.initialized && (s_ipu_state.ipux == ipux);
}

static error_code_t wait_idle(ipu_regs_t *ipux, uint32_t timeout_ms)
{
    uint64_t deadline_us = sys_time_get_us() + (uint64_t)timeout_ms * 1000ULL;

    while (!ll_ipu_is_idle(ipux)) {
        if (sys_time_get_us() >= deadline_us) {
            return IM_ERR_TIMEOUT;
        }
    }

    return IM_OK;
}

void hal_ipu_irq_handler(void)
{
    ipu_regs_t *ipux = s_ipu_state.ipux;
    uint32_t status;
    uint32_t irq_status = 0U;

    if (!ipu_is_valid(ipux)) {
        return;
    }

    status = ll_ipu_get_status(ipux);
    if ((status & IPU_STATUS_OUT_END_MASK) != 0U) {
        irq_status |= (uint32_t)HAL_IPU_IRQ_OUT_END;
    }
    if ((status & IPU_STATUS_SIZE_ERR_MASK) != 0U) {
        irq_status |= (uint32_t)HAL_IPU_IRQ_SIZE_ERR;
    }
    if (irq_status == 0U) {
        return;
    }

    s_ipu_state.pending_irq |= irq_status;
    if (ll_ipu_status_has_output_end(status)) {
        ll_ipu_clear_output_end(ipux);
    }
    if (s_ipu_state.irq_callback != NULL) {
        s_ipu_state.irq_callback(ipux, s_ipu_state.pending_irq, s_ipu_state.irq_callback_ctx);
    }
}

error_code_t hal_ipu_init(ipu_regs_t *ipux)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK(ipux == IPU);

    if (s_ipu_state.initialized) {
        return IM_ERR_BUSY;
    }

    memset(&s_ipu_state, 0, sizeof(s_ipu_state));
    s_ipu_state.ipux = ipux;

    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_IPU);
    if (ret != IM_OK) {
        memset(&s_ipu_state, 0, sizeof(s_ipu_state));
        return ret;
    }

    ll_ipu_interrupt_disable(ipux);
    ll_ipu_clear_output_end(ipux);
    ll_ipu_set_buffer_state(ipux, 0U);

    /* A previous run (soft restart of this app, an earlier test, another
     * firmware image) can leave the controller scanning. hal_ipu_config()
     * requires idle, so close any leftover stream here: STOP clears the sticky
     * REFRESH_MODE and is what the FPGA build needs to end a running stream.
     * This is why callers no longer have to issue a stop before init. */
    if (!ll_ipu_is_idle(ipux)) {
        ll_ipu_stop(ipux);
        ret = wait_idle(ipux, IPU_DEFAULT_TIMEOUT_MS);
        if (ret != IM_OK) {
            (void)hal_cpm_clk_disable(HAL_CPM_ID_GATE_IPU);
            memset(&s_ipu_state, 0, sizeof(s_ipu_state));
            return ret;
        }
    }

    s_ipu_state.pending_irq = 0U;
    s_ipu_state.initialized = true;
    return IM_OK;
}

error_code_t hal_ipu_deinit(ipu_regs_t *ipux)
{
    error_code_t ret = IM_OK;

    IM_HAL_PARAM_CHECK(ipu_is_valid(ipux));

    ll_ipu_interrupt_disable(ipux);
    if (!ll_ipu_is_idle(ipux)) {
        ret = hal_ipu_stop(ipux, IPU_DEFAULT_TIMEOUT_MS);
    }
    (void)hal_cpm_clk_disable(HAL_CPM_ID_GATE_IPU);
    memset(&s_ipu_state, 0, sizeof(s_ipu_state));
    return ret;
}

static uint32_t ipu_order_to_hw(hal_ipu_order_t order)
{
    static const uint32_t s_order_table[12] = {
        IPU_ARGB_ORDER_ARGB, IPU_ARGB_ORDER_ARBG, IPU_ARGB_ORDER_AGRB, IPU_ARGB_ORDER_AGBR,
        IPU_ARGB_ORDER_ABRG, IPU_ARGB_ORDER_ABGR, IPU_ARGB_ORDER_RGBA, IPU_ARGB_ORDER_RBGA,
        IPU_ARGB_ORDER_GRBA, IPU_ARGB_ORDER_GBRA, IPU_ARGB_ORDER_BRGA, IPU_ARGB_ORDER_BGRA,
    };

    return s_order_table[(unsigned int)order];
}

static uint32_t ipu_format_to_output_fmt(hal_ipu_format_t format)
{
    switch (format) {
    case HAL_IPU_FORMAT_ARGB8888:
    case HAL_IPU_FORMAT_ARGB1555:
    case HAL_IPU_FORMAT_2BIT:
        return IPU_OUTPUT_FORMAT_ARGB;
    case HAL_IPU_FORMAT_RGB888:
        return IPU_OUTPUT_FORMAT_RGB;
    case HAL_IPU_FORMAT_NV12:
        return IPU_OUTPUT_FORMAT_NV12;
    case HAL_IPU_FORMAT_NV21:
        return IPU_OUTPUT_FORMAT_NV21;
    case HAL_IPU_FORMAT_HSV:
        return IPU_OUTPUT_FORMAT_HSV;
    default:
        return IPU_OUTPUT_FORMAT_ARGB;
    }
}

static uint32_t ipu_background_pic_type(hal_ipu_format_t format)
{
    switch (format) {
    case HAL_IPU_FORMAT_NV12:
        return IPU_OSD_BACKGROUND_PIC_TYPE_NV12;
    case HAL_IPU_FORMAT_YUV422:
        return IPU_OSD_BACKGROUND_PIC_TYPE_YUV422;
    default:
        return IPU_OSD_BACKGROUND_PIC_TYPE_ARGB8888;
    }
}

static uint32_t ipu_ch0_pic_type(hal_ipu_format_t format)
{
    switch (format) {
    case HAL_IPU_FORMAT_RGB888:
        return IPU_OSD_CH0_PIC_TYPE_RGB888;
    case HAL_IPU_FORMAT_NV12:
        return IPU_OSD_CH0_PIC_TYPE_NV12;
    case HAL_IPU_FORMAT_NV21:
        return IPU_OSD_CH0_PIC_TYPE_NV21;
    case HAL_IPU_FORMAT_ARGB1555:
        return IPU_OSD_CH0_PIC_TYPE_ARGB1555;
    case HAL_IPU_FORMAT_2BIT:
        return IPU_OSD_CH0_PIC_TYPE_2BIT;
    default:
        return IPU_OSD_CH0_PIC_TYPE_ARGB8888;
    }
}

static uint32_t ipu_ch0_gs_width_field(hal_ipu_format_t format, uint16_t width)
{
    switch (format) {
    case HAL_IPU_FORMAT_ARGB8888:
    case HAL_IPU_FORMAT_RGB888:
        return (uint32_t)width * 4U;
    case HAL_IPU_FORMAT_ARGB1555:
        return (uint32_t)width * 2U;
    case HAL_IPU_FORMAT_NV12:
    case HAL_IPU_FORMAT_NV21:
    case HAL_IPU_FORMAT_2BIT:
        return width;
    default:
        return width;
    }
}

static bool ipu_format_is_packed_ch0(hal_ipu_format_t format)
{
    switch (format) {
    case HAL_IPU_FORMAT_ARGB8888:
    case HAL_IPU_FORMAT_RGB888:
    case HAL_IPU_FORMAT_ARGB1555:
    case HAL_IPU_FORMAT_2BIT:
        return true;
    default:
        return false;
    }
}

static bool ipu_format_valid(hal_ipu_format_t format)
{
    return (unsigned int)format < (unsigned int)HAL_IPU_FORMAT_COUNT;
}

static bool ipu_order_valid(hal_ipu_order_t order)
{
    return (unsigned int)order < (unsigned int)HAL_IPU_ORDER_COUNT;
}

static bool ipu_background_format_encodable(hal_ipu_format_t format)
{
    return (format == HAL_IPU_FORMAT_ARGB8888) || (format == HAL_IPU_FORMAT_NV12) ||
           (format == HAL_IPU_FORMAT_YUV422);
}

static bool ipu_ch0_format_encodable(hal_ipu_format_t format)
{
    switch (format) {
    case HAL_IPU_FORMAT_ARGB8888:
    case HAL_IPU_FORMAT_ARGB1555:
    case HAL_IPU_FORMAT_RGB888:
    case HAL_IPU_FORMAT_NV12:
    case HAL_IPU_FORMAT_NV21:
    case HAL_IPU_FORMAT_2BIT:
        return true;
    default:
        return false;
    }
}

static bool ipu_output_format_encodable(hal_ipu_format_t format)
{
    return (format == HAL_IPU_FORMAT_ARGB8888) || (format == HAL_IPU_FORMAT_RGB888) ||
           (format == HAL_IPU_FORMAT_NV12) || (format == HAL_IPU_FORMAT_NV21) ||
           (format == HAL_IPU_FORMAT_HSV);
}

static uint32_t ipu_plane_min_stride(hal_ipu_format_t format, uint32_t width)
{
    switch (format) {
    case HAL_IPU_FORMAT_ARGB8888:
    case HAL_IPU_FORMAT_RGB888:
        return width * 4U;
    case HAL_IPU_FORMAT_ARGB1555:
    case HAL_IPU_FORMAT_YUV422:
        return width * 2U;
    case HAL_IPU_FORMAT_2BIT:
        return IM_ALIGN_UP((width + 3U) / 4U, IPU_ALIGNMENT_BYTES);
    default:
        return width;
    }
}

static uint32_t ipu_uv_min_stride(hal_ipu_format_t format, uint32_t width)
{
    if (format == HAL_IPU_FORMAT_HSV) {
        return width * 2U;
    }
    return width;
}

static bool ipu_is_aligned(uint32_t value)
{
    return (value & (IPU_ALIGNMENT_BYTES - 1U)) == 0U;
}

static uint32_t ipu_buffer_to_reg(uint32_t buffers)
{
    uint32_t mask = 0U;

    if ((buffers & HAL_IPU_BUFFER_BK0) != 0U) {
        mask |= IPU_BUFF_STATE_BK_BUFF0_STATE_MASK;
    }
    if ((buffers & HAL_IPU_BUFFER_BK1) != 0U) {
        mask |= IPU_BUFF_STATE_BK_BUFF1_STATE_MASK;
    }
    if ((buffers & HAL_IPU_BUFFER_CH0_0) != 0U) {
        mask |= IPU_BUFF_STATE_CH0_BUFF0_STATE_MASK;
    }
    if ((buffers & HAL_IPU_BUFFER_CH0_1) != 0U) {
        mask |= IPU_BUFF_STATE_CH0_BUFF1_STATE_MASK;
    }
    return mask;
}

ipu_regs_t *hal_ipu_get_instance(void)
{
    return IPU;
}

static error_code_t ipu_validate_controls(const hal_ipu_config_t *config)
{
    IM_HAL_PARAM_CHECK((unsigned int)config->osd_channel0.csc_control <= 2U);
    IM_HAL_PARAM_CHECK((unsigned int)config->osd_channel0.alpha_select <= 2U);
    IM_HAL_PARAM_CHECK((unsigned int)config->osd_background.alpha_select <= 2U);
    IM_HAL_PARAM_CHECK(config->osd_channel0.osdm <= 11U);
    IM_HAL_PARAM_CHECK((unsigned int)config->control.arb_mode <= 1U);
    IM_HAL_PARAM_CHECK((unsigned int)config->control.ch0_priority <= 1U);
    IM_HAL_PARAM_CHECK((unsigned int)config->control.ch1_priority <= 1U);
    IM_HAL_PARAM_CHECK_RETURN((config->control.arb_mode != HAL_IPU_ARB_MODE_FIXED_PRIORITY) ||
                                  (config->control.ch0_priority != config->control.ch1_priority),
                              IM_ERR_INVALID_PARAM);
    return IM_OK;
}

static error_code_t ipu_validate_osd_channel0(const hal_ipu_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(ipu_ch0_format_encodable(config->osd_channel0.format),
                              IM_ERR_UNSUPPORTED);
    IM_HAL_PARAM_CHECK(config->output.format == config->input.format);
    IM_HAL_PARAM_CHECK_RETURN((config->input.format == HAL_IPU_FORMAT_ARGB8888) ||
                                  (config->input.format == HAL_IPU_FORMAT_NV12) ||
                                  (config->input.format == HAL_IPU_FORMAT_YUV422),
                              IM_ERR_UNSUPPORTED);
    IM_HAL_PARAM_CHECK(config->osd_channel0.width <= config->input.width);
    IM_HAL_PARAM_CHECK(config->osd_channel0.height <= config->input.height);
    IM_HAL_PARAM_CHECK(config->osd_channel0.height <= HAL_IPU_OSD_HEIGHT_MAX);
    IM_HAL_PARAM_CHECK(((uint32_t)config->osd_channel0.xpos + config->osd_channel0.width) <=
                       config->input.width);
    IM_HAL_PARAM_CHECK(((uint32_t)config->osd_channel0.ypos + config->osd_channel0.height) <=
                       config->input.height);
    return IM_OK;
}

static error_code_t ipu_validate_channel0_disabled(const hal_ipu_config_t *config)
{
    if (config->output.format == config->input.format) {
        /* Big-image passthrough keeps data values unchanged. In OSD mode the
         * output format follows the background, so YUV422 needs no D_FMT. */
        IM_HAL_PARAM_CHECK_RETURN((config->input.format == HAL_IPU_FORMAT_ARGB8888) ||
                                      (config->input.format == HAL_IPU_FORMAT_NV12) ||
                                      (config->input.format == HAL_IPU_FORMAT_YUV422),
                                  IM_ERR_UNSUPPORTED);
        IM_HAL_PARAM_CHECK_RETURN(!config->control.output_to_dpu ||
                                      (config->output.format == HAL_IPU_FORMAT_RGB888),
                                  IM_ERR_UNSUPPORTED);
        return IM_OK;
    }
    IM_HAL_PARAM_CHECK_RETURN((config->input.format == HAL_IPU_FORMAT_NV12) ||
                                  (config->input.format == HAL_IPU_FORMAT_YUV422),
                              IM_ERR_UNSUPPORTED);
    IM_HAL_PARAM_CHECK_RETURN(ipu_output_format_encodable(config->output.format),
                              IM_ERR_UNSUPPORTED);
    IM_HAL_PARAM_CHECK_RETURN(!config->control.output_to_dpu ||
                                  (config->output.format == HAL_IPU_FORMAT_RGB888),
                              IM_ERR_UNSUPPORTED);
    return IM_OK;
}

static error_code_t ipu_validate_formats(const hal_ipu_config_t *config)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK(ipu_format_valid(config->input.format));
    IM_HAL_PARAM_CHECK(ipu_order_valid(config->input.order));
    IM_HAL_PARAM_CHECK((config->input.width >= HAL_IPU_DIMENSION_MIN) &&
                       (config->input.width <= HAL_IPU_WIDTH_MAX));
    IM_HAL_PARAM_CHECK((config->input.height >= HAL_IPU_DIMENSION_MIN) &&
                       (config->input.height <= HAL_IPU_HEIGHT_MAX));
    IM_HAL_PARAM_CHECK(ipu_format_valid(config->output.format));
    IM_HAL_PARAM_CHECK(ipu_order_valid(config->output.order));
    IM_HAL_PARAM_CHECK(ipu_format_valid(config->osd_channel0.format));
    IM_HAL_PARAM_CHECK(ipu_order_valid(config->osd_channel0.order));
    IM_HAL_PARAM_CHECK(ipu_format_valid(config->osd_background.format));
    IM_HAL_PARAM_CHECK(ipu_order_valid(config->osd_background.order));

    IM_HAL_PARAM_CHECK_RETURN(ipu_background_format_encodable(config->input.format),
                              IM_ERR_UNSUPPORTED);
    if (config->osd_channel0.enable) {
        ret = ipu_validate_osd_channel0(config);
    } else {
        ret = ipu_validate_channel0_disabled(config);
    }
    if (ret != IM_OK) {
        return ret;
    }

    if (config->input.format == HAL_IPU_FORMAT_NV12) {
        IM_HAL_PARAM_CHECK((config->input.width % 2U) == 0U);
        IM_HAL_PARAM_CHECK((config->input.height % 2U) == 0U);
    }
    return IM_OK;
}

static error_code_t ipu_validate_input_planes(const hal_ipu_config_t *config)
{
    uint32_t min_stride;

    IM_HAL_PARAM_CHECK(config->input.y_addr != 0U);
    IM_HAL_PARAM_CHECK(ipu_is_aligned(config->input.y_addr));
    IM_HAL_PARAM_CHECK(ipu_is_aligned(config->input.y_stride));
    min_stride = ipu_plane_min_stride(config->input.format, config->input.width);
    IM_HAL_PARAM_CHECK(config->input.y_stride >= min_stride);
    if (config->input.format == HAL_IPU_FORMAT_NV12) {
        IM_HAL_PARAM_CHECK(config->input.uv_addr != 0U);
        IM_HAL_PARAM_CHECK(ipu_is_aligned(config->input.uv_addr));
        IM_HAL_PARAM_CHECK(ipu_is_aligned(config->input.uv_stride));
        min_stride = ipu_uv_min_stride(config->input.format, config->input.width);
        IM_HAL_PARAM_CHECK(config->input.uv_stride >= min_stride);
    }
    return IM_OK;
}

static error_code_t ipu_validate_output_planes(const hal_ipu_config_t *config)
{
    uint32_t min_stride;

    if (config->control.output_to_dpu) {
        return IM_OK;
    }
    IM_HAL_PARAM_CHECK(config->output.y_addr != 0U);
    IM_HAL_PARAM_CHECK(ipu_is_aligned(config->output.y_addr));
    IM_HAL_PARAM_CHECK(ipu_is_aligned(config->output.y_stride));
    min_stride = ipu_plane_min_stride(config->output.format, config->input.width);
    IM_HAL_PARAM_CHECK(config->output.y_stride >= min_stride);
    if ((config->output.format == HAL_IPU_FORMAT_NV12) ||
        (config->output.format == HAL_IPU_FORMAT_NV21)) {
        IM_HAL_PARAM_CHECK(ipu_is_aligned(config->output.uv_addr));
        IM_HAL_PARAM_CHECK(ipu_is_aligned(config->output.uv_stride));
        min_stride = ipu_uv_min_stride(config->output.format, config->input.width);
        IM_HAL_PARAM_CHECK(config->output.uv_stride >= min_stride);
    } else if (config->output.format == HAL_IPU_FORMAT_HSV) {
        IM_HAL_PARAM_CHECK(ipu_is_aligned(config->output.uv_addr));
        IM_HAL_PARAM_CHECK(ipu_is_aligned(config->output.uv_stride));
        min_stride = ipu_uv_min_stride(config->output.format, config->input.width);
        IM_HAL_PARAM_CHECK(config->output.uv_stride >= min_stride);
        IM_HAL_PARAM_CHECK(ipu_is_aligned(config->output.v_addr));
        IM_HAL_PARAM_CHECK(ipu_is_aligned(config->output.v_stride));
        min_stride = ipu_plane_min_stride(config->output.format, config->input.width);
        IM_HAL_PARAM_CHECK(config->output.v_stride >= min_stride);
    }
    return IM_OK;
}

static error_code_t ipu_validate_channel0_planes(const hal_ipu_config_t *config)
{
    uint32_t min_stride;

    if (!config->osd_channel0.enable) {
        return IM_OK;
    }
    IM_HAL_PARAM_CHECK(config->osd_channel0.y_addr != 0U);
    IM_HAL_PARAM_CHECK(ipu_is_aligned(config->osd_channel0.y_addr));
    IM_HAL_PARAM_CHECK(ipu_is_aligned(config->osd_channel0.y_stride));
    min_stride = ipu_plane_min_stride(config->osd_channel0.format, config->osd_channel0.width);
    IM_HAL_PARAM_CHECK(config->osd_channel0.y_stride >= min_stride);
    if ((config->osd_channel0.format == HAL_IPU_FORMAT_NV12) ||
        (config->osd_channel0.format == HAL_IPU_FORMAT_NV21)) {
        IM_HAL_PARAM_CHECK((config->osd_channel0.width % 2U) == 0U);
        IM_HAL_PARAM_CHECK((config->osd_channel0.height % 2U) == 0U);
        IM_HAL_PARAM_CHECK(config->osd_channel0.uv_addr != 0U);
        IM_HAL_PARAM_CHECK(ipu_is_aligned(config->osd_channel0.uv_addr));
        IM_HAL_PARAM_CHECK(ipu_is_aligned(config->osd_channel0.uv_stride));
        min_stride = ipu_uv_min_stride(config->osd_channel0.format, config->osd_channel0.width);
        IM_HAL_PARAM_CHECK(config->osd_channel0.uv_stride >= min_stride);
    }
    return IM_OK;
}

static error_code_t ipu_validate_config(const hal_ipu_config_t *config)
{
    error_code_t ret;

    ret = ipu_validate_controls(config);
    if (ret != IM_OK) {
        return ret;
    }
    ret = ipu_validate_formats(config);
    if (ret != IM_OK) {
        return ret;
    }
    ret = ipu_validate_input_planes(config);
    if (ret != IM_OK) {
        return ret;
    }
    ret = ipu_validate_output_planes(config);
    if (ret != IM_OK) {
        return ret;
    }
    return ipu_validate_channel0_planes(config);
}

static void ipu_apply_input(ipu_regs_t *ipux, const hal_ipu_config_t *config)
{
    ll_ipu_set_source_addresses(ipux, config->input.y_addr, config->input.uv_addr);
    ll_ipu_set_input_size(ipux, config->input.width, config->input.height);
    ll_ipu_set_source_strides(ipux, config->input.y_stride, config->input.uv_stride);
}

static void ipu_apply_output(ipu_regs_t *ipux, const hal_ipu_config_t *config)
{
    ll_ipu_set_output_format(ipux, ipu_format_to_output_fmt(config->output.format),
                             ipu_order_to_hw(config->output.order));
    ll_ipu_set_output_addresses(ipux, config->output.y_addr, config->output.uv_addr,
                                config->output.v_addr);
    ll_ipu_set_output_strides(ipux, config->output.y_stride, config->output.uv_stride,
                              config->output.v_stride);
}

static void ipu_apply_background(ipu_regs_t *ipux, const hal_ipu_config_t *config)
{
    uint32_t bk_para;

    bk_para = ipu_background_pic_type(config->input.format) << IPU_OSD_CH_BK_PARA_PIC_TYPE_SHIFT;
    if (config->input.format == HAL_IPU_FORMAT_ARGB8888) {
        bk_para |= ipu_order_to_hw(config->input.order) << IPU_OSD_CH_BK_PARA_ARGB_TYPE_SHIFT;
    }
    if (config->osd_background.prem) {
        bk_para |= IPU_OSD_CH_BK_PARA_PREM_MASK;
    }
    if (config->osd_background.mask_en) {
        bk_para |= IPU_OSD_CH_BK_PARA_MASK_EN_MASK;
    }
    bk_para |= ((uint32_t)config->osd_background.global_alpha << IPU_OSD_CH_BK_PARA_GLO_A_SHIFT) &
               IPU_OSD_CH_BK_PARA_GLO_A_MASK;
    bk_para |=
        ((uint32_t)config->osd_background.alpha_select << IPU_OSD_CH_BK_PARA_ALPHA_SEL_SHIFT) &
        IPU_OSD_CH_BK_PARA_ALPHA_SEL_MASK;
    ll_ipu_set_osd_background_parameter(ipux, bk_para);
    ll_ipu_set_osd_background_mask_color(ipux, config->osd_background.bak_argb);
}

static void ipu_apply_channel0(ipu_regs_t *ipux, const hal_ipu_config_t *config)
{
    uint32_t ch0_para;

    ch0_para = 0U;
    if (config->osd_channel0.enable) {
        ch0_para |= IPU_OSD_CH0_PARA_CH0_EN_MASK;
    }
    ch0_para |= ((uint32_t)config->osd_channel0.csc_control << IPU_OSD_CH0_PARA_CSC_CTL_SHIFT) &
                IPU_OSD_CH0_PARA_CSC_CTL_MASK;
    ch0_para |= ((uint32_t)config->osd_channel0.alpha_select << IPU_OSD_CH0_PARA_ALPHA_SEL_SHIFT) &
                IPU_OSD_CH0_PARA_ALPHA_SEL_MASK;
    ch0_para |= ((uint32_t)config->osd_channel0.global_alpha << IPU_OSD_CH0_PARA_GLO_A_SHIFT) &
                IPU_OSD_CH0_PARA_GLO_A_MASK;
    ch0_para |= (ipu_ch0_pic_type(config->osd_channel0.format) << IPU_OSD_CH0_PARA_PIC_TYPE_SHIFT) &
                IPU_OSD_CH0_PARA_PIC_TYPE_MASK;
    if (ipu_format_is_packed_ch0(config->osd_channel0.format)) {
        ch0_para |=
            (ipu_order_to_hw(config->osd_channel0.order) << IPU_OSD_CH0_PARA_ARGB_TYPE_SHIFT) &
            IPU_OSD_CH0_PARA_ARGB_TYPE_MASK;
    }
    if (config->osd_channel0.prem) {
        ch0_para |= IPU_OSD_CH0_PARA_PREM_MASK;
    }
    ch0_para |= ((uint32_t)config->osd_channel0.osdm << IPU_OSD_CH0_PARA_OSDM_SHIFT) &
                IPU_OSD_CH0_PARA_OSDM_MASK;
    if (config->osd_channel0.mask_en) {
        ch0_para |= IPU_OSD_CH0_PARA_MASK_EN_MASK;
    }
    if (config->osd_channel0.pad_sel) {
        ch0_para |= IPU_OSD_CH0_PARA_PAD_SEL_MASK;
    }
    if (config->osd_channel0.osd_sel) {
        ch0_para |= IPU_OSD_CH0_PARA_OSD_SEL_MASK;
    }
    ll_ipu_set_osd_ch0_parameter(ipux, ch0_para);
    ll_ipu_set_osd_ch0_mask_color(ipux, config->osd_channel0.bak_argb);
    ll_ipu_set_osd_ch0_addresses(ipux, config->osd_channel0.y_addr, config->osd_channel0.uv_addr);
    ll_ipu_set_osd_ch0_strides(ipux, config->osd_channel0.y_stride, config->osd_channel0.uv_stride);
    ll_ipu_set_osd_ch0_size(
        ipux, ipu_ch0_gs_width_field(config->osd_channel0.format, config->osd_channel0.width),
        config->osd_channel0.height);
    ll_ipu_set_osd_ch0_position(ipux, config->osd_channel0.xpos, config->osd_channel0.ypos);
}

static void ipu_apply_csc(ipu_regs_t *ipux, const hal_ipu_config_t *config)
{
    const ll_ipu_csc_coefficients_t csc_coefficients = {
        .c00           = config->csc.c00,
        .c01           = config->csc.c01,
        .c02           = config->csc.c02,
        .c10           = config->csc.c10,
        .c11           = config->csc.c11,
        .c12           = config->csc.c12,
        .c20           = config->csc.c20,
        .c21           = config->csc.c21,
        .c22           = config->csc.c22,
        .luma_offset   = config->csc.luma_offset,
        .chroma_offset = config->csc.chroma_offset,
    };

    ll_ipu_set_csc_coefficients(ipux, &csc_coefficients);
}

static void ipu_apply_control(ipu_regs_t *ipux, const hal_ipu_config_t *config)
{
    ll_ipu_set_read_arbiter(ipux, config->control.arb_mode, config->control.ch0_priority,
                            config->control.ch1_priority);
    ll_ipu_set_osd_padding_color(ipux, config->control.osd_lay_padding_argb);
    ll_ipu_set_source_ping_pong_addresses(ipux, config->pingpong.y_addr_pp,
                                          config->pingpong.uv_addr_pp);
    ll_ipu_set_osd_ch0_ping_pong_addresses(ipux, config->pingpong.ch0_y_addr_pp,
                                           config->pingpong.ch0_uv_addr_pp);
    ll_ipu_write_2bit_one_value(ipux, config->two_bit.bit_1);
    ll_ipu_write_2bit_zero_value(ipux, config->two_bit.bit_0);
    ll_ipu_write_2bit_mask(ipux, config->two_bit.mask);
    ll_ipu_set_trigger_config(
        ipux,
        config->control.continuous_mode ? IPU_REFRESH_MODE_CONTINUOUS
                                        : IPU_REFRESH_MODE_SINGLE_FRAME,
        config->control.output_to_dpu ? IPU_OUTPUT_ROUTE_DPU : IPU_OUTPUT_ROUTE_PSRAM, 0U);
    ll_ipu_set_ready_mask(ipux, IPU_REG_CTRL_READY_MASK);
    ll_ipu_set_buffer_state(ipux, 0U);
}

static void ipu_warn_frame_size_if_over_spec(const hal_ipu_config_t *config)
{
    bool background_over_spec =
        (config->input.width > HAL_IPU_SPEC_WIDTH_MAX) ||
        (config->input.height > HAL_IPU_SPEC_HEIGHT_MAX);
    bool channel0_over_spec =
        config->osd_channel0.enable &&
        ((config->osd_channel0.width > HAL_IPU_SPEC_WIDTH_MAX) ||
         (config->osd_channel0.height > HAL_IPU_SPEC_HEIGHT_MAX));

    if (background_over_spec || channel0_over_spec) {
        IM_LOGW("ipu frame size %ux%u, ch0 %ux%u exceeds specification "
                "maximum %ux%u, continuing within hardware limits\n",
                (unsigned int)config->input.width,
                (unsigned int)config->input.height,
                (unsigned int)config->osd_channel0.width,
                (unsigned int)config->osd_channel0.height,
                (unsigned int)HAL_IPU_SPEC_WIDTH_MAX,
                (unsigned int)HAL_IPU_SPEC_HEIGHT_MAX);
    }
}

error_code_t hal_ipu_config(ipu_regs_t *ipux, const hal_ipu_config_t *config)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK(ipu_is_valid(ipux));
    IM_HAL_PARAM_CHECK(config != NULL);
    IM_HAL_STATE_CHECK_RETURN(ll_ipu_is_idle(ipux), IM_ERR_BUSY);

    ret = ipu_validate_config(config);
    if (ret != IM_OK) {
        return ret;
    }

    ipu_warn_frame_size_if_over_spec(config);
    ipu_apply_input(ipux, config);
    ipu_apply_output(ipux, config);
    ipu_apply_background(ipux, config);
    ipu_apply_channel0(ipux, config);
    ipu_apply_csc(ipux, config);
    ipu_apply_control(ipux, config);
    return IM_OK;
}

error_code_t hal_ipu_start(ipu_regs_t *ipux)
{
    IM_HAL_PARAM_CHECK(ipu_is_valid(ipux));

    /* In continuous mode the hardware starts auto-rescanning as soon as
     * REFRESH_MODE is written (measured: MSTATUS already running with RUN 0), so
     * the idle check would wrongly report IM_ERR_BUSY; only single-frame mode
     * must be idle first. Matches the reference ipu_v13.c continuous path. */
    if ((ipux->trigger & IPU_TRIGGER_REFRESH_MODE_MASK) == 0U) {
        IM_HAL_STATE_CHECK_RETURN(ll_ipu_is_idle(ipux), IM_ERR_BUSY);
    }
    ll_ipu_interrupt_enable(ipux);
    ll_ipu_start(ipux);
    return IM_OK;
}

error_code_t hal_ipu_stop(ipu_regs_t *ipux, uint32_t timeout_ms)
{
    IM_HAL_PARAM_CHECK(ipu_is_valid(ipux));
    ll_ipu_interrupt_disable(ipux);
    if (ll_ipu_is_idle(ipux)) {
        return IM_OK;
    }
    ll_ipu_stop(ipux);
    return wait_idle(ipux, timeout_ms);
}

error_code_t hal_ipu_wait_idle(ipu_regs_t *ipux, uint32_t timeout_ms)
{
    IM_HAL_PARAM_CHECK(ipu_is_valid(ipux));
    return wait_idle(ipux, timeout_ms);
}

error_code_t hal_ipu_reset(ipu_regs_t *ipux, uint32_t timeout_ms)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK(ipu_is_valid(ipux));
    ret = wait_idle(ipux, timeout_ms);
    if (ret != IM_OK) {
        return ret;
    }
    ll_ipu_reset(ipux);
    ll_ipu_clear_output_end(ipux);
    s_ipu_state.pending_irq = 0U;
    return IM_OK;
}

error_code_t hal_ipu_update_frame(ipu_regs_t *ipux, uint32_t buf_index,
                                  const hal_ipu_frame_addr_t *addr)
{
    IM_HAL_PARAM_CHECK(ipu_is_valid(ipux));
    IM_HAL_PARAM_CHECK(buf_index <= 1U);
    IM_HAL_PARAM_CHECK(addr != NULL);
    IM_HAL_PARAM_CHECK((ipux->trigger & IPU_TRIGGER_REFRESH_MODE_MASK) != 0U);

    if (buf_index == 0U) {
        ll_ipu_set_source_addresses(ipux, addr->y_addr, addr->uv_addr);
        ll_ipu_set_osd_ch0_addresses(ipux, addr->ch0_y_addr, addr->ch0_uv_addr);
    } else {
        ll_ipu_set_source_ping_pong_addresses(ipux, addr->y_addr, addr->uv_addr);
        ll_ipu_set_osd_ch0_ping_pong_addresses(ipux, addr->ch0_y_addr, addr->ch0_uv_addr);
    }
    ll_ipu_enable_ready_mask(ipux, (uint32_t)(IPU_REG_CTRL_Y_RY_MASK | IPU_REG_CTRL_U_RY_MASK |
                                              IPU_REG_CTRL_OSD_CH0_RY_MASK));
    return IM_OK;
}

error_code_t hal_ipu_buffer_ready_set(ipu_regs_t *ipux, uint32_t buffer_mask)
{
    IM_HAL_PARAM_CHECK(ipu_is_valid(ipux));
    IM_HAL_PARAM_CHECK((buffer_mask != 0U) && ((buffer_mask & ~HAL_IPU_BUFFER_ALL) == 0U));
    ll_ipu_enable_buffer_state(ipux, ipu_buffer_to_reg(buffer_mask));
    return IM_OK;
}

error_code_t hal_ipu_buffer_ready_clear(ipu_regs_t *ipux, uint32_t buffer_mask)
{
    IM_HAL_PARAM_CHECK(ipu_is_valid(ipux));
    IM_HAL_PARAM_CHECK((buffer_mask != 0U) && ((buffer_mask & ~HAL_IPU_BUFFER_ALL) == 0U));
    ll_ipu_disable_buffer_state(ipux, ipu_buffer_to_reg(buffer_mask));
    return IM_OK;
}

error_code_t hal_ipu_irq_status_get(const ipu_regs_t *ipux, uint32_t *irq_status_out)
{
    IM_HAL_PARAM_CHECK(ipu_is_valid(ipux));
    IM_HAL_PARAM_CHECK(irq_status_out != NULL);
    *irq_status_out = s_ipu_state.pending_irq;
    return IM_OK;
}

error_code_t hal_ipu_irq_status_clear(ipu_regs_t *ipux, uint32_t irq_mask)
{
    bool irq_was_enabled;

    IM_HAL_PARAM_CHECK(ipu_is_valid(ipux));
    IM_HAL_PARAM_CHECK((irq_mask != 0U) && ((irq_mask & ~(uint32_t)(HAL_IPU_IRQ_OUT_END |
                                                                    HAL_IPU_IRQ_SIZE_ERR)) == 0U));

    irq_was_enabled = ll_ipu_is_interrupt_enabled(ipux);
    if (irq_was_enabled) {
        ll_ipu_interrupt_disable(ipux);
    }
    s_ipu_state.pending_irq &= ~irq_mask;
    if (irq_was_enabled) {
        ll_ipu_interrupt_enable(ipux);
    }
    return IM_OK;
}

error_code_t hal_ipu_irq_set_callback(ipu_regs_t *ipux, hal_ipu_irq_callback_t callback,
                                      void *user_ctx)
{
    IM_HAL_PARAM_CHECK(ipu_is_valid(ipux));
    s_ipu_state.irq_callback     = callback;
    s_ipu_state.irq_callback_ctx = user_ctx;
    return IM_OK;
}

error_code_t hal_ipu_output_end_clear(ipu_regs_t *ipux)
{
    IM_HAL_PARAM_CHECK(ipu_is_valid(ipux));
    ll_ipu_clear_output_end(ipux);
    return IM_OK;
}

void hal_ipu_csc_set_default_yuv2rgb(hal_ipu_csc_t *csc_out)
{
    IM_HAL_PARAM_CHECK_RETURN_VOID(csc_out != NULL);

    csc_out->c00           = IPU_CSC_YUV_TO_RGB_C00;
    csc_out->c01           = IPU_CSC_YUV_TO_RGB_C01;
    csc_out->c02           = IPU_CSC_YUV_TO_RGB_C02;
    csc_out->c10           = IPU_CSC_YUV_TO_RGB_C10;
    csc_out->c11           = IPU_CSC_YUV_TO_RGB_C11;
    csc_out->c12           = IPU_CSC_YUV_TO_RGB_C12;
    csc_out->c20           = IPU_CSC_YUV_TO_RGB_C20;
    csc_out->c21           = IPU_CSC_YUV_TO_RGB_C21;
    csc_out->c22           = IPU_CSC_YUV_TO_RGB_C22;
    csc_out->luma_offset   = IPU_CSC_LUMA_OFFSET_DEFAULT;
    csc_out->chroma_offset = IPU_CSC_CHROMA_OFFSET_DEFAULT;
}

void hal_ipu_csc_set_default_rgb2yuv(hal_ipu_csc_t *csc_out)
{
    IM_HAL_PARAM_CHECK_RETURN_VOID(csc_out != NULL);

    csc_out->c00           = IPU_CSC_RGB_TO_YUV_C00;
    csc_out->c01           = IPU_CSC_RGB_TO_YUV_C01;
    csc_out->c02           = IPU_CSC_RGB_TO_YUV_C02;
    csc_out->c10           = IPU_CSC_RGB_TO_YUV_C10;
    csc_out->c11           = IPU_CSC_RGB_TO_YUV_C11;
    csc_out->c12           = IPU_CSC_RGB_TO_YUV_C12;
    csc_out->c20           = IPU_CSC_RGB_TO_YUV_C20;
    csc_out->c21           = IPU_CSC_RGB_TO_YUV_C21;
    csc_out->c22           = IPU_CSC_RGB_TO_YUV_C22;
    csc_out->luma_offset   = IPU_CSC_LUMA_OFFSET_DEFAULT;
    csc_out->chroma_offset = IPU_CSC_CHROMA_OFFSET_DEFAULT;
}

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_IPU_ENABLE_DEBUG_HELPERS)
static void ipu_dump_reg(const ipu_regs_t *ipux, uint32_t offset, const char *reg_name,
                         uint32_t value)
{
    (void)ipux;
    IM_LOGI("IPU[0x%03x] %-22s = 0x%08x", (unsigned int)offset, reg_name, (unsigned int)value);
}
#endif

error_code_t hal_ipu_dump_regs(const ipu_regs_t *ipux)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_IPU_ENABLE_DEBUG_HELPERS)
    IM_HAL_PARAM_CHECK(ipu_is_valid(ipux));

    IM_LOGI("IPU register dump begin");
    IM_LOGI("IPU addr: 0x%08x", (unsigned int)(uintptr_t)ipux);

    ipu_dump_reg(ipux, 0x000U, "FM_CTRL", ipux->fm_control);
    ipu_dump_reg(ipux, 0x004U, "STATUS", ipux->status);
    ipu_dump_reg(ipux, 0x008U, "DATA_FORMAT", ipux->data_format);
    ipu_dump_reg(ipux, 0x00CU, "Y_ADDR", ipux->y_addr);
    ipu_dump_reg(ipux, 0x010U, "UV_ADDR", ipux->uv_addr);
    ipu_dump_reg(ipux, 0x018U, "INPUT_SIZE", ipux->input_size);
    ipu_dump_reg(ipux, 0x01CU, "Y_STRIDE", ipux->y_stride);
    ipu_dump_reg(ipux, 0x020U, "UV_STRIDE", ipux->uv_stride);
    ipu_dump_reg(ipux, 0x024U, "OUT_ADDR", ipux->out_addr);
    ipu_dump_reg(ipux, 0x02CU, "OUT_STRIDE", ipux->out_stride);
    ipu_dump_reg(ipux, 0x030U, "OUT_V_ADDR", ipux->out_v_addr);
    ipu_dump_reg(ipux, 0x034U, "OUT_V_STRIDE", ipux->out_v_stride);
    ipu_dump_reg(ipux, 0x064U, "REG_CTRL", ipux->reg_ctrl);
    ipu_dump_reg(ipux, 0x074U, "TRIGGER", ipux->trigger);
    ipu_dump_reg(ipux, 0x07CU, "GLOBAL_CTRL", ipux->global_ctrl);
    ipu_dump_reg(ipux, 0x0B4U, "UV_OUT_ADDR", ipux->uv_out_addr);
    ipu_dump_reg(ipux, 0x0B8U, "UV_OUT_STRIDE", ipux->uv_out_stride);
    ipu_dump_reg(ipux, 0x0BCU, "OSD_CH0_Y_ADDR", ipux->osd_ch0_y_addr);
    ipu_dump_reg(ipux, 0x0C0U, "OSD_CH0_Y_STRIDE", ipux->osd_ch0_y_stride);
    ipu_dump_reg(ipux, 0x0C4U, "OSD_CH0_UV_ADDR", ipux->osd_ch0_uv_addr);
    ipu_dump_reg(ipux, 0x0C8U, "OSD_CH0_UV_STRIDE", ipux->osd_ch0_uv_stride);
    ipu_dump_reg(ipux, 0x0FCU, "OSD_CH0_SIZE", ipux->osd_ch0_size);
    ipu_dump_reg(ipux, 0x10CU, "OSD_CH0_POS", ipux->osd_ch0_pos);
    ipu_dump_reg(ipux, 0x11CU, "OSD_CH0_PARA", ipux->osd_ch0_para);
    ipu_dump_reg(ipux, 0x12CU, "OSD_CH_BK_PARA", ipux->osd_ch_bk_para);
    ipu_dump_reg(ipux, 0x130U, "OSD_CH0_BAK_ARGB", ipux->osd_ch0_bak_argb);
    ipu_dump_reg(ipux, 0x140U, "OSD_CH_B_BAK_ARGB", ipux->osd_ch_b_bak_argb);
    ipu_dump_reg(ipux, 0x148U, "CSC_C0_COEF", ipux->ch0_csc_c0_coef);
    ipu_dump_reg(ipux, 0x14CU, "CSC_C1_COEF", ipux->ch0_csc_c1_coef);
    ipu_dump_reg(ipux, 0x150U, "CSC_C2_COEF", ipux->ch0_csc_c2_coef);
    ipu_dump_reg(ipux, 0x154U, "CSC_C3_COEF", ipux->ch0_csc_c3_coef);
    ipu_dump_reg(ipux, 0x158U, "CSC_C4_COEF", ipux->ch0_csc_c4_coef);
    ipu_dump_reg(ipux, 0x15CU, "CSC_OFFSET_PARA", ipux->ch0_csc_offset_para);
    ipu_dump_reg(ipux, 0x1A8U, "RD_ARB_CTL", ipux->rd_arb_ctl);
    ipu_dump_reg(ipux, 0x1ACU, "CYC_NUM_ONE_FRA", ipux->cyc_num_one_fra);
    ipu_dump_reg(ipux, 0x1B0U, "OSD_LAY_PADDING_ARGB", ipux->osd_lay_padding_argb);
    ipu_dump_reg(ipux, 0x1B4U, "DEBUG_INFO_SIGNALS", ipux->debug_info_signals);
    ipu_dump_reg(ipux, 0x1C0U, "Y_ADDR_PP", ipux->y_addr_pp);
    ipu_dump_reg(ipux, 0x1C4U, "UV_ADDR_PP", ipux->uv_addr_pp);
    ipu_dump_reg(ipux, 0x1C8U, "OSD_CH0_Y_ADDR_PP", ipux->osd_ch0_y_addr_pp);
    ipu_dump_reg(ipux, 0x1CCU, "OSD_CH0_UV_ADDR_PP", ipux->osd_ch0_uv_addr_pp);
    ipu_dump_reg(ipux, 0x1D0U, "BUFFER_STATE", ipux->buffer_state);
    ipu_dump_reg(ipux, 0x1F4U, "TWO_BIT_BIT_1", ipux->two_bit_bit_1);
    ipu_dump_reg(ipux, 0x1F8U, "TWO_BIT_BIT_0", ipux->two_bit_bit_0);
    ipu_dump_reg(ipux, 0x1FCU, "TWO_BIT_MASK", ipux->two_bit_mask);

    IM_LOGI("IPU register dump end");
    return IM_OK;
#else
    (void)ipux;
    return IM_ERR_UNSUPPORTED;
#endif
}
