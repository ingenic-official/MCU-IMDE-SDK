#include "hal_jpege.h"

#include <inttypes.h>
#include <string.h>

#include "hal_cpm.h"
#include "im_check.h"
#include "im_debug.h"
#include "im_cache.h"
#include "im_log.h"
#include "im_time.h"
#include "im_utils.h"

#include "jpege_qt_data.h"
#include "ll_jpege.h"

#define JPEGE_ADDR_ALIGN                (256U)
#define JPEGE_FRAME_END_CYCLES          (256U)
#define JPEGE_RESET_TIMEOUT_US          (1000U)
#define JPEGE_RESET_POLL_US             (1U)

#define JPEGE_AR_OUTSTANDING_MAX        (14U)

#define JPEGE_WRAP                      (4U)
#define JPEGE_WRAP_MIN                  (2U)
#define JPEGE_WRAP_NV12_MIN             (4U)
#define JPEGE_WRAP_MAX                  (0xffU)

#define JPEGE_AWLEN_MIN                 (0U)
#define JPEGE_AWLEN_MAX                 (3U)

#define JPEGE_RESET_CYCLE               (10U)
#define JPEGE_RESET_CYCLE_MAX           (15U)

#define JPEGE_TIMEOUT_THRESHOLD         (0xffffffffU)

#define JPEGE_QP_MAX                    (98U)

#define JPEGE_SPEC_WIDTH_MAX            (1920U)
#define JPEGE_SPEC_HEIGHT_MAX           (1440U)
#define JPEGE_FRAME_WIDTH_MAX           (3840U)
#define JPEGE_FRAME_HEIGHT_MAX          (2160U)
#define JPEGE_FRAME_FIELD_MAX           (0xFFFFU)
#define JPEGE_WIDTH_MIN                 (256U)
#define JPEGE_HEIGHT_MIN                (256U)

#define JPEGE_QT_Y                      (0U)
#define JPEGE_QT_U                      (1U)
#define JPEGE_QT_V                      (1U)

#define JPEGE_CONTROLLER_MAX_FREQ_HZ    (340U * 1000U * 1000U)

static void hal_jpege_default_callback(hal_jpege_irq_event_t event)
{
    (void)event;
}

static hal_jpege_callback_t s_hal_jpege_callback = hal_jpege_default_callback;

typedef struct {
    hal_cpm_id_t module_clock;
    hal_cpm_id_t gate;
    hal_cpm_id_t parent;
    uint32_t max_freq_hz;
} hal_jpege_clock_resource_t;

typedef struct {
    hal_jpege_param_t param;
    hal_jpege_config_t cfg;
    hal_jpege_frame_t frame;
    uint32_t stride;
    uint32_t align_unit_w;
    uint32_t align_unit_h;
    uint32_t rawy_size;
    uint32_t rawc_size;
    uint32_t mcu_number;
    uint32_t pix_total_num;
} hal_jpege_param_context_t;

static hal_jpege_param_context_t s_hal_jpege_ctx;

static hal_jpege_clock_resource_t s_hal_jpege_clock_resources = {
    .module_clock = HAL_CPM_ID_CLK_CGU_JPEG,
    .gate = HAL_CPM_ID_GATE_JPEG,
    .parent = HAL_CPM_ID_CLK_MPLL,
    .max_freq_hz = JPEGE_CONTROLLER_MAX_FREQ_HZ,
};

static void hal_jpege_reset_frame_if_required(const hal_jpege_param_context_t *ctx);

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_JPEGE_ENABLE_DEBUG_HELPERS)
static void hal_jpege_dump_reg(uint32_t offset,
                               const char *reg_name,
                               uint32_t value)
{
    IM_LOGI("JPEGE[0x%03x] %-30s = 0x%08x",
            (unsigned int)offset,
            reg_name,
            (unsigned int)value);
}

static void hal_jpege_dump_skipped_reg(uint32_t offset, const char *reg_name)
{
    IM_LOGI("JPEGE[0x%03x] %-30s = <skip>",
            (unsigned int)offset,
            reg_name);
}

#if (HAL_JPEGE_DUMP_READ_TABLES != 0U)
static void hal_jpege_dump_indexed_reg(uint32_t offset,
                                       const char *reg_name,
                                       uint32_t index,
                                       uint32_t value)
{
    IM_LOGI("JPEGE[0x%03x] %-22s[%03u] = 0x%08x",
            (unsigned int)offset,
            reg_name,
            (unsigned int)index,
            (unsigned int)value);
}
#endif
#endif

static bool hal_jpege_frame_height_is_valid(const hal_jpege_param_t *param)
{
    return ((param->height >= JPEGE_HEIGHT_MIN) &&
            (param->height <= JPEGE_FRAME_HEIGHT_MAX) &&
            ((param->height & 0x3U) == 0U));
}

static bool hal_jpege_frame_width_is_valid(const hal_jpege_param_t *param)
{
    return ((param->width >= JPEGE_WIDTH_MIN) &&
            (param->width <= JPEGE_FRAME_WIDTH_MAX) &&
            ((param->width & 0x3U) == 0U));
}

