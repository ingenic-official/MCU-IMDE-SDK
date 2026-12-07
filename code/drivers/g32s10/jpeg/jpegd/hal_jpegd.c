#include "hal_jpegd.h"

#include <inttypes.h>
#include <string.h>

#include "im_cache.h"
#include "im_check.h"
#include "im_debug.h"
#include "im_log.h"
#include "im_time.h"
#include "im_utils.h"

#include "hal_cpm.h"
#include "ll_jpegd.h"

#define JPEGD_ADDR_ALIGN            (16U)
#define JPEGD_RESET_TIMEOUT_US      (1000U)
#define JPEGD_RESET_POLL_US         (1U)

#define JPEGD_CONTROLLER_MAX_FREQ_HZ    (340U * 1000U * 1000U)

#define JPEGD_SPEC_WIDTH_MAX        (1920U)
#define JPEGD_SPEC_HEIGHT_MAX       (1440U)
#define JPEGD_WIDTH_MAX             (3840U)
#define JPEGD_HEIGHT_MAX            (2160U)
#define JPEGD_FRAME_FIELD_MAX       (0xFFFFU)
#define JPEGD_WIDTH_MIN             (8U)
#define JPEGD_HEIGHT_MIN            (8U)

#define JPEGD_TIMEOUT_MS            (1000U)
#define JPEGD_TIMEOUT_THRESHOLD     (0x00ffffffU)

#define JPEGD_RESET_CYCLE           (10U)
#define JPEGD_RESET_CYCLE_MAX       (15U)

#define JPEGD_QT_V                  (1U)
#define JPEGD_HA_V                  (1U)
#define JPEGD_HD_V                  (1U)
#define JPEGD_QT_U                  (1U)
#define JPEGD_HA_U                  (1U)
#define JPEGD_HD_U                  (1U)
#define JPEGD_QT_Y                  (0U)
#define JPEGD_HA_Y                  (0U)
#define JPEGD_HD_Y                  (0U)

#define JPEGD_QT_TABLE_WORDS        (16U)
#define JPEGD_HUFFMIN_WORDS         (16U)
#define JPEGD_HUFFBASE_WORDS        (64U)
#define JPEGD_HUFFSYMB_WORDS        (336U)

typedef struct {
    hal_jpegd_param_t param;
    hal_jpegd_config_t cfg;
    hal_jpegd_frame_t frame;
    uint32_t align_unit_w;
    uint32_t align_unit_h;
    uint32_t width_aligned;
    uint32_t height_aligned;
    uint32_t stride;
    uint32_t mcu_number;
    uint32_t output_size;
    uint32_t rawy_size;
    uint32_t rawc_size;
} hal_jpegd_param_context_t;

typedef struct {
    hal_cpm_id_t module_clock;
    hal_cpm_id_t gate;
    hal_cpm_id_t parent;
    uint32_t max_freq_hz;
} hal_jpegd_clock_resource_t;

static hal_jpegd_param_context_t s_hal_jpegd_ctx;

static hal_jpegd_clock_resource_t s_hal_jpegd_clock_resources = {
    .module_clock = HAL_CPM_ID_CLK_CGU_JPEG,
    .gate = HAL_CPM_ID_GATE_JPEG_DEC,
    .parent = HAL_CPM_ID_CLK_MPLL,
    .max_freq_hz = JPEGD_CONTROLLER_MAX_FREQ_HZ,
};

static void hal_jpegd_default_callback(hal_jpegd_irq_event_t event)
{
    (void)event;
}

static hal_jpegd_callback_t s_hal_jpegd_callback = hal_jpegd_default_callback;

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_JPEGD_ENABLE_DEBUG_HELPERS)
static void hal_jpegd_dump_reg(uint32_t offset,
                               const char *reg_name,
                               uint32_t value)
{
    IM_LOGI("JPEGD[0x%03x] %-30s = 0x%08x",
            (unsigned int)offset,
            reg_name,
            (unsigned int)value);
}

