#include "hal_isp_wdma.h"
#include "hal_vic.h"

#include "im_check.h"
#include "im_log.h"
#include "im_time.h"
#include "ll_vic.h"

#define HAL_ISP_WDMA_RESET_DELAY_US 10U

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_VIC_ENABLE_DEBUG_HELPERS)
static void hal_isp_wdma_dump_reg(const char *wdma_name, uint32_t offset,
                                  const char *reg_name, uint32_t value)
{
    IM_LOGI("%s[0x%04x] %-14s = 0x%08x", wdma_name, (unsigned int)offset,
            reg_name, (unsigned int)value);
}
#endif

static bool hal_isp_wdma_mux_sel_is_valid(hal_isp_wdma_mux_sel_t mux_sel)
{
    switch (mux_sel) {
    case HAL_ISP_WDMA_MUX_SEL_RAW_PATH:
    case HAL_ISP_WDMA_MUX_SEL_YUV422_PATH:
    case HAL_ISP_WDMA_MUX_SEL_DMSC_YUV_PATH:
        return true;
    default:
        return false;
    }
}

static bool hal_isp_wdma_dump_data_type_is_valid(hal_isp_wdma_dump_data_type_t data_type)
{
    switch (data_type) {
    case HAL_ISP_WDMA_DUMP_DATA_TYPE_RAW8_OR_Y:
    case HAL_ISP_WDMA_DUMP_DATA_TYPE_RAW10_12_16_OR_UV:
    case HAL_ISP_WDMA_DUMP_DATA_TYPE_RAW32_OR_RGB888:
    case HAL_ISP_WDMA_DUMP_DATA_TYPE_YUV420_DUAL:
    case HAL_ISP_WDMA_DUMP_DATA_TYPE_DOL_RAW16_DUAL:
    case HAL_ISP_WDMA_DUMP_DATA_TYPE_YUV422_DUAL:
        return true;
    default:
        return false;
    }
}

static bool hal_isp_wdma_dump_data_order_is_valid(uint32_t data_order)
{
    return data_order <= HAL_ISP_WDMA_DUMP_DATA_ORDER_MAX;
}

static bool hal_isp_wdma_address_is_valid(uint32_t address)
{
    return ((address & (HAL_ISP_WDMA_ADDRESS_ALIGNMENT - 1U)) == 0U) &&
           (address <= HAL_ISP_WDMA_ADDRESS_MAX);
}

static bool hal_isp_wdma_stride_is_valid(uint32_t stride)
{
    return (stride == 0U) ||
           (((stride & (HAL_ISP_WDMA_STRIDE_ALIGNMENT - 1U)) == 0U) &&
            (stride <= HAL_ISP_WDMA_STRIDE_MAX));
}

static bool hal_isp_wdma_priority_level_is_valid(uint32_t priority_level)
{
    return priority_level <= HAL_ISP_WDMA_PRIORITY_LEVEL_MAX;
}

static bool hal_isp_wdma_priority_limit_is_valid(uint32_t priority_limit)
{
    return priority_limit <= HAL_ISP_WDMA_PRIORITY_LIMIT_MAX;
}

static bool hal_isp_wdma_is_instance(const isp_regs_t *ispx)
{
    return ll_vic_is_instance(ispx);
}

static bool hal_isp_wdma_config_is_valid(const hal_isp_wdma_config_t *config)
{
    return (config != NULL) &&
           hal_isp_wdma_is_instance(config->ispx) &&
           hal_isp_wdma_mux_sel_is_valid(config->static_config.mux_sel) &&
           hal_isp_wdma_dump_data_type_is_valid(config->static_config.dump_data_type) &&
           hal_isp_wdma_dump_data_order_is_valid(config->static_config.dump_data_order) &&
           hal_isp_wdma_stride_is_valid(config->static_config.stride) &&
           hal_isp_wdma_stride_is_valid(config->static_config.chroma_stride) &&
           hal_isp_wdma_priority_level_is_valid(config->static_config.y_priority_level) &&
           hal_isp_wdma_priority_limit_is_valid(config->static_config.y_priority_limit) &&
           hal_isp_wdma_priority_level_is_valid(config->static_config.chroma_priority_level) &&
           hal_isp_wdma_priority_limit_is_valid(config->static_config.chroma_priority_limit);
}