static void hal_jpege_warn_frame_size_if_over_spec(const hal_jpege_param_t *param)
{
    if ((param->width > JPEGE_SPEC_WIDTH_MAX) ||
        (param->height > JPEGE_SPEC_HEIGHT_MAX)) {
        IM_LOGW("jpege frame size %ux%u exceeds specification maximum %ux%u, "
                "continuing within hardware limits\n",
                (unsigned int)param->width,
                (unsigned int)param->height,
                (unsigned int)JPEGE_SPEC_WIDTH_MAX,
                (unsigned int)JPEGE_SPEC_HEIGHT_MAX);
    }
}

static bool hal_jpege_pixel_format_is_valid(hal_jpege_pixel_format_t pix_format)
{
    return (pix_format == HAL_JPEGE_PIX_FMT_NV12) ||
           (pix_format == HAL_JPEGE_PIX_FMT_YUYV) ||
           (pix_format == HAL_JPEGE_PIX_FMT_Y) ||
           (pix_format == HAL_JPEGE_PIX_FMT_BAYER);
}

static bool hal_jpege_bayer_format_is_valid(hal_jpege_bayer_format_t bay_fmt)
{
    return (bay_fmt == HAL_JPEGE_BAYER_FMT_RGGB) ||
           (bay_fmt == HAL_JPEGE_BAYER_FMT_BGGR) ||
           (bay_fmt == HAL_JPEGE_BAYER_FMT_GBRG) ||
           (bay_fmt == HAL_JPEGE_BAYER_FMT_GRBG);
}

static bool hal_jpege_qt_mode_is_valid(hal_jpege_qt_mode_t qt_mode)
{
    return (qt_mode == HAL_JPEGE_QT_MODE_HARD) ||
           (qt_mode == HAL_JPEGE_QT_MODE_SOFT);
}

static bool hal_jpege_qt_table_is_valid(hal_jpege_qt_table_t qt_table)
{
    return (qt_table == HAL_JPEGE_QT_TABLE_1) ||
           (qt_table == HAL_JPEGE_QT_TABLE_2);
}

static bool hal_jpege_qk_table_is_valid(hal_jpege_qk_table_t qk_table)
{
    return (qk_table == HAL_JPEGE_QK_TABLE_HIGH_COMPRESSION) ||
           (qk_table == HAL_JPEGE_QK_TABLE_MEDIUM_COMPRESSION) ||
           (qk_table == HAL_JPEGE_QK_TABLE_LOW_COMPRESSION);
}

static bool hal_jpege_shadow_is_valid(hal_jpege_shadow_timing_t shadow)
{
    return (shadow == HAL_JPEGE_SHADOW_NEXT_START) ||
           (shadow == HAL_JPEGE_SHADOW_NEXT_END);
}

static bool hal_jpege_qp_is_valid(uint32_t qp)
{
    return qp <= JPEGE_QP_MAX;
}

static bool hal_jpege_addr_is_valid(uintptr_t addr)
{
    return (addr != 0U && (addr & (JPEGE_ADDR_ALIGN - 1U)) == 0U);
}

static bool hal_jpege_outstanding_is_valid(uint32_t ar_outstanding)
{
    return ar_outstanding <= JPEGE_AR_OUTSTANDING_MAX;
}

static bool hal_jpege_wrap_is_valid(const hal_jpege_param_t *param,
                                    const hal_jpege_config_t *config)
{
    if (param->pix_format == HAL_JPEGE_PIX_FMT_NV12) {
        return (config->wrap >= JPEGE_WRAP_NV12_MIN) &&
               (config->wrap <= JPEGE_WRAP_MAX);
    } else if (param->pix_format == HAL_JPEGE_PIX_FMT_BAYER) {
        return true;
    } else {
        return (config->wrap >= JPEGE_WRAP_MIN) &&
               (config->wrap <= JPEGE_WRAP_MAX);
    }
}

static bool hal_jpege_reset_cycle_is_valid(uint32_t reset_cycle)
{
    return reset_cycle <= JPEGE_RESET_CYCLE_MAX;
}

static bool hal_jpege_awlen_is_valid(uint32_t awlen)
{
    return awlen <= JPEGE_AWLEN_MAX;
}

static bool hal_jpege_param_is_valid(const hal_jpege_param_t *param)
{
    return (param != NULL) &&
           hal_jpege_frame_width_is_valid(param) &&
           hal_jpege_frame_height_is_valid(param) &&
           hal_jpege_pixel_format_is_valid(param->pix_format) &&
           hal_jpege_bayer_format_is_valid(param->bayer_format) &&
           hal_jpege_qp_is_valid(param->qp) &&
           hal_jpege_qk_table_is_valid(param->qk_table);
}

static bool hal_jpege_config_is_valid(const hal_jpege_param_t *param,
                                      const hal_jpege_config_t *config)
{
    return (config != NULL) &&
           hal_jpege_outstanding_is_valid(config->ar_outstanding) &&
           hal_jpege_qt_mode_is_valid(config->codec.qt_mode) &&
           hal_jpege_qt_table_is_valid(config->codec.qt_table) &&
           hal_jpege_awlen_is_valid(config->awlen) &&
           hal_jpege_reset_cycle_is_valid(config->reset_cycle) &&
           hal_jpege_wrap_is_valid(param, config);
}