static void hal_jpegd_dump_skipped_reg(uint32_t offset, const char *reg_name)
{
    IM_LOGI("JPEGD[0x%03x] %-30s = <skip>",
            (unsigned int)offset,
            reg_name);
}

#if (HAL_JPEGD_DUMP_READ_TABLES != 0U)
static void hal_jpegd_dump_indexed_reg(uint32_t offset,
                                       const char *reg_name,
                                       uint32_t index,
                                       uint32_t value)
{
    IM_LOGI("JPEGD[0x%03x] %-22s[%03u] = 0x%08x",
            (unsigned int)offset,
            reg_name,
            (unsigned int)index,
            (unsigned int)value);
}
#endif
#endif

static bool hal_jpegd_format_is_valid(hal_jpegd_pixel_format_t format)
{
    return (format == HAL_JPEGD_PIX_FMT_NV12) ||
           (format == HAL_JPEGD_PIX_FMT_YUYV) ||
           (format == HAL_JPEGD_PIX_FMT_Y);
}

static bool hal_jpegd_frame_width_is_valid(const hal_jpegd_param_t *param)
{
    return (param->width >= JPEGD_WIDTH_MIN) &&
           (param->width <= JPEGD_WIDTH_MAX);
}

static bool hal_jpegd_frame_height_is_valid(const hal_jpegd_param_t *param)
{
    return (param->height >= JPEGD_HEIGHT_MIN) &&
           (param->height <= JPEGD_HEIGHT_MAX);
}

static void hal_jpegd_warn_frame_size_if_over_spec(const hal_jpegd_param_t *param)
{
    if ((param->width > JPEGD_SPEC_WIDTH_MAX) ||
        (param->height > JPEGD_SPEC_HEIGHT_MAX)) {
        IM_LOGW("jpegd frame size %ux%u exceeds specification maximum %ux%u, "
                "continuing within hardware limits\n",
                (unsigned int)param->width,
                (unsigned int)param->height,
                (unsigned int)JPEGD_SPEC_WIDTH_MAX,
                (unsigned int)JPEGD_SPEC_HEIGHT_MAX);
    }
}

static bool hal_jpegd_addr_is_valid(uintptr_t addr)
{
    return (addr != 0U) && ((addr & (JPEGD_ADDR_ALIGN - 1U)) == 0U);
}

static bool hal_jpegd_reset_cycle_is_valid(uint32_t reset_cycle)
{
    return reset_cycle <= JPEGD_RESET_CYCLE_MAX;
}

static bool hal_jpegd_tables_are_valid(const hal_jpegd_tables_t *tables)
{
    return (tables != NULL) &&
           (tables->qt_y != NULL) &&
           (tables->qt_u != NULL) &&
           (tables->qt_v != NULL) &&
           (tables->huffmin != NULL) &&
           (tables->huffbase != NULL) &&
           (tables->huffsymb != NULL);
}

static bool hal_jpegd_param_is_valid(const hal_jpegd_param_t *param)
{
    return (param != NULL) &&
           hal_jpegd_frame_width_is_valid(param) &&
           hal_jpegd_frame_height_is_valid(param) &&
           hal_jpegd_format_is_valid(param->out_format) &&
           hal_jpegd_tables_are_valid(&param->tables);
}

static bool hal_jpegd_config_is_valid(const hal_jpegd_config_t *config)
{
    return (config != NULL) &&
           hal_jpegd_reset_cycle_is_valid(config->reset_cycle);
}

static bool hal_jpegd_restart_mcu_num_is_valid(const hal_jpegd_param_context_t *ctx)
{
    return (ctx->cfg.re.restart_mcu_num > 0U) &&
           (ctx->cfg.re.restart_mcu_num <= ctx->mcu_number);
}