static bool hal_isp_wdma_frame_config_is_valid(const hal_isp_wdma_frame_config_t *frame_config)
{
    return (frame_config != NULL) &&
           hal_isp_wdma_is_instance(frame_config->ispx) &&
           hal_isp_wdma_address_is_valid(frame_config->start_address) &&
           (!frame_config->enable_chroma ||
            hal_isp_wdma_address_is_valid(frame_config->chroma_start_address));
}

void hal_isp_wdma_struct_init(hal_isp_wdma_config_t *config)
{
    static const hal_isp_wdma_config_t default_config = HAL_ISP_WDMA_DEFAULT_CONFIG_INIT;

    IM_HAL_PARAM_CHECK_RETURN_VOID(config != NULL);

    *config = default_config;
}

void hal_isp_wdma_frame_struct_init(hal_isp_wdma_frame_config_t *frame_config)
{
    static const hal_isp_wdma_frame_config_t default_config =
        HAL_ISP_WDMA_DEFAULT_FRAME_CONFIG_INIT;

    IM_HAL_PARAM_CHECK_RETURN_VOID(frame_config != NULL);

    *frame_config = default_config;
}

error_code_t hal_isp_wdma_configure(const hal_isp_wdma_config_t *config)
{
    IM_HAL_PARAM_CHECK(hal_isp_wdma_config_is_valid(config));

    ll_isp_wdma_set_mux_sel(config->ispx, (uint8_t)config->static_config.mux_sel);
    ll_isp_wdma_set_dump_data_type(config->ispx, (uint8_t)config->static_config.dump_data_type);
    ll_isp_wdma_set_dump_data_order(config->ispx, (uint8_t)config->static_config.dump_data_order);
    ll_isp_wdma_set_stride(config->ispx, config->static_config.stride);
    ll_isp_wdma_set_chroma_stride(config->ispx, config->static_config.chroma_stride);
    ll_isp_wdma_set_y_priority_level(config->ispx, (uint8_t)config->static_config.y_priority_level);
    ll_isp_wdma_set_y_priority_limit(config->ispx, config->static_config.y_priority_limit);
    ll_isp_wdma_set_chroma_priority_level(config->ispx,
                                          (uint8_t)config->static_config.chroma_priority_level);
    ll_isp_wdma_set_chroma_priority_limit(config->ispx,
                                          config->static_config.chroma_priority_limit);

    return IM_OK;
}

static void hal_isp_wdma_decode_address_fifo_state(uint32_t raw,
                                                   hal_isp_wdma_address_fifo_state_t *state_out)
{
    state_out->raw = raw;
    state_out->data_count = ll_isp_wdma_get_address_fifo_data_count_from_raw(raw);
    state_out->free_count = ll_isp_wdma_get_address_fifo_free_count_from_raw(raw);
    state_out->full = ll_isp_wdma_is_address_fifo_full_from_raw(raw);
    state_out->empty = ll_isp_wdma_is_address_fifo_empty_from_raw(raw);

    /* Trust the reading only when the counts add up to the FIFO depth and the
     * full/empty flags match, so a bogus DBG_0x_0x read never triggers a reset. */
    state_out->valid =
        ((state_out->data_count + state_out->free_count) == HAL_ISP_WDMA_ADDRESS_FIFO_DEPTH) &&
        (state_out->full == (state_out->free_count == 0U)) &&
        (state_out->empty == (state_out->data_count == 0U));
}

error_code_t hal_isp_wdma_read_address_fifo(const isp_regs_t *ispx,
                                            hal_isp_wdma_address_fifo_t *fifo_out)
{
    IM_HAL_PARAM_CHECK(fifo_out != NULL);
    IM_HAL_PARAM_CHECK(hal_isp_wdma_is_instance(ispx));

    hal_isp_wdma_decode_address_fifo_state(ll_isp_wdma_read_y_start_address_debug_raw(ispx),
                                           &fifo_out->y_start);
    hal_isp_wdma_decode_address_fifo_state(ll_isp_wdma_read_chroma_start_address_debug_raw(ispx),
                                           &fifo_out->chroma_start);
    return IM_OK;
}