static bool hal_jpege_restart_nmcu_is_valid(const hal_jpege_param_context_t *ctx)
{
    return ((ctx->cfg.codec.restart_mcu_num > 0U) &&
            (ctx->cfg.codec.restart_mcu_num < ctx->mcu_number));
}

static void hal_jpege_calc_frame_geometry(hal_jpege_param_context_t *ctx)
{
    const hal_jpege_param_t *param = &ctx->param;
    uint32_t aligned_width;
    uint32_t aligned_height;

    switch (param->pix_format) {
    case HAL_JPEGE_PIX_FMT_Y:
        ctx->align_unit_w = 8;
        ctx->align_unit_h = 8;
        break;
    case HAL_JPEGE_PIX_FMT_NV12:
        ctx->align_unit_w = 16;
        ctx->align_unit_h = 16;
        break;
    case HAL_JPEGE_PIX_FMT_YUYV:
        ctx->align_unit_w = 16;
        ctx->align_unit_h = 8;
        break;
    case HAL_JPEGE_PIX_FMT_BAYER:
        ctx->align_unit_w = 16;
        ctx->align_unit_h = 16;
        break;
    default:
        return;
    }

    aligned_width = IM_ALIGN_UP(param->width, ctx->align_unit_w);
    aligned_height = IM_ALIGN_UP(param->height, ctx->align_unit_h);

    ctx->stride = aligned_width;
    if (param->pix_format == HAL_JPEGE_PIX_FMT_YUYV) {
        ctx->stride *= 2U;
    }

    ctx->rawy_size = ctx->stride * aligned_height;
    ctx->rawc_size = ctx->stride * aligned_height / 2U;

    if (param->pix_format == HAL_JPEGE_PIX_FMT_NV12) {
        ctx->pix_total_num = ctx->rawy_size + ctx->rawc_size;
    } else {
        ctx->pix_total_num = ctx->rawy_size;
    }

    ctx->mcu_number = (aligned_width / ctx->align_unit_w) *
                 (aligned_height / ctx->align_unit_h);
}

static void hal_jpege_normalize_trig_config(hal_jpege_param_context_t *ctx)
{
    const hal_jpege_param_t *param = &ctx->param;
    hal_jpege_config_t *config = &ctx->cfg;

    if (param->pix_format == HAL_JPEGE_PIX_FMT_BAYER) {
        if (config->start_auto) {
            IM_LOGW("jpege bayer format does not support auto start, switched to manual start at runtime\n");
            config->start_auto = false;
        }

        if (config->isp_en) {
            IM_LOGW("jpege bayer format does not support ISP input, disabled ISP at runtime\n");
            config->isp_en = false;
        }
    }

    if (!config->isp_en && config->start_auto) {
        IM_LOGW("jpege ISP input is disabled, auto start is not supported, switched to manual start at runtime\n");
        config->start_auto = false;
    }
}

static void hal_jpege_set_trig_mode(const hal_jpege_param_context_t *ctx)
{
    if (ctx->cfg.start_auto) {
        ll_jpege_set_auto_mode();
    } else {
        ll_jpege_set_trig_mode();
    }
}

static void hal_jpege_set_reset_mode(const hal_jpege_param_context_t *ctx)
{
    if (ctx->cfg.reset_auto) {
        ll_jpege_enable_auto_reset();
    } else {
        ll_jpege_disable_auto_reset();
    }
}

static void hal_jpege_set_isp_linkage(const hal_jpege_param_context_t *ctx)
{
    if (ctx->cfg.isp_en) {
        ll_jpege_enable_isp();
    } else {
        ll_jpege_disable_isp();
    }
}

static void hal_jpege_set_hw_timeout(const hal_jpege_config_t *config)
{
    if (config->hw_timeout.is_enabled) {
        ll_jpege_set_enable_time_out();
        ll_jpege_set_timeout_threshold(config->hw_timeout.thrd);
    } else {
        ll_jpege_set_disable_time_out();
        ll_jpege_set_timeout_threshold(0U);
    }
}

static void hal_jpege_set_markers(hal_jpege_param_context_t *ctx)
{
    if (ctx->cfg.codec.restart_markers_en) {
        ll_jpege_enable_restart_markers();
        ll_jpege_set_restart_markers_number(ctx->cfg.codec.restart_mcu_num);
    } else {
        ll_jpege_disable_restart_markers();
        ll_jpege_set_restart_markers_number(1U);
    }
}

static void hal_jpege_set_ctrl_config(hal_jpege_param_context_t *ctx)
{
    hal_jpege_normalize_trig_config(ctx);

    hal_jpege_set_trig_mode(ctx);
    hal_jpege_set_reset_mode(ctx);
    hal_jpege_set_isp_linkage(ctx);
    ll_jpege_set_table_mode(ctx->cfg.codec.qt_mode);
    ll_jpege_set_trig_sw_reset_cycle(ctx->cfg.reset_cycle);
    hal_jpege_set_hw_timeout(&ctx->cfg);
    ll_jpege_set_awlen(ctx->cfg.awlen);

    ll_jpege_set_ctrl_qt(JPEGE_QT_Y, JPEGE_QT_U, JPEGE_QT_V);
}