static void hal_jpegd_calc_frame_geometry(hal_jpegd_param_context_t *ctx)
{
    const hal_jpegd_param_t *param = &ctx->param;

    switch (param->out_format) {
    case HAL_JPEGD_PIX_FMT_Y:
        ctx->align_unit_w = 8;
        ctx->align_unit_h = 8;
        break;
    case HAL_JPEGD_PIX_FMT_NV12:
        ctx->align_unit_w = 16;
        ctx->align_unit_h = 16;
        break;
    case HAL_JPEGD_PIX_FMT_YUYV:
        ctx->align_unit_w = 16;
        ctx->align_unit_h = 8;
        break;
    default:
        return;
    }

    ctx->width_aligned = IM_ALIGN_UP(param->width, ctx->align_unit_w);
    ctx->height_aligned = IM_ALIGN_UP(param->height, ctx->align_unit_h);

    if (param->out_format == HAL_JPEGD_PIX_FMT_YUYV) {
        ctx->stride = ctx->width_aligned * 2U;
    } else {
        ctx->stride = ctx->width_aligned;
    }

    ctx->rawy_size = ctx->stride * ctx->height_aligned;
    ctx->rawc_size = ctx->stride * ctx->height_aligned / 2U;

    if (param->out_format == HAL_JPEGD_PIX_FMT_NV12) {
        ctx->output_size = ctx->stride * ctx->height_aligned * 3U / 2U;
    } else {
        ctx->output_size = ctx->stride * ctx->height_aligned;
    }

    ctx->mcu_number = (ctx->width_aligned / ctx->align_unit_w) *
                      (ctx->height_aligned / ctx->align_unit_h);
}

static void hal_jpegd_set_param(const hal_jpegd_param_context_t *ctx)
{
    ll_jpegd_set_frame_info(ctx->width_aligned, ctx->height_aligned);
    ll_jpegd_set_line_stride(ctx->stride);
    ll_jpegd_set_code_pixel_number(ctx->output_size);
    ll_jpegd_set_mcu_number(ctx->mcu_number);
    ll_jpegd_set_output_format(ctx->param.out_format);
}

static void hal_jpegd_set_tables(const hal_jpegd_tables_t *tables)
{
    ll_jpegd_set_qt_y(JPEGD_QT_Y);
    ll_jpegd_set_qt_u(JPEGD_QT_U);
    ll_jpegd_set_qt_v(JPEGD_QT_V);
    ll_jpegd_set_hd_y(JPEGD_HD_Y);
    ll_jpegd_set_hd_u(JPEGD_HD_U);
    ll_jpegd_set_hd_v(JPEGD_HD_V);
    ll_jpegd_set_ha_y(JPEGD_HA_Y);
    ll_jpegd_set_ha_u(JPEGD_HA_U);
    ll_jpegd_set_ha_v(JPEGD_HA_V);

    ll_jpegd_set_qt_y_table(tables->qt_y, JPEGD_QT_TABLE_WORDS);
    ll_jpegd_set_qt_u_table(tables->qt_u, JPEGD_QT_TABLE_WORDS);
    ll_jpegd_set_qt_v_table(tables->qt_v, JPEGD_QT_TABLE_WORDS);
    ll_jpegd_set_huffmin_table(tables->huffmin, JPEGD_HUFFMIN_WORDS);
    ll_jpegd_set_huffbase_table(tables->huffbase, JPEGD_HUFFBASE_WORDS);
    ll_jpegd_set_huffsymb_table(tables->huffsymb, JPEGD_HUFFSYMB_WORDS);
}

static void hal_jpegd_set_hw_timeout(const hal_jpegd_config_t *config)
{
    if (config->timeout_en) {
        ll_jpegd_enable_timeout();
        ll_jpegd_enable_timeout_intr();
        ll_jpegd_set_timeout_thrd(config->timeout_threshold);
    } else {
        ll_jpegd_disable_timeout();
        ll_jpegd_disable_timeout_intr();
        ll_jpegd_set_timeout_thrd(0U);
    }
}