static bool hal_isp_wdma_address_fifo_is_full(const hal_isp_wdma_frame_config_t *frame_config)
{
    /* A wrong address keeps the reading inconsistent: warn once. */
    static bool s_invalid_state_reported;
    /* A failed read leaves valid false, i.e. skip the full check. */
    hal_isp_wdma_address_fifo_t fifo = {0};

    (void)hal_isp_wdma_read_address_fifo(frame_config->ispx, &fifo);

    if (!fifo.y_start.valid) {
        if (!s_invalid_state_reported) {
            s_invalid_state_reported = true;
            IM_LOGW("WDMA address FIFO state is not self-consistent "
                    "(DBG_00_00=0x%08x data=%u free=%u full=%u empty=%u); "
                    "address FIFO check disabled",
                    (unsigned int)fifo.y_start.raw,
                    (unsigned int)fifo.y_start.data_count,
                    (unsigned int)fifo.y_start.free_count,
                    (unsigned int)fifo.y_start.full,
                    (unsigned int)fifo.y_start.empty);
        }
        return false;
    }

    if (fifo.y_start.full) {
        return true;
    }

    return frame_config->enable_chroma && fifo.chroma_start.valid && fifo.chroma_start.full;
}

static error_code_t hal_isp_wdma_recover_address_fifo(isp_regs_t *ispx,
                                                      const hal_isp_wdma_static_config_t *static_config)
{
    hal_isp_wdma_address_fifo_t fifo;
    hal_isp_wdma_config_t config;
    error_code_t ret;

    (void)hal_isp_wdma_read_address_fifo(ispx, &fifo);
    IM_LOGW("WDMA address FIFO full (DBG_00_00=0x%08x data=%u free=%u, "
            "DBG_01_01=0x%08x data=%u free=%u)",
            (unsigned int)fifo.y_start.raw,
            (unsigned int)fifo.y_start.data_count,
            (unsigned int)fifo.y_start.free_count,
            (unsigned int)fifo.chroma_start.raw,
            (unsigned int)fifo.chroma_start.data_count,
            (unsigned int)fifo.chroma_start.free_count);

    /* A full FIFO overwrites entries abnormally, so reset it first; SOFT_RESET
     * also clears the static configuration, hence the re-apply. */
    ret = hal_isp_wdma_reset(ispx);
    if (ret != IM_OK) {
        return ret;
    }

    hal_isp_wdma_struct_init(&config);
    config.ispx = ispx;
    config.static_config = *static_config;
    return hal_isp_wdma_configure(&config);
}

error_code_t hal_isp_wdma_start_frame(const hal_isp_wdma_frame_config_t *frame_config,
                                      const hal_isp_wdma_static_config_t *static_config)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK(hal_isp_wdma_frame_config_is_valid(frame_config));
    IM_HAL_PARAM_CHECK(static_config != NULL);

    /* Check DBG_00_00/DBG_01_01 first; when full, reset and re-apply static config. */
    if (hal_isp_wdma_address_fifo_is_full(frame_config)) {
        ret = hal_isp_wdma_recover_address_fifo(frame_config->ispx, static_config);
        if (ret != IM_OK) {
            return ret;
        }
    }

    if (frame_config->enable_chroma) {
        ll_isp_wdma_set_chroma_start_address(frame_config->ispx,
                                             frame_config->chroma_start_address);
    }

    /*
     * START_ADDR feeds the address FIFO and can start WDMA work, so write it
     * after C_START_ADDR in dual-channel mode.
     */
    ll_isp_wdma_set_start_address(frame_config->ispx, frame_config->start_address);
    return IM_OK;
}

error_code_t hal_isp_wdma_request_reset(isp_regs_t *ispx)
{
    IM_HAL_PARAM_CHECK(hal_isp_wdma_is_instance(ispx));

    ll_isp_wdma_request_soft_reset(ispx);
    return IM_OK;
}