static error_code_t hal_jpege_set_src_uv_addr(hal_jpege_param_context_t *ctx)
{
    void *uv_addr = ctx->frame.src_uv_addr;

    if (uv_addr == NULL) {
        uv_addr = (void *)((uintptr_t)ctx->frame.src_addr +
                           (uintptr_t)ctx->rawy_size);
    }
    IM_HAL_PARAM_CHECK_RETURN(hal_jpege_addr_is_valid((uintptr_t)uv_addr),
                              IM_ERR_INVALID_PARAM);

    ll_jpege_set_src_uv_addr((uint32_t)(uintptr_t)uv_addr);
    sys_cache_data_clean_by_addr(uv_addr, ctx->rawc_size);
    return IM_OK;
}

static error_code_t hal_jpege_set_addr(hal_jpege_param_context_t *ctx)
{
    hal_jpege_frame_t *frame = &ctx->frame;
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_jpege_addr_is_valid((uintptr_t)frame->src_addr),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_jpege_addr_is_valid((uintptr_t)frame->dst_addr),
                              IM_ERR_INVALID_PARAM);

    ll_jpege_set_src_y_addr((uint32_t)(uintptr_t)frame->src_addr);
    ll_jpege_set_dst_addr((uint32_t)(uintptr_t)frame->dst_addr);

    sys_cache_data_clean_by_addr(frame->src_addr, ctx->rawy_size);
    sys_cache_data_clean_invalidate_by_addr(frame->dst_addr, frame->dst_buf_size);

    if (ctx->param.pix_format == HAL_JPEGE_PIX_FMT_NV12) {
        ret = hal_jpege_set_src_uv_addr(ctx);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}

static void hal_jpege_set_param(hal_jpege_param_context_t *ctx)
{
    hal_jpege_config_t *config = &ctx->cfg;
    hal_jpege_param_t *param = &ctx->param;

    ll_jpege_set_frame_info(param->width, param->height);
    ll_jpege_set_line_stride(ctx->stride);
    ll_jpege_set_mcu_number(ctx->mcu_number);
    ll_jpege_set_ar_outstanding(config->ar_outstanding);
    ll_jpege_set_format((uint32_t)param->pix_format,
                        (uint32_t)param->bayer_format);
    hal_jpege_set_markers(ctx);
    ll_jpege_set_code_pixel_number(ctx->pix_total_num);

    if (param->pix_format != HAL_JPEGE_PIX_FMT_BAYER) {
        ll_jpege_set_wrap(config->wrap);
    }
}

void hal_jpege_struct_init(hal_jpege_param_t *param,
                           hal_jpege_config_t *config,
                           hal_jpege_frame_t *frame)
{
    IM_HAL_PARAM_CHECK_RETURN_VOID(param != NULL);
    IM_HAL_PARAM_CHECK_RETURN_VOID(config != NULL);
    IM_HAL_PARAM_CHECK_RETURN_VOID(frame != NULL);

    (void)memset(param, 0, sizeof(*param));
    (void)memset(config, 0, sizeof(*config));
    (void)memset(frame, 0, sizeof(*frame));

    param->pix_format = HAL_JPEGE_PIX_FMT_NV12;
    param->bayer_format = HAL_JPEGE_BAYER_FMT_RGGB;
    param->qk_table = HAL_JPEGE_QK_TABLE_HIGH_COMPRESSION;

    config->codec.qt_mode = HAL_JPEGE_QT_MODE_HARD;
    config->codec.qt_table = HAL_JPEGE_QT_TABLE_1;
    config->wrap = JPEGE_WRAP;
    config->ar_outstanding = JPEGE_AR_OUTSTANDING_MAX;
    config->awlen = JPEGE_AWLEN_MIN;
    config->reset_cycle = JPEGE_RESET_CYCLE;
    config->hw_timeout.thrd = JPEGE_TIMEOUT_THRESHOLD;
}

static hal_jpege_irq_event_t hal_jpege_irq_event_get(uint32_t status)
{
    if ((status & JPEGE_OVERFLOW_MASK) != 0U) {
        return HAL_JPEGE_IRQ_EVENT_OVERFLOW;
    }

    if ((status & JPEGE_FRAME_START_ABNORMAL_MASK) != 0U) {
        return HAL_JPEGE_IRQ_EVENT_FRAME_START_ABNORMAL;
    }

    if ((status & JPEGE_TIMEOUT_INTERRUPT_MASK) != 0U) {
        return HAL_JPEGE_IRQ_EVENT_TIMEOUT;
    }

    return HAL_JPEGE_IRQ_EVENT_FRAME_DONE;
}

void hal_jpege_irq_handler(void)
{
    hal_jpege_irq_event_t event;
    uint32_t status;

    status = ll_jpege_get_intr_status(JPEGE_ALL_INTR_MASK);
    if (status == 0U) {
        return;
    }

    ll_jpege_clear_intr_status(status);
    event = hal_jpege_irq_event_get(status);
    s_hal_jpege_callback(event);
}

error_code_t hal_jpege_reset(void)
{
    uint32_t timeout_us;

    ll_jpege_enable_trig_sw_seq_rst_regs();
    ll_jpege_enable_seq_reset();
    ll_jpege_enable_frm_reset();
    ll_jpege_enable_fsm_reset();

    for (timeout_us = 0U;
         timeout_us < JPEGE_RESET_TIMEOUT_US;
         timeout_us += JPEGE_RESET_POLL_US) {
        if (ll_jpege_get_reset_fsm_done() != 0U) {
            return IM_OK;
        }
        sys_time_delay_us(JPEGE_RESET_POLL_US);
    }

    IM_LOGE("jpege reset timeout\n");
    return IM_ERR_TIMEOUT;
}