static void hal_jpegd_set_restart_markers(const hal_jpegd_param_context_t *ctx)
{
    if (ctx->cfg.re.restart_markers_en) {
        ll_jpegd_enable_restart_markers();
        ll_jpegd_set_restart_marker_mcu_number(ctx->cfg.re.restart_mcu_num);
    } else {
        ll_jpegd_disable_restart_markers();
        ll_jpegd_set_restart_marker_mcu_number(1U);
    }
}

static void hal_jpegd_set_ctrl_config(const hal_jpegd_param_context_t *ctx)
{
    hal_jpegd_set_restart_markers(ctx);
    hal_jpegd_set_hw_timeout(&ctx->cfg);
    ll_jpegd_enable_frame_end_intr();
}

static error_code_t hal_jpegd_set_dst_uv_addr(const hal_jpegd_param_context_t *ctx)
{
    void *uv_addr = ctx->frame.dst_uv_addr;

    if (uv_addr == NULL) {
        uv_addr = (void *)((uintptr_t)ctx->frame.dst_y_addr +
                           (uintptr_t)ctx->rawy_size);
    }
    IM_HAL_PARAM_CHECK_RETURN(hal_jpegd_addr_is_valid((uintptr_t)uv_addr),
                              IM_ERR_INVALID_PARAM);

    ll_jpegd_set_dst_uv_addr((uint32_t)(uintptr_t)uv_addr);
    sys_cache_data_clean_invalidate_by_addr(uv_addr, ctx->rawc_size);
    return IM_OK;
}