error_code_t hal_isp_wdma_clear_reset(isp_regs_t *ispx)
{
    IM_HAL_PARAM_CHECK(hal_isp_wdma_is_instance(ispx));

    ll_isp_wdma_clear_soft_reset(ispx);
    return IM_OK;
}

error_code_t hal_isp_wdma_reset(isp_regs_t *ispx)
{
    IM_HAL_PARAM_CHECK(hal_isp_wdma_is_instance(ispx));

    ll_isp_wdma_request_soft_reset(ispx);
    sys_time_delay_us(HAL_ISP_WDMA_RESET_DELAY_US);
    ll_isp_wdma_clear_soft_reset(ispx);
    return IM_OK;
}

error_code_t hal_isp_wdma_is_busy(const isp_regs_t *ispx, bool *busy_out)
{
    IM_HAL_PARAM_CHECK(busy_out != NULL);
    IM_HAL_PARAM_CHECK(hal_isp_wdma_is_instance(ispx));

    *busy_out = ll_isp_wdma_is_dump_enabled(ispx);
    return IM_OK;
}

error_code_t hal_isp_wdma_read_done(const isp_regs_t *ispx, hal_isp_wdma_done_info_t *done_out)
{
    IM_HAL_PARAM_CHECK(done_out != NULL);
    IM_HAL_PARAM_CHECK(hal_isp_wdma_is_instance(ispx));

    done_out->done_address = ll_isp_wdma_read_done_address(ispx);
    done_out->chroma_done_address = ll_isp_wdma_read_chroma_done_address(ispx);
    done_out->dump_enabled = ll_isp_wdma_is_dump_enabled(ispx);
    return IM_OK;
}

error_code_t hal_isp_wdma_regs_dump(const isp_regs_t *ispx)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_VIC_ENABLE_DEBUG_HELPERS)
    const char *name;

    IM_HAL_PARAM_CHECK(hal_isp_wdma_is_instance(ispx));

    name = (ispx == ISP0) ? "ISP0_WDMA" : "ISP1_WDMA";

    IM_LOGI("%s register dump begin", name);
    IM_LOGI("%s addr:   0x%08x", name, (unsigned int)(uintptr_t)&ispx->wdma);

    hal_isp_wdma_dump_reg(name, 0x000U, "SOFT_VERSION", ispx->wdma.soft_version);
    hal_isp_wdma_dump_reg(name, 0x004U, "HARD_VERSION", ispx->wdma.hard_version);
    hal_isp_wdma_dump_reg(name, 0x044U, "SOFT_RESET", ispx->wdma.soft_reset);
    hal_isp_wdma_dump_reg(name, 0x054U, "MUX_SEL", ispx->wdma.mux_sel);
    hal_isp_wdma_dump_reg(name, 0x058U, "START_ADDR", ispx->wdma.start_addr);
    hal_isp_wdma_dump_reg(name, 0x05CU, "C_START_ADDR", ispx->wdma.c_start_addr);
    hal_isp_wdma_dump_reg(name, 0x060U, "STRIDE", ispx->wdma.stride);
    hal_isp_wdma_dump_reg(name, 0x068U, "DONE_ADDR", ispx->wdma.done_addr);
    hal_isp_wdma_dump_reg(name, 0x06CU, "C_DONE_ADDR", ispx->wdma.c_done_addr);
    hal_isp_wdma_dump_reg(name, 0x070U, "DUMP_EN", ispx->wdma.dump_en);
    hal_isp_wdma_dump_reg(name, 0x084U, "EXT_PRIO", ispx->wdma.ext_prio);
    hal_isp_wdma_dump_reg(name, 0x0C0U, "DBG_00_00", ispx->wdma.dbg_00_00);
    hal_isp_wdma_dump_reg(name, 0x0C4U, "DBG_01_01", ispx->wdma.dbg_01_01);
    hal_isp_wdma_dump_reg(name, 0x0C8U, "DBG_02_02", ispx->wdma.dbg_02_02);
    hal_isp_wdma_dump_reg(name, 0x0CCU, "DBG_03_03", ispx->wdma.dbg_03_03);

    IM_LOGI("%s register dump end", name);
    return IM_OK;
#else
    (void)ispx;
    return IM_ERR_UNSUPPORTED;
#endif
}