static error_code_t hal_jpege_clock_enable(const hal_jpege_clock_resource_t *resource)
{
    error_code_t ret;

    ret = hal_cpm_clk_set_parent(resource->module_clock, resource->parent);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_set_rate_hz(resource->module_clock, resource->max_freq_hz);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_enable(resource->module_clock);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_enable(resource->gate);
    if (ret != IM_OK) {
        (void)hal_cpm_clk_disable(resource->module_clock);
        return ret;
    }

    return ret;
}

static error_code_t hal_jpege_clock_disable(const hal_jpege_clock_resource_t *resource)
{
    error_code_t ret;

    ret = hal_cpm_clk_disable(resource->gate);
    if (ret != IM_OK) {
        return ret;
    }

    return hal_cpm_clk_disable(resource->module_clock);
}

error_code_t hal_jpege_init(void)
{
    error_code_t ret;

    if (!sys_time_is_initialized()) {
        IM_LOGE("jpege systick is not initialized\n");
        return IM_ERR_NOT_READY;
    }

    ret = hal_jpege_clock_enable(&s_hal_jpege_clock_resources);
    if (ret != IM_OK) {
        return ret;
    }

    if (ll_jpege_get_reset_fsm_done() == 0U) {
        ret = hal_jpege_reset();
        if (ret != IM_OK) {
            (void)hal_jpege_clock_disable(&s_hal_jpege_clock_resources);
            return ret;
        }
    }

    ll_jpege_enable_all_intr();
    ll_jpege_clear_all_intr();
    ll_jpege_set_trig_frm_end_cycles(JPEGE_FRAME_END_CYCLES);

    s_hal_jpege_callback = hal_jpege_default_callback;

    return IM_OK;
}

error_code_t hal_jpege_deinit(void)
{
    error_code_t ret;

    ll_jpege_disable_all_intr();
    ll_jpege_clear_all_intr();

    ret = hal_jpege_reset();

    s_hal_jpege_callback = hal_jpege_default_callback;

    (void)hal_jpege_clock_disable(&s_hal_jpege_clock_resources);

    return ret;
}

error_code_t hal_jpege_set_clock_rate(uint32_t rate_hz)
{
    hal_jpege_clock_resource_t resources = s_hal_jpege_clock_resources;
    error_code_t ret;

    if (rate_hz == 0U) {
        rate_hz = resources.max_freq_hz;
    } else if (rate_hz > resources.max_freq_hz) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_cpm_clk_set_rate_hz(resources.module_clock, rate_hz);
    if (ret != IM_OK) {
        return ret;
    }

    return IM_OK;
}

uint32_t hal_jpege_get_clock_rate(void)
{
    hal_jpege_clock_resource_t resources = s_hal_jpege_clock_resources;
    uint32_t actual_rate_hz = 0U;

    (void)hal_cpm_clk_get_rate_hz(resources.module_clock, &actual_rate_hz);

    return actual_rate_hz;
}

error_code_t hal_jpege_callback_register(hal_jpege_callback_t callback)
{
    s_hal_jpege_callback = (callback != NULL) ? callback : hal_jpege_default_callback;

    return IM_OK;
}

static void hal_jpege_set_soft_mode_config(const hal_jpege_config_t *config)
{
    switch (config->codec.qt_table) {
    case HAL_JPEGE_QT_TABLE_1:
        ll_jpege_set_quant_table(qt_tab1, sizeof(qt_tab1) / sizeof(qt_tab1[0]));
        break;
    case HAL_JPEGE_QT_TABLE_2:
        ll_jpege_set_quant_table(qt_tab2, sizeof(qt_tab2) / sizeof(qt_tab2[0]));
        break;
    default:
        return;
    }
}

static void hal_jpege_set_hard_mode_config(const hal_jpege_config_t *config)
{
    switch (config->codec.qt_table) {
    case HAL_JPEGE_QT_TABLE_1:
        ll_jpege_set_quant_base_table(qt_base1, sizeof(qt_base1) / sizeof(qt_base1[0]));
        break;
    case HAL_JPEGE_QT_TABLE_2:
        ll_jpege_set_quant_base_table(qt_base2, sizeof(qt_base2) / sizeof(qt_base2[0]));
        break;
    default:
        return;
    }
}

static void hal_jpege_set_quant_tables(const hal_jpege_param_context_t *ctx)
{
    const hal_jpege_config_t *config = &ctx->cfg;

    if (config->codec.qt_mode == HAL_JPEGE_QT_MODE_HARD) {
        hal_jpege_set_hard_mode_config(config);
    } else {
        hal_jpege_set_soft_mode_config(config);
    }
}

static void hal_jpege_set_quality(const hal_jpege_param_context_t *ctx)
{
    const hal_jpege_param_t *param = &ctx->param;
    const hal_jpege_config_t *config = &ctx->cfg;

    if (config->codec.qt_mode == HAL_JPEGE_QT_MODE_HARD) {
        ll_jpege_set_qp(param->qp);
    } else {
        ll_jpege_set_qk_table(param->qk_table);;
    }
}