static error_code_t hal_jpegd_set_addr(const hal_jpegd_param_context_t *ctx,
                                       const hal_jpegd_frame_t *frame)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(frame->bitstream_addr != NULL,
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(frame->bitstream_size != 0U,
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(frame->dst_buf_size >= ctx->output_size,
                              IM_ERR_NO_SPACE);
    IM_HAL_PARAM_CHECK_RETURN(hal_jpegd_addr_is_valid((uintptr_t)frame->dst_y_addr),
                              IM_ERR_INVALID_PARAM);

    ll_jpegd_set_src_addr((uint32_t)(uintptr_t)frame->bitstream_addr);
    ll_jpegd_set_dst_y_addr((uint32_t)(uintptr_t)frame->dst_y_addr);

    sys_cache_data_clean_by_addr(frame->bitstream_addr, frame->bitstream_size);
    sys_cache_data_clean_invalidate_by_addr(frame->dst_y_addr, ctx->rawy_size);

    if (ctx->param.out_format == HAL_JPEGD_PIX_FMT_NV12) {
        ret = hal_jpegd_set_dst_uv_addr(ctx);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}

void hal_jpegd_struct_init(hal_jpegd_param_t *param,
                           hal_jpegd_config_t *config,
                           hal_jpegd_frame_t *frame)
{
    IM_HAL_PARAM_CHECK_RETURN_VOID(param != NULL);
    IM_HAL_PARAM_CHECK_RETURN_VOID(config != NULL);
    IM_HAL_PARAM_CHECK_RETURN_VOID(frame != NULL);

    (void)memset(param, 0, sizeof(*param));
    (void)memset(frame, 0, sizeof(*frame));
    (void)memset(config, 0, sizeof(*config));

    param->out_format = HAL_JPEGD_PIX_FMT_NV12;

    config->timeout_threshold = JPEGD_TIMEOUT_THRESHOLD;
    config->timeout_ms = JPEGD_TIMEOUT_MS;
    config->reset_cycle = JPEGD_RESET_CYCLE;
}

error_code_t hal_jpegd_reset(const hal_jpegd_config_t *config)
{
    uint32_t timeout_us;
    uint32_t reset_cycle;

    IM_HAL_PARAM_CHECK_RETURN(hal_jpegd_config_is_valid(config),
                              IM_ERR_INVALID_PARAM);

    reset_cycle = config->reset_cycle;
    if (reset_cycle == 0U) {
        reset_cycle = JPEGD_RESET_CYCLE;
    }

    ll_jpegd_set_sw_reset_cycle(reset_cycle);
    ll_jpegd_enable_sw_seq_rst_regs();
    ll_jpegd_enable_seq_reset();

    for (timeout_us = 0U;
         timeout_us < JPEGD_RESET_TIMEOUT_US;
         timeout_us += JPEGD_RESET_POLL_US) {
        if (ll_jpegd_get_reset_end() != 0U) {
            return IM_OK;
        }
        sys_time_delay_us(JPEGD_RESET_POLL_US);
    }

    IM_LOGE("jpegd reset timeout reset_end=%u reset_fsm_done=%u\n",
            (unsigned int)ll_jpegd_get_reset_end(),
            (unsigned int)ll_jpegd_get_reset_fsm_done());
    return IM_ERR_TIMEOUT;
}

static error_code_t hal_jpegd_clock_enable(const hal_jpegd_clock_resource_t *resource)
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

static error_code_t hal_jpegd_clock_disable(const hal_jpegd_clock_resource_t *resource)
{
    error_code_t ret;

    ret = hal_cpm_clk_disable(resource->gate);
    if (ret != IM_OK) {
        return ret;
    }

    return hal_cpm_clk_disable(resource->module_clock);
}

error_code_t hal_jpegd_init(const hal_jpegd_config_t *config)
{
    hal_jpegd_param_context_t *ctx = &s_hal_jpegd_ctx;
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_jpegd_config_is_valid(config),
                              IM_ERR_INVALID_PARAM);

    (void)memset(ctx, 0, sizeof(*ctx));
    s_hal_jpegd_callback = hal_jpegd_default_callback;
    ctx->cfg = *config;

    if (!sys_time_is_initialized()) {
        IM_LOGE("jpegd systick is not initialized\n");
        return IM_ERR_NOT_READY;
    }

    ret = hal_jpegd_clock_enable(&s_hal_jpegd_clock_resources);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_jpegd_reset(&ctx->cfg);
    if (ret != IM_OK) {
        (void)hal_jpegd_clock_disable(&s_hal_jpegd_clock_resources);
        return ret;
    }

    ll_jpegd_disable_all_intr();
    ll_jpegd_clear_all_intr();

    return IM_OK;
}

error_code_t hal_jpegd_deinit(void)
{
    hal_jpegd_param_context_t *ctx = &s_hal_jpegd_ctx;
    error_code_t ret;

    ll_jpegd_disable_all_intr();
    ll_jpegd_clear_all_intr();

    ret = hal_jpegd_reset(&ctx->cfg);
    ll_jpegd_clear_all_intr();

    (void)hal_jpegd_clock_disable(&s_hal_jpegd_clock_resources);

    (void)memset(ctx, 0, sizeof(*ctx));
    s_hal_jpegd_callback = hal_jpegd_default_callback;

    return ret;
}

error_code_t hal_jpegd_set_clock_rate(uint32_t rate_hz)
{
    hal_jpegd_clock_resource_t resources = s_hal_jpegd_clock_resources;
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

uint32_t hal_jpegd_get_clock_rate(void)
{
    hal_jpegd_clock_resource_t resources = s_hal_jpegd_clock_resources;
    uint32_t actual_rate_hz = 0U;

    (void)hal_cpm_clk_get_rate_hz(resources.module_clock, &actual_rate_hz);

    return actual_rate_hz;
}

error_code_t hal_jpegd_callback_register(hal_jpegd_callback_t callback)
{
    s_hal_jpegd_callback = (callback != NULL) ? callback : hal_jpegd_default_callback;
    return IM_OK;
}

void hal_jpegd_irq_handler(void)
{
    uint32_t status;

    status = ll_jpegd_get_intr_status() & JPEGD_INTR_ALL_MASK;
    if (status == 0U) {
        return;
    }

    ll_jpegd_clear_intr_status(status);

    if ((status & JPEGD_TIMEOUT_INTR_MASK) != 0U) {
        IM_LOGE("jpegd hardware timeout\n");
        s_hal_jpegd_callback(HAL_JPEGD_IRQ_EVENT_TIMEOUT);
    } else if ((status & JPEGD_FRAME_END_INTR_MASK) != 0U) {
        s_hal_jpegd_callback(HAL_JPEGD_IRQ_EVENT_FRAME_DONE);
    }
}

error_code_t hal_jpegd_sequence_configure(const hal_jpegd_param_t *param,
                                          const hal_jpegd_config_t *config)
{
    hal_jpegd_param_context_t *ctx = &s_hal_jpegd_ctx;

    IM_HAL_PARAM_CHECK_RETURN(hal_jpegd_param_is_valid(param), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_jpegd_config_is_valid(config), IM_ERR_INVALID_PARAM);

    ctx->param = *param;
    ctx->cfg = *config;
    hal_jpegd_warn_frame_size_if_over_spec(param);
    hal_jpegd_calc_frame_geometry(ctx);

    if (ctx->cfg.re.restart_markers_en) {
        IM_HAL_PARAM_CHECK_RETURN(hal_jpegd_restart_mcu_num_is_valid(ctx),
                                  IM_ERR_INVALID_PARAM);
    }

    hal_jpegd_set_tables(&ctx->param.tables);
    hal_jpegd_set_ctrl_config(ctx);
    hal_jpegd_set_param(ctx);

    return IM_OK;
}

error_code_t hal_jpegd_start_frame(const hal_jpegd_frame_t *frame)
{
    hal_jpegd_param_context_t *ctx = &s_hal_jpegd_ctx;
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(frame != NULL, IM_ERR_INVALID_PARAM);

    ctx->frame = *frame;
    ll_jpegd_clear_all_intr();

    ret = hal_jpegd_set_addr(ctx, &ctx->frame);
    if (ret != IM_OK) {
        return ret;
    }

    ll_jpegd_start();

    return IM_OK;
}

error_code_t hal_jpegd_get_result(hal_jpegd_frame_t *frame)
{
    hal_jpegd_param_context_t *ctx = &s_hal_jpegd_ctx;
    uint32_t output_size;

    IM_HAL_PARAM_CHECK_RETURN(frame != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(frame->dst_y_addr != NULL, IM_ERR_INVALID_PARAM);

    output_size = ll_jpegd_get_output_size();
    if (output_size > frame->dst_buf_size) {
        IM_LOGE("jpegd output size exceeds dst buffer size\n");
        return IM_ERR_NO_SPACE;
    }

    sys_cache_data_invalidate_by_addr(frame->dst_y_addr, ctx->output_size);
    frame->output_size = output_size;

    ll_jpegd_enable_frm_reset();

    return IM_OK;
}

error_code_t hal_jpegd_regs_dump(void)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_JPEGD_ENABLE_DEBUG_HELPERS)
    jpegd_regs_t *jpegdx = JPEGD;
#if (HAL_JPEGD_DUMP_READ_TABLES != 0U)
    uint32_t i;
#endif

    IM_LOGI("JPEGD register dump begin");
    IM_LOGI("JPEGD addr:   0x%08x", (unsigned int)(uintptr_t)jpegdx);

    hal_jpegd_dump_reg(0x000U, "TRIG", jpegdx->trig);
    hal_jpegd_dump_reg(0x004U, "CTRL", jpegdx->ctrl);
    hal_jpegd_dump_reg(0x008U, "NMCU", jpegdx->nmcu);
    hal_jpegd_dump_reg(0x00CU, "FRM_INFO", jpegdx->frm_info);
    hal_jpegd_dump_reg(0x010U, "LINE_STRD", jpegdx->line_strd);
    hal_jpegd_dump_reg(0x014U, "RAWY_ADDR", jpegdx->rawy_addr);
    hal_jpegd_dump_reg(0x018U, "RAWC_ADDR", jpegdx->rawc_addr);
    hal_jpegd_dump_reg(0x01CU, "BS_ADDR", jpegdx->bs_addr);
    hal_jpegd_dump_reg(0x020U, "TIMEOUT_THRD", jpegdx->timeout_thrd);
    hal_jpegd_dump_reg(0x024U, "FORMAT_CTRL", jpegdx->format_ctrl);
    hal_jpegd_dump_reg(0x028U, "CODE_PIX_TOTAL", jpegdx->code_pix_total);
    hal_jpegd_dump_reg(0x02CU, "MARKERS", jpegdx->markers);
    hal_jpegd_dump_reg(0x030U, "POST_READY_KEY0", jpegdx->post_ready_key0);
    hal_jpegd_dump_reg(0x034U, "POST_READY_KEY1", jpegdx->post_ready_key1);
    hal_jpegd_dump_reg(0x038U, "VERSION_NUM", jpegdx->version_num);
    hal_jpegd_dump_reg(0x03CU, "INTR_ENABLE", jpegdx->intr_enable);
    hal_jpegd_dump_reg(0x040U, "INTR_STAT", jpegdx->intr_stat);
    hal_jpegd_dump_skipped_reg(0x044U, "INTR_CLR");
    hal_jpegd_dump_reg(0x100U, "GLB_STAT", jpegdx->glb_stat);
    hal_jpegd_dump_reg(0x104U, "GLB_FSM", jpegdx->glb_fsm);
    hal_jpegd_dump_reg(0x108U, "DEBUG_KEY_INFO", jpegdx->debug_key_info);
    hal_jpegd_dump_reg(0x10CU, "DEBUG_BS_IDX", jpegdx->debug_bs_idx);
    hal_jpegd_dump_reg(0x110U, "DEBUG_BS0_LF", jpegdx->debug_bs0_lf);
    hal_jpegd_dump_reg(0x114U, "DEBUG_BS0_HF", jpegdx->debug_bs0_hf);
    hal_jpegd_dump_reg(0x118U, "DEBUG_RAW_IDX", jpegdx->debug_raw_idx);
    hal_jpegd_dump_reg(0x11CU, "DEBUG_RAW_LF", jpegdx->debug_raw_lf);
    hal_jpegd_dump_reg(0x120U, "DEBUG_RAW_HF", jpegdx->debug_raw_hf);
    hal_jpegd_dump_reg(0x124U, "DEBUG_ETC_STAT", jpegdx->debug_etc_stat);
    hal_jpegd_dump_reg(0x128U, "DEBUG_RT_WORK_CYCLE", jpegdx->debug_rt_work_cycle);
    hal_jpegd_dump_reg(0x12CU, "DEBUG_FE_WORK_CYCLE", jpegdx->debug_fe_work_cycle);
    hal_jpegd_dump_reg(0x130U, "DEBUG_RT_COREDIS_CYCLE", jpegdx->debug_rt_coredis_cycle);
    hal_jpegd_dump_reg(0x134U, "DEBUG_FE_COREDIS_CYCLE", jpegdx->debug_fe_coredis_cycle);
    hal_jpegd_dump_reg(0x138U, "DEBUG_RT_DDR_CNT", jpegdx->debug_rt_ddr_cnt);
    hal_jpegd_dump_reg(0x13CU, "DEBUG_FE_DDR_CNT", jpegdx->debug_fe_ddr_cnt);
    hal_jpegd_dump_reg(0x140U, "DEBUG_FSM_RST_CNT", jpegdx->debug_fsm_rst_cnt);
    hal_jpegd_dump_reg(0x144U, "DEBUG_EXI_STAT0", jpegdx->debug_exi_stat0);
    hal_jpegd_dump_reg(0x148U, "DEBUG_EXI_STAT1", jpegdx->debug_exi_stat1);
    hal_jpegd_dump_reg(0x14CU, "DEBUG_RST_KEY_INFO", jpegdx->debug_rst_key_info);
    hal_jpegd_dump_reg(0x150U, "DEBUG_BUS_STOP_INFO", jpegdx->debug_bus_stop_info);
    hal_jpegd_dump_reg(0x154U, "DEBUG_ETC_OUT_CNT", jpegdx->debug_etc_out_cnt);
    hal_jpegd_dump_reg(0x158U, "DEBUG_EXI_RAWI_CNT", jpegdx->debug_exi_rawi_cnt);
    hal_jpegd_dump_reg(0x15CU, "DEBUG_EXI_RAWO_CNT", jpegdx->debug_exi_rawo_cnt);
    hal_jpegd_dump_reg(0x160U, "DEBUG_ETC_CNT", jpegdx->debug_etc_cnt);
    hal_jpegd_dump_reg(0x164U, "DEBUG_EXI0_CNT", jpegdx->debug_exi0_cnt);
    hal_jpegd_dump_reg(0x168U, "DEBUG_EXI1_CNT", jpegdx->debug_exi1_cnt);
    hal_jpegd_dump_reg(0x16CU, "DEBUG_EXI2_CNT", jpegdx->debug_exi2_cnt);

#if (HAL_JPEGD_DUMP_READ_TABLES != 0U)
    for (i = 0U; i < JPEGD_QT_TABLE_WORDS; i++) {
        hal_jpegd_dump_indexed_reg(0x300U + (i * 4U),
                                   "QT_TAB_Y",
                                   i,
                                   jpegdx->qt_tab_y[i]);
    }

    for (i = 0U; i < JPEGD_QT_TABLE_WORDS; i++) {
        hal_jpegd_dump_indexed_reg(0x340U + (i * 4U),
                                   "QT_TAB_U",
                                   i,
                                   jpegdx->qt_tab_u[i]);
    }

    for (i = 0U; i < JPEGD_QT_TABLE_WORDS; i++) {
        hal_jpegd_dump_indexed_reg(0x380U + (i * 4U),
                                   "QT_TAB_V",
                                   i,
                                   jpegdx->qt_tab_v[i]);
    }

    for (i = 0U; i < JPEGD_HUFFMIN_WORDS; i++) {
        hal_jpegd_dump_indexed_reg(0x400U + (i * 4U),
                                   "HUFFMIN",
                                   i,
                                   jpegdx->huffmin[i]);
    }

    for (i = 0U; i < JPEGD_HUFFBASE_WORDS; i++) {
        hal_jpegd_dump_indexed_reg(0x500U + (i * 4U),
                                   "HUFFBASE",
                                   i,
                                   jpegdx->huffbase[i]);
    }

    for (i = 0U; i < JPEGD_HUFFSYMB_WORDS; i++) {
        hal_jpegd_dump_indexed_reg(0x600U + (i * 4U),
                                   "HUFFSYMB",
                                   i,
                                   jpegdx->huffsymb[i]);
    }
#else
    hal_jpegd_dump_skipped_reg(0x300U, "QT_TAB_Y[16]");
    hal_jpegd_dump_skipped_reg(0x340U, "QT_TAB_U[16]");
    hal_jpegd_dump_skipped_reg(0x380U, "QT_TAB_V[16]");
    hal_jpegd_dump_skipped_reg(0x400U, "HUFFMIN[16]");
    hal_jpegd_dump_skipped_reg(0x500U, "HUFFBASE[64]");
    hal_jpegd_dump_skipped_reg(0x600U, "HUFFSYMB[336]");
#endif

    IM_LOGI("JPEGD register dump end");
    return IM_OK;
#else
    return IM_ERR_UNSUPPORTED;
#endif
}