error_code_t hal_jpege_sequence_configure(const hal_jpege_param_t *param,
                                          const hal_jpege_config_t *config)
{
    hal_jpege_param_context_t *ctx = &s_hal_jpege_ctx;

    IM_HAL_PARAM_CHECK_RETURN(param != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_jpege_param_is_valid(param), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_jpege_config_is_valid(param, config), IM_ERR_INVALID_PARAM);

    ctx->param = *param;
    ctx->cfg = *config;
    hal_jpege_warn_frame_size_if_over_spec(param);
    hal_jpege_calc_frame_geometry(ctx);

    if (ctx->cfg.codec.restart_markers_en) {
        IM_HAL_PARAM_CHECK_RETURN(hal_jpege_restart_nmcu_is_valid(ctx),
                                  IM_ERR_INVALID_PARAM);
    }
    hal_jpege_set_quant_tables(ctx);
    hal_jpege_set_ctrl_config(ctx);
    hal_jpege_set_param(ctx);

    return IM_OK;
}

static void hal_jpege_start_trigger_if_required(const hal_jpege_param_context_t *ctx)
{
    if (!ctx->cfg.start_auto) {
        ll_jpege_start();
    }
}

static void hal_jpege_reset_frame_if_required(const hal_jpege_param_context_t *ctx)
{
    if (!ctx->cfg.reset_auto) {
        ll_jpege_enable_frm_reset();
    }
}

error_code_t hal_jpege_start_frame(const hal_jpege_frame_t *frame)
{
    hal_jpege_param_context_t *ctx = &s_hal_jpege_ctx;
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(frame != NULL, IM_ERR_INVALID_PARAM);

    ctx->frame = *frame;
    ll_jpege_clear_all_intr();

    hal_jpege_reset_frame_if_required(ctx);

    ll_jpege_enable_all_intr();

    ret = hal_jpege_set_addr(ctx);
    if (ret != IM_OK) {
        return ret;
    }

    uint32_t frame_count = ll_jpege_get_frm_cnt();

    hal_jpege_set_quality(ctx);
    if (frame_count == 0U) {
        ll_jpege_enable_shadow_cur();
        ll_jpege_set_shadow_flag();
    } else {
        hal_jpege_start_trigger_if_required(ctx);
    }

    return IM_OK;
}

static void hal_jpege_apply_shadow_timing(hal_jpege_shadow_timing_t shadow_timing)
{
    ll_jpege_set_shadow_flag();

    if (shadow_timing == HAL_JPEGE_SHADOW_NEXT_START) {
        ll_jpege_enable_shadow_next_start();
    } else {
        ll_jpege_enable_shadow_next_end();
    }
}

error_code_t hal_jpege_update_qp_with_shadow(hal_jpege_shadow_timing_t shadow_timing, uint32_t qp)
{
    hal_jpege_param_context_t *ctx = &s_hal_jpege_ctx;

    IM_HAL_PARAM_CHECK_RETURN(hal_jpege_qp_is_valid(qp),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_jpege_shadow_is_valid(shadow_timing),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(ctx->cfg.codec.qt_mode == HAL_JPEGE_QT_MODE_HARD,
                              IM_ERR_UNSUPPORTED);

    ll_jpege_set_qp(qp);
    hal_jpege_apply_shadow_timing(shadow_timing);

    ctx->param.qp = qp;

    return IM_OK;
}

error_code_t hal_jpege_update_qk_table_with_shadow(hal_jpege_shadow_timing_t shadow_timing,
                                                   hal_jpege_qk_table_t qk_table)
{
    hal_jpege_param_context_t *ctx = &s_hal_jpege_ctx;

    IM_HAL_PARAM_CHECK_RETURN(hal_jpege_qk_table_is_valid(qk_table),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_jpege_shadow_is_valid(shadow_timing),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(ctx->cfg.codec.qt_mode == HAL_JPEGE_QT_MODE_SOFT,
                              IM_ERR_UNSUPPORTED);

    ll_jpege_set_qk_table((uint32_t)qk_table);
    hal_jpege_apply_shadow_timing(shadow_timing);

    ctx->param.qk_table = qk_table;

    return IM_OK;
}

error_code_t hal_jpege_get_result(hal_jpege_frame_t *frame)
{
    hal_jpege_param_context_t *ctx = &s_hal_jpege_ctx;
    uint32_t output_size;

    IM_HAL_PARAM_CHECK_RETURN(frame != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(frame->dst_addr != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(frame->dst_buf_size != 0U, IM_ERR_INVALID_PARAM);

    output_size = ll_jpege_get_output_size();
    if (output_size > frame->dst_buf_size) {
        IM_LOGE("jpege output size exceeds dst buffer size\n");

        hal_jpege_reset_frame_if_required(ctx);
        return IM_ERR_NO_SPACE;
    }

    frame->output_size = output_size;

    sys_cache_data_invalidate_by_addr(frame->dst_addr, output_size);
    hal_jpege_reset_frame_if_required(ctx);

    return IM_OK;
}

error_code_t hal_jpege_regs_dump(void)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_JPEGE_ENABLE_DEBUG_HELPERS)
    jpege_regs_t *jpegex = JPEGE;
#if (HAL_JPEGE_DUMP_READ_TABLES != 0U)
    uint32_t i;
#endif

    IM_LOGI("JPEGE register dump begin");
    IM_LOGI("JPEGE addr:   0x%08x", (unsigned int)(uintptr_t)jpegex);

    hal_jpege_dump_reg(0x000U, "TRIG", jpegex->trig);
    hal_jpege_dump_reg(0x004U, "CTRL", jpegex->ctrl);
    hal_jpege_dump_reg(0x008U, "NMCU", jpegex->nmcu);
    hal_jpege_dump_reg(0x00CU, "FRM_INFO", jpegex->frm_info);
    hal_jpege_dump_reg(0x010U, "LINE_STRD", jpegex->line_strd);
    hal_jpege_dump_reg(0x014U, "RAWY_ADDR", jpegex->rawy_addr);
    hal_jpege_dump_reg(0x018U, "RAWC_ADDR", jpegex->rawc_addr);
    hal_jpege_dump_reg(0x01CU, "FORMAT_CTRL", jpegex->format_ctrl);
    hal_jpege_dump_reg(0x020U, "WRAP", jpegex->wrap);
    hal_jpege_dump_reg(0x024U, "MARKER", jpegex->marker);
    hal_jpege_dump_reg(0x028U, "CODE_PIX_TOTAL", jpegex->code_pix_total);
    hal_jpege_dump_reg(0x02CU, "POST_RDY_KEY0", jpegex->post_rdy_key0);
    hal_jpege_dump_reg(0x030U, "POST_RDY_KEY1", jpegex->post_rdy_key1);
    hal_jpege_dump_reg(0x034U, "BS_ADDR", jpegex->bs_addr);
    hal_jpege_dump_reg(0x038U, "TIMEOUT_THRD", jpegex->timeout_thrd);
    hal_jpege_dump_reg(0x040U, "VERSION_NUM", jpegex->version_num);
    hal_jpege_dump_reg(0x100U, "GLB_STAT", jpegex->glb_stat);
    hal_jpege_dump_reg(0x104U, "GLB_FSM", jpegex->glb_fsm);
    hal_jpege_dump_reg(0x108U, "GLB_FE_FRM_CNT", jpegex->glb_fe_frm_cnt);
    hal_jpege_dump_reg(0x10CU, "INTR_ENABLE", jpegex->intr_enable);
    hal_jpege_dump_reg(0x110U, "INTR_STAT", jpegex->intr_stat);
    hal_jpege_dump_skipped_reg(0x114U, "INTR_CLR");
    hal_jpege_dump_reg(0x118U, "DEBUG_RT_LINE_END_CNT", jpegex->debug_rt_line_end_cnt);
    hal_jpege_dump_reg(0x11CU, "DEBUG_FE_LINE_END_CNT", jpegex->debug_fe_line_end_cnt);
    hal_jpege_dump_reg(0x120U, "DEBUG_RBUF_STAT", jpegex->debug_rbuf_stat);
    hal_jpege_dump_reg(0x124U, "DEBUG_BSB_STAT", jpegex->debug_bsb_stat);
    hal_jpege_dump_reg(0x128U, "DEBUG_KEY_INFO", jpegex->debug_key_info);
    hal_jpege_dump_reg(0x12CU, "DEBUG_BS_IDX", jpegex->debug_bs_idx);
    hal_jpege_dump_reg(0x130U, "DEBUG_BS0_LF", jpegex->debug_bs0_lf);
    hal_jpege_dump_reg(0x134U, "DEBUG_BS0_HF", jpegex->debug_bs0_hf);
    hal_jpege_dump_reg(0x140U, "DEBUG_ETC_ADDR", jpegex->debug_etc_addr);
    hal_jpege_dump_reg(0x144U, "DEBUG_ETC_INFO", jpegex->debug_etc_info);
    hal_jpege_dump_reg(0x148U, "DEBUG_ETC_RDATA0", jpegex->debug_etc_rdata0);
    hal_jpege_dump_reg(0x14CU, "DEBUG_ETC_RDATA1", jpegex->debug_etc_rdata1);
    hal_jpege_dump_reg(0x150U, "DEBUG_ETC_STAT", jpegex->debug_etc_stat);
    hal_jpege_dump_reg(0x154U, "DEBUG_WRAP_IDX", jpegex->debug_wrap_idx);
    hal_jpege_dump_reg(0x158U, "DEBUG_FRM_Y_ADDR", jpegex->debug_frm_y_addr);
    hal_jpege_dump_reg(0x15CU, "DEBUG_FRM_C_ADDR", jpegex->debug_frm_c_addr);
    hal_jpege_dump_reg(0x160U, "DEBUG_RT_ARRDY_UNRESP_CNT", jpegex->debug_rt_arrdy_unresp_cnt);
    hal_jpege_dump_reg(0x164U, "DEBUG_FE_ARRDY_UNRESP_CNT", jpegex->debug_fe_arrdy_unresp_cnt);
    hal_jpege_dump_reg(0x168U, "DEBUG_RT_RVLD_UNRESP_CNT", jpegex->debug_rt_rvld_unresp_cnt);
    hal_jpege_dump_reg(0x16CU, "DEBUG_FE_RVLD_UNRESP_CNT", jpegex->debug_fe_rvld_unresp_cnt);
    hal_jpege_dump_reg(0x170U, "DEBUG_RT_ISP_WORK_CYCLE", jpegex->debug_rt_isp_work_cycle);
    hal_jpege_dump_reg(0x174U, "DEBUG_FE_ISP_WORK_CYCLE", jpegex->debug_fe_isp_work_cycle);
    hal_jpege_dump_reg(0x178U, "DEBUG_RT_WAIT_ISP_CYCLE", jpegex->debug_rt_wait_isp_cycle);
    hal_jpege_dump_reg(0x17CU, "DEBUG_FE_WAIT_ISP_CYCLE", jpegex->debug_fe_wait_isp_cycle);
    hal_jpege_dump_reg(0x180U, "DEBUG_RT_BUF_FULL_CNT", jpegex->debug_rt_buf_full_cnt);
    hal_jpege_dump_reg(0x184U, "DEBUG_FE_BUF_FULL_CNT", jpegex->debug_fe_buf_full_cnt);
    hal_jpege_dump_reg(0x188U, "DEBUG_RT_AWRDY_UNRESP_CNT", jpegex->debug_rt_awrdy_unresp_cnt);
    hal_jpege_dump_reg(0x18CU, "DEBUG_FE_AWRDY_UNRESP_CNT", jpegex->debug_fe_awrdy_unresp_cnt);
    hal_jpege_dump_reg(0x190U, "DEBUG_RT_WORK_CYCLE", jpegex->debug_rt_work_cycle);
    hal_jpege_dump_reg(0x194U, "DEBUG_FE_WORK_CYCLE", jpegex->debug_fe_work_cycle);
    hal_jpege_dump_reg(0x198U, "DEBUG_RT_COREDIS_CYCLE", jpegex->debug_rt_coredis_cycle);
    hal_jpege_dump_reg(0x19CU, "DEBUG_FE_COREDIS_CYCLE", jpegex->debug_fe_coredis_cycle);
    hal_jpege_dump_reg(0x1A0U, "DEBUG_RT_DDR_CNT", jpegex->debug_rt_ddr_cnt);
    hal_jpege_dump_reg(0x1A4U, "DEBUG_FE_DDR_CNT", jpegex->debug_fe_ddr_cnt);
    hal_jpege_dump_reg(0x1A8U, "DEBUG_DDR_RLST_CNT", jpegex->debug_ddr_rlst_cnt);
    hal_jpege_dump_reg(0x1ACU, "DEBUG_RT_RBUF_OUT_CNT", jpegex->debug_rt_rbuf_out_cnt);
    hal_jpege_dump_reg(0x1B0U, "DEBUG_FE_RBUF_OUT_CNT", jpegex->debug_fe_rbuf_out_cnt);
    hal_jpege_dump_reg(0x1B4U, "DEBUG_FSM_RST_CNT", jpegex->debug_fsm_rst_cnt);
    hal_jpege_dump_reg(0x1B8U, "DEBUG_EXI_STAT", jpegex->debug_exi_stat);
    hal_jpege_dump_reg(0x1BCU, "DEBUG_RT_OVERFLOW_INFO", jpegex->debug_rt_overflow_info);
    hal_jpege_dump_reg(0x1C0U, "DEBUG_FE_OVERFLOW_INFO", jpegex->debug_fe_overflow_info);
    hal_jpege_dump_reg(0x1C4U, "DEBUG_FRM_START_CNT", jpegex->debug_frm_start_cnt);
    hal_jpege_dump_reg(0x1C8U, "DEBUG_INTC_CNT", jpegex->debug_intc_cnt);
    hal_jpege_dump_reg(0x1CCU, "DEBUG_RT_INTC_INFO", jpegex->debug_rt_intc_info);
    hal_jpege_dump_reg(0x1D0U, "DEBUG_FE_INTC_INFO", jpegex->debug_fe_intc_info);
    hal_jpege_dump_reg(0x1D4U, "DEBUG_RT_BS_LEN", jpegex->debug_rt_bs_len);
    hal_jpege_dump_reg(0x1D8U, "DEBUG_RT_BS_TAIL", jpegex->debug_rt_bs_tail);
    hal_jpege_dump_reg(0x1DCU, "DEBUG_RST_KEY_INFO", jpegex->debug_rst_key_info);
    hal_jpege_dump_reg(0x1E0U, "DEBUG_BUS_STOP_INFO", jpegex->debug_bus_stop_info);

#if (HAL_JPEGE_DUMP_READ_TABLES != 0U)
    for (i = 0U; i < 32U; i++) {
        hal_jpege_dump_indexed_reg(0x300U + (i * 4U),
                                   "QT_BASE_TAB",
                                   i,
                                   jpegex->qt_base_tab[i]);
    }

    for (i = 0U; i < 384U; i++) {
        hal_jpege_dump_indexed_reg(0x400U + (i * 4U),
                                   "QT_TAB",
                                   i,
                                   jpegex->qt_tab[i]);
    }
#else
    hal_jpege_dump_skipped_reg(0x300U, "QT_BASE_TAB[32]");
    hal_jpege_dump_skipped_reg(0x400U, "QT_TAB[384]");
#endif

    IM_LOGI("JPEGE register dump end");
    return IM_OK;
#else
    return IM_ERR_UNSUPPORTED;
#endif
}
