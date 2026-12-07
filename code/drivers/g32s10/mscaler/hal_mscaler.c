#include "hal_mscaler.h"

#include <stdlib.h>
#include <string.h>

#include "hal_cpm.h"
#include "im_check.h"
#include "im_cache.h"
#include "im_debug.h"
#include "im_log.h"
#include "im_time.h"
#include "im_utils.h"

#include "ll_mscaler.h"

#define MSCALER_WIDTH_MAX                   (1920U)
#define MSCALER_HEIGHT_MAX                  (2040U)
#define MSCALER_SPEC_WIDTH_MAX              (1920U)
#define MSCALER_SPEC_HEIGHT_MAX             (1440U)
#define MSCALER_WIDTH_MIN                   (8U)
#define MSCALER_HEIGHT_MIN                  (8U)

#define MSCALER_ADDR_ALIGN                  (8U)
#define MSCALER_RSZ_STEP_BASE               (16384U)
#define MSCALER_RSZ_STEP_MAX                (0x7FFFFU)
#define MSCALER_MIN_OUT_BUFF_NUM            (16U)
#define MSCALER_MIN_OUT_BUFF_NUM_NV12       (32U)

#define MSCALER_JPEG_BLINE_NUM              (8U)
#define MSCALER_JPEG_BLINE_NUM_NV12         (16U)

#define MSCALER_STOP_TIMEOUT_US             (100000U)
#define MSCALER_STOP_POLL_US                (10U)

#define MSCALER_CONTROLLER_MAX_FREQ_HZ  (170U * 1000U * 1000U)
#define MSCALER_JPEG_DOMAIN_FREQ_HZ     (340U * 1000U * 1000U)

static const int16_t s_hal_mscaler_lut[257] = {
1535, 1534, 1532, 1528, 1523, 1516, 1507, 1497, 1486, 1473, 1459, 1444, 1427, 1409, 1389, 1369, 1347, 1324, 1300,
1274, 1248, 1221, 1194, 1165, 1135, 1105, 1074, 1043, 1011, 979,  946,  913,  880,  847,  813,  779,  745,  711,
678,  645,  612,  579,  546,  514,  483,  452,  421,  391,  361,  332,  304,  277,  251,  225,  200,  175,  152,
130,  109,  89,   69,   50,   32,   16,   0,    -15,  -29,  -41,  -53,  -64,  -75,  -84,  -92,  -99,  -106, -112,
-117, -121, -125, -128, -130, -131, -132, -132, -132, -131, -130, -128, -126, -124, -121, -118, -114, -110, -106,
-102, -98,  -94,  -89,  -84,  -79,  -75,  -70,  -65,  -60,  -55,  -51,  -47,  -43,  -39,  -35,  -31,  -27,  -24,
-21,  -18,  -15,  -12,  -10,  -8,   -7,   -5,   -4,   -3,   -2,   -1,   0,    0,    0,    0,    0,    0,    -1,
-2,   -3,   -4,   -5,   -7,   -8,   -9,   -10,  -12,  -14,  -16,  -17,  -19,  -20,  -22,  -23,  -25,  -26,  -27,
-28,  -30,  -31,  -32,  -33,  -34,  -34,  -35,  -35,  -36,  -36,  -36,  -36,  -36,  -36,  -36,  -35,  -34,  -33,
-33,  -32,  -31,  -29,  -28,  -27,  -26,  -24,  -23,  -21,  -20,  -18,  -16,  -14,  -13,  -11,  -9,   -7,   -5,
-3,   -1,   0,    2,    3,    5,    6,    8,    9,    11,   12,   13,   14,   15,   16,   17,   18,   19,   19,
20,   20,   21,   21,   21,   21,   21,   21,   21,   21,   21,   20,   20,   19,   19,   18,   18,   17,   16,
15,   15,   14,   13,   12,   12,   11,   10,   9,    8,    7,    6,    6,    6,    5,    4,    3,    2,    2,
2,    2,    2,    1,    0,    0,    0,    0,    0,    0};

typedef struct {
    uint32_t src_stride;
    uint32_t dst_stride;
    uint32_t src_y_size;
    uint32_t src_uv_size;
    uint32_t dst_y_size;
    uint32_t dst_uv_size;
    uint32_t rsz_step_w;
    uint32_t rsz_step_h;
    hal_mscaler_format_t out_fmt;
} hal_mscaler_context_t;

typedef struct {
    hal_cpm_id_t module_clock;
    hal_cpm_id_t gate;
    hal_cpm_id_t parent;
    uint32_t max_freq_hz;

    hal_cpm_id_t jpeg_module_clock;
    hal_cpm_id_t jpeg_gate;
    hal_cpm_id_t jpeg_parent;
    uint32_t jpeg_freq_hz;
} hal_mscaler_clock_resource_t;

static hal_mscaler_context_t s_hal_mscaler_ctx;

static hal_mscaler_clock_resource_t s_hal_mscaler_clock_resources = {
    .module_clock = HAL_CPM_ID_CLK_CGU_MSCALER,
    .gate = HAL_CPM_ID_GATE_MSCALER,
    .parent = HAL_CPM_ID_CLK_MPLL,
    .max_freq_hz = MSCALER_CONTROLLER_MAX_FREQ_HZ,

    .jpeg_module_clock = HAL_CPM_ID_CLK_CGU_JPEG,
    .jpeg_gate = HAL_CPM_ID_GATE_JPEG,
    .jpeg_parent = HAL_CPM_ID_CLK_MPLL,
    .jpeg_freq_hz = MSCALER_JPEG_DOMAIN_FREQ_HZ,
};

static void hal_mscaler_default_callback(hal_mscaler_irq_event_t event)
{
    (void)event;
}

static hal_mscaler_callback_t s_hal_mscaler_frame_done_callback =
    hal_mscaler_default_callback;

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_MSCALER_ENABLE_DEBUG_HELPERS)
static void hal_mscaler_dump_reg(uint32_t offset,
                                 const char *reg_name,
                                 uint32_t value)
{
    IM_LOGI("MSCALER[0x%03x] %-30s = 0x%08x",
            (unsigned int)offset,
            reg_name,
            (unsigned int)value);
}

static void hal_mscaler_dump_skipped_reg(uint32_t offset,
                                         const char *reg_name)
{
    IM_LOGI("MSCALER[0x%03x] %-30s = <skip>",
            (unsigned int)offset,
            reg_name);
}
#endif

static bool hal_mscaler_width_is_valid(uint32_t width)
{
    return width <= (uint32_t)MSCALER_WIDTH_MAX && width >= (uint32_t)MSCALER_WIDTH_MIN;
}

static bool hal_mscaler_height_is_valid(uint32_t height)
{
    return height <= (uint32_t)MSCALER_HEIGHT_MAX && height >= (uint32_t)MSCALER_HEIGHT_MIN;
}

static bool hal_mscaler_format_is_valid(const hal_mscaler_input_param_t *param)
{
    return param->out_fmt == HAL_MSCALER_FORMAT_Y ||
           param->out_fmt == HAL_MSCALER_FORMAT_NV12 ||
           param->out_fmt == HAL_MSCALER_FORMAT_YUYV;
}

static bool hal_mscaler_addr_is_valid(uintptr_t addr)
{
    return (addr != 0U && (addr & (MSCALER_ADDR_ALIGN - 1U)) == 0U);
}

static bool hal_mscaler_out_buff_num_is_valid(const hal_mscaler_input_param_t *param)
{
    uint32_t min_out_buff_num = MSCALER_MIN_OUT_BUFF_NUM;

    if (param->out_fmt == HAL_MSCALER_FORMAT_NV12) {
        min_out_buff_num = MSCALER_MIN_OUT_BUFF_NUM_NV12;
    }

    return (param->mstj.out_buff_num >= min_out_buff_num) &&
           (param->mstj.out_buff_num <= param->dst_height);
}

static bool hal_mscaler_resize_steps_are_valid(const hal_mscaler_context_t *ctx)
{
    return ctx->rsz_step_h <= MSCALER_RSZ_STEP_MAX &&
           ctx->rsz_step_w <= MSCALER_RSZ_STEP_MAX;
}

static bool hal_mscaler_param_is_valid(const hal_mscaler_input_param_t *param)
{
    return hal_mscaler_width_is_valid(param->src_width) &&
           hal_mscaler_height_is_valid(param->src_height) &&
           hal_mscaler_width_is_valid(param->dst_width) &&
           hal_mscaler_height_is_valid(param->dst_height) &&
           hal_mscaler_format_is_valid(param) &&
           hal_mscaler_out_buff_num_is_valid(param);
}

static void hal_mscaler_warn_frame_size_if_over_spec(
    const hal_mscaler_input_param_t *param)
{
    if ((param->src_width > MSCALER_SPEC_WIDTH_MAX) ||
        (param->src_height > MSCALER_SPEC_HEIGHT_MAX) ||
        (param->dst_width > MSCALER_SPEC_WIDTH_MAX) ||
        (param->dst_height > MSCALER_SPEC_HEIGHT_MAX)) {
        IM_LOGW("mscaler frame size %ux%u -> %ux%u exceeds specification "
                "maximum %ux%u, continuing within hardware maximum %ux%u\n",
                (unsigned int)param->src_width,
                (unsigned int)param->src_height,
                (unsigned int)param->dst_width,
                (unsigned int)param->dst_height,
                (unsigned int)MSCALER_SPEC_WIDTH_MAX,
                (unsigned int)MSCALER_SPEC_HEIGHT_MAX,
                (unsigned int)MSCALER_WIDTH_MAX,
                (unsigned int)MSCALER_HEIGHT_MAX);
    }
}

static void hal_mscaler_cal_geometry(const hal_mscaler_input_param_t *param,
                                     hal_mscaler_context_t *ctx)
{
    ctx->rsz_step_w = (MSCALER_RSZ_STEP_BASE * param->src_width) /
                      param->dst_width;
    ctx->rsz_step_h = (MSCALER_RSZ_STEP_BASE * param->src_height) /
                      param->dst_height;

    ctx->src_stride = IM_ALIGN_UP(param->src_width, 8);
    ctx->dst_stride = IM_ALIGN_UP(param->dst_width, 8);

    if (param->out_fmt == HAL_MSCALER_FORMAT_YUYV) {
        ctx->src_stride *= 2U;
        ctx->dst_stride *= 2U;
    }

    ctx->src_y_size = ctx->src_stride * param->src_height;
    ctx->dst_y_size = ctx->dst_stride * param->dst_height;
    ctx->src_uv_size = 0U;
    ctx->dst_uv_size = 0U;

    if (param->out_fmt == HAL_MSCALER_FORMAT_NV12) {
        ctx->src_uv_size = ctx->src_stride * param->src_height * 1 / 2;
        ctx->dst_uv_size = ctx->dst_stride * param->dst_height * 1 / 2;
    }
}

static void hal_mscaler_set_linkage_jpeg(const hal_mscaler_input_param_t *param)
{
    uint32_t out_buff_num = param->mstj.out_buff_num;
    uint32_t out_bline_num =
        (param->out_fmt == HAL_MSCALER_FORMAT_NV12) ?
        MSCALER_JPEG_BLINE_NUM_NV12 : MSCALER_JPEG_BLINE_NUM;

    if (!param->mstj.is_enabled) {
        out_buff_num = param->dst_height;
    }

    ll_mscaler_set_linkage_jpeg(out_buff_num, out_bline_num);
}

static void hal_mscaler_set_param(const hal_mscaler_input_param_t *param,
                                  hal_mscaler_context_t *ctx)
{
    ll_mscaler_set_resize_step(ctx->rsz_step_w, ctx->rsz_step_h);
    ll_mscaler_set_src_size(param->src_width, param->src_height);
    ll_mscaler_set_result_size(param->dst_width, param->dst_height);
    ll_mscaler_set_out_fmt(param->out_fmt);

    ll_mscaler_enable_coef_fix();
    hal_mscaler_set_linkage_jpeg(param);
}

static error_code_t hal_mscaler_set_uv_addr(const hal_mscaler_frame_t *frame,
                                            const hal_mscaler_context_t *ctx)
{
    void *src_uv_addr = frame->src_uv_addr;
    void *dst_uv_addr = frame->dst_uv_addr;

    if (src_uv_addr == NULL) {
        src_uv_addr = (void *)((uintptr_t)frame->src_y_addr + ctx->src_y_size);
    }
    if (dst_uv_addr == NULL) {
        dst_uv_addr = (void *)((uintptr_t)frame->dst_y_addr + ctx->dst_y_size);
    }

    IM_HAL_PARAM_CHECK_RETURN(hal_mscaler_addr_is_valid((uintptr_t)src_uv_addr),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_mscaler_addr_is_valid((uintptr_t)dst_uv_addr),
                              IM_ERR_INVALID_PARAM);

    ll_mscaler_set_uv_addr((uint32_t)(uintptr_t)src_uv_addr,
                           (uint32_t)(uintptr_t)dst_uv_addr);
    sys_cache_data_clean_by_addr(src_uv_addr, ctx->src_uv_size);
    sys_cache_data_clean_invalidate_by_addr(dst_uv_addr, ctx->dst_uv_size);

    return IM_OK;
}

static error_code_t hal_mscaler_set_addr(const hal_mscaler_frame_t *frame,
                                         const hal_mscaler_context_t *ctx)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_mscaler_addr_is_valid((uintptr_t)frame->src_y_addr),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_mscaler_addr_is_valid((uintptr_t)frame->dst_y_addr),
                              IM_ERR_INVALID_PARAM);

    if (ctx->out_fmt == HAL_MSCALER_FORMAT_NV12) {
        error_code_t ret = hal_mscaler_set_uv_addr(frame, ctx);

        if (ret != IM_OK) {
            return ret;
        }
    }

    ll_mscaler_set_y_addr((uint32_t)(uintptr_t)frame->src_y_addr,
                          (uint32_t)(uintptr_t)frame->dst_y_addr);
    sys_cache_data_clean_by_addr(frame->src_y_addr, ctx->src_y_size);
    sys_cache_data_clean_invalidate_by_addr(frame->dst_y_addr, ctx->dst_y_size);

    return IM_OK;
}

static void hal_mscaler_set_stride(const hal_mscaler_context_t *ctx)
{
    ll_mscaler_set_y_stride(ctx->src_stride, ctx->dst_stride);
    if (ctx->out_fmt == HAL_MSCALER_FORMAT_NV12) {
        ll_mscaler_set_uv_stride(ctx->src_stride, ctx->dst_stride);
    }
}

static error_code_t hal_mscaler_algo_normalized(int16_t *point_y)
{
    int32_t i, j, n;
    int32_t diffE;
    int32_t data_m;
    int32_t data_sum;
    int32_t data_sum1;
    int32_t matrix_l;

    int32_t lzsL[4];
    int32_t lsrd_mtx[4];
    int32_t tun_m1[4] = {1, 2, 0, 3};
    int32_t tun_m2[4] = {3, 0, 2, 1};
    int32_t point_num = 4;
    int32_t lanczos_r[17] = {0};

    matrix_l = point_num * 8 / 2;

    for (i = 0; i < 4; i++) {
        lsrd_mtx[i] = (-(point_num / 2 - (i + 1))) * 8;
    }

    for (i = 0; i < 8; i++) {
        data_sum = 0;
        for (j = 0; j < 4; j++) {
            n = abs(lsrd_mtx[j] - i);
            data_m = point_y[n];
            data_sum = data_sum + data_m;
        }
        if (data_sum == 0) {
            IM_LOGE("mscaler algo normalized failed: data_sum=0\n");
            return IM_ERR_INVALID_PARAM;
        }
        data_sum1 = 0;
        for (j = 0; j < 4; j++) {
            n = abs(lsrd_mtx[j] - i);
            data_m = point_y[n];
            if (data_m < 0) {
                lanczos_r[n] = (2048 * data_m - data_sum / 2) / data_sum;
                lzsL[j] = lanczos_r[n];
            } else {
                lanczos_r[n] = (2048 * data_m + data_sum / 2) / data_sum;
                lzsL[j] = lanczos_r[n];
            }
            data_sum1 = data_sum1 + lzsL[j];
        }
        diffE = data_sum1 - 2048;
        if (diffE < 0) {
            for (j = 0; j < (0 - diffE); j++) {
                n = tun_m1[j];
                lzsL[n] = lzsL[n] + 1;
            }
        } else {
            for (j = 0; j < diffE; j++) {
                n = tun_m2[j];
                lzsL[n] = lzsL[n] - 1;
            }
        }
        for (j = 0; j < 4; j++) {
            n = abs(lsrd_mtx[j] - i);
            lanczos_r[n] = lzsL[j];
        }
    }
    for (i = 0; i < 8; i++) {
        data_sum = 0;
        for (j = 0; j < 4; j++) {
            n = abs(lsrd_mtx[j] - i);
            data_m = lanczos_r[n];
            data_sum = data_sum + data_m;
        }
        if ((i == 0) || (i == 7)) {
            if ((data_sum == 2047) || (data_sum == 2049)) {
                data_sum = 2048;
            }
        }
        if (data_sum != 2048) {
            IM_LOGE("mscaler algo normalized failed: data_sum=%ld\n",
                    (long)data_sum);
            return IM_ERR_INVALID_PARAM;
        }
    }
    for (i = 0; i <= matrix_l; i++) {
        point_y[i] = lanczos_r[i];
    }

    return IM_OK;
}

static void hal_mscaler_algo_sin(uint32_t k, int16_t *point_y)
{
    uint32_t step = 8 * k / 16;

    uint32_t i;
    uint32_t j = 0;

    int32_t px_l = 0;
    int32_t px_r = 1024;
    int32_t now_x = 0;
    int32_t itp_left = 0;
    int32_t itp_right = 0;
    int32_t value_r = 0;
    int32_t value_l = 0;
    int32_t value_tmp = 0;

    for (i = 0; i < 16 + 1;) {
        now_x = i * step;
        value_r = s_hal_mscaler_lut[j + 1];
        value_l = s_hal_mscaler_lut[j];

        if (now_x < px_r) {
            itp_left = now_x - px_l;
            itp_right = 1024 - itp_left;
            value_tmp = (itp_left * value_r + itp_right * value_l) >> 9;
            value_tmp = (value_tmp >> 1) + (value_tmp & 0x1);
            point_y[i] = value_tmp;
            i++;
        } else {
            px_l = px_r;
            px_r = px_r + 1024;
            j++;
        }
    }
}

static void hal_mscaler_para_calc(int32_t msca_scale_paras[6])
{
    int32_t i, j;
    uint16_t add_tmp;
    uint32_t w_x1 = 0, w_x2 = 0, w_y1 = 0, w_y2 = 0;
    int32_t ws_a = 0;
    int32_t ws_b = 0;
    int32_t ws_c = 0;

    w_x1 = msca_scale_paras[0];
    w_x2 = msca_scale_paras[1];
    w_y1 = msca_scale_paras[2];
    w_y2 = msca_scale_paras[3];

    for (i = 8; i > 0; i--) {
        ws_c = 1 << i;
        add_tmp = w_x2 - w_x1;
        if (add_tmp == 0) {
            j = 0;
        } else {
            if (w_y2 < w_y1) {
                j = (ws_c * (w_y2 - w_y1) - add_tmp / 2) / add_tmp;
            } else {
                j = (ws_c * (w_y2 - w_y1) + add_tmp / 2) / add_tmp;
            }
        }

        if ((j <= 128) && (j >= -128)) {
            ws_b = i;
            ws_a = j;
            break;
        }
    }
    if (i == 0) {
        ws_b = 8;
        ws_a = 0;
    }
    msca_scale_paras[4] = ws_a;
    msca_scale_paras[5] = ws_b;
}

static error_code_t hal_mscaler_calc_algo(const hal_mscaler_input_param_t *param,
                                          int32_t msca_scale_paras[6],
                                          int16_t msca_lanczos_h[17],
                                          int16_t msca_lanczos_w[17])
{
    uint32_t ratio_w, ratio_h;
    error_code_t ret;

    ratio_h = (16384 * param->dst_height) / param->src_height;
    ratio_w = (16384 * param->dst_width) / param->src_width;

    if (ratio_h > 27306) {
        ratio_h = 27306;
    }
    if (ratio_w > 27306) {
        ratio_w = 27306;
    }

    hal_mscaler_algo_sin(ratio_w, msca_lanczos_w);
    ret = hal_mscaler_algo_normalized(msca_lanczos_w);
    if (ret != IM_OK) {
        return ret;
    }

    hal_mscaler_algo_sin(ratio_h, msca_lanczos_h);
    ret = hal_mscaler_algo_normalized(msca_lanczos_h);
    if (ret != IM_OK) {
        return ret;
    }

    hal_mscaler_para_calc(msca_scale_paras);

    return IM_OK;
}

static error_code_t hal_mscaler_set_algo(const hal_mscaler_input_param_t *param)
{
    error_code_t ret;
    int32_t msca_scale_paras[6] = {511, 511, 128, 128, 0, 8};
    int16_t msca_scale_ctl_h[4] = {0, 2048, 0, 0};
    int16_t msca_scale_ctl_w[4] = {0, 2048, 0, 0};
    int16_t msca_lanczos_h[17] = {0};
    int16_t msca_lanczos_w[17] = {0};

    ret = hal_mscaler_calc_algo(param,
                                msca_scale_paras,
                                msca_lanczos_h,
                                msca_lanczos_w);
    if (ret != IM_OK) {
        return ret;
    }

    ll_mscaler_set_algo_cub(msca_scale_paras);
    ll_mscaler_set_algo_coef_h(msca_scale_ctl_h, msca_lanczos_h);
    ll_mscaler_set_algo_coef_w(msca_scale_ctl_w, msca_lanczos_w);

    return IM_OK;
}

void hal_mscaler_struct_init(hal_mscaler_input_param_t *param,
                             hal_mscaler_frame_t *frame)
{
    IM_HAL_PARAM_CHECK_RETURN_VOID(param != NULL);
    IM_HAL_PARAM_CHECK_RETURN_VOID(frame != NULL);

    (void)memset(param, 0, sizeof(*param));
    (void)memset(frame, 0, sizeof(*frame));

    param->mstj.out_buff_num = MSCALER_MIN_OUT_BUFF_NUM_NV12;
}

error_code_t hal_mscaler_stop(void)
{
    uint32_t work_status;
    uint64_t deadline_us;

    ll_mscaler_set_tiziano_stop();

    work_status = ll_mscaler_get_work_status();
    if (work_status == MSCALER_WORK_STAT_NORMAL_OR_DONE) {
        return IM_OK;
    }
    if (!sys_time_is_initialized()) {
        IM_LOGE("mscaler stop cannot wait for completion without systick, "
                "work_status=0x%08x\n",
                (unsigned int)work_status);
        return IM_ERR_NOT_READY;
    }

    deadline_us = sys_time_get_us() + (uint64_t)MSCALER_STOP_TIMEOUT_US;

    for (;;) {
        work_status = ll_mscaler_get_work_status();
        if (work_status == MSCALER_WORK_STAT_NORMAL_OR_DONE) {
            return IM_OK;
        }
        if (sys_time_get_us() >= deadline_us) {
            IM_LOGE("mscaler stop timeout, work_status=0x%08x\n",
                    (unsigned int)work_status);
            return IM_ERR_TIMEOUT;
        }
        sys_time_delay_us(MSCALER_STOP_POLL_US);
    }
}

error_code_t hal_mscaler_reset(void)
{
    error_code_t ret;

    ret = hal_mscaler_stop();
    if (ret != IM_OK) {
        return ret;
    }

    ll_mscaler_set_all_reg_reset();

    return IM_OK;
}

static bool hal_mscaler_frame_end_status_get(uint32_t *status)
{
    *status = ll_mscaler_get_interrupt_info() & MSCALER_FRAME_END_MASK;
    return *status != 0U;
}

error_code_t hal_mscaler_callback_register(hal_mscaler_callback_t callback)
{
    s_hal_mscaler_frame_done_callback = (callback != NULL) ?
                                        callback : hal_mscaler_default_callback;

    return IM_OK;
}

void hal_mscaler_irq_handler(void)
{
    uint32_t status;

    if (!hal_mscaler_frame_end_status_get(&status)) {
        return;
    }

    ll_mscaler_clear_interrupt_status(status);
    s_hal_mscaler_frame_done_callback(HAL_MSCALER_IRQ_EVENT_FRAME_DONE);
}

static error_code_t hal_mscaler_clock_enable(const hal_mscaler_clock_resource_t *resource)
{
    error_code_t ret;

    ret = hal_cpm_clk_set_parent(resource->jpeg_module_clock, resource->jpeg_parent);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_set_rate_hz(resource->jpeg_module_clock, resource->jpeg_freq_hz);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_enable(resource->jpeg_module_clock);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_enable(resource->jpeg_gate);
    if (ret != IM_OK) {
        (void)hal_cpm_clk_disable(resource->jpeg_module_clock);
        return ret;
    }

    ret = hal_cpm_clk_set_parent(resource->module_clock, resource->parent);
    if (ret != IM_OK) {
        goto err_jpeg_domain;
    }

    ret = hal_cpm_clk_set_rate_hz(resource->module_clock, resource->max_freq_hz);
    if (ret != IM_OK) {
        goto err_jpeg_domain;
    }

    ret = hal_cpm_clk_enable(resource->module_clock);
    if (ret != IM_OK) {
        goto err_jpeg_domain;
    }

    ret = hal_cpm_clk_enable(resource->gate);
    if (ret != IM_OK) {
        (void)hal_cpm_clk_disable(resource->module_clock);
        goto err_jpeg_domain;
    }

    return IM_OK;

err_jpeg_domain:
    (void)hal_cpm_clk_disable(resource->jpeg_gate);
    (void)hal_cpm_clk_disable(resource->jpeg_module_clock);
    return ret;
}

static error_code_t hal_mscaler_clock_disable(const hal_mscaler_clock_resource_t *resource)
{
    error_code_t ret;

    ret = hal_cpm_clk_disable(resource->gate);
    if (ret != IM_OK) {
        return ret;
    }

    return hal_cpm_clk_disable(resource->module_clock);
}

error_code_t hal_mscaler_init(void)
{
    error_code_t ret;

    hal_mscaler_context_t *ctx = &s_hal_mscaler_ctx;

    ret = hal_mscaler_clock_enable(&s_hal_mscaler_clock_resources);
    if (ret != IM_OK) {
        return ret;
    }

    (void)memset(ctx, 0, sizeof(*ctx));
    s_hal_mscaler_frame_done_callback = hal_mscaler_default_callback;

    ret = hal_mscaler_reset();
    if (ret != IM_OK) {
        IM_LOGE("mscaler init reset failed ret=%d\n", (int)ret);
        return ret;
    }

    return IM_OK;
}

error_code_t hal_mscaler_deinit(void)
{
    error_code_t ret;

    ret = hal_mscaler_reset();
    if (ret != IM_OK) {
        return ret;
    }

    (void)memset(&s_hal_mscaler_ctx, 0, sizeof(s_hal_mscaler_ctx));
    s_hal_mscaler_frame_done_callback = hal_mscaler_default_callback;

    return hal_mscaler_clock_disable(&s_hal_mscaler_clock_resources);
}

error_code_t hal_mscaler_set_clock_rate(uint32_t rate_hz)
{
    hal_mscaler_clock_resource_t resources = s_hal_mscaler_clock_resources;

    error_code_t ret;

    if (rate_hz == 0U) {
        rate_hz = resources.max_freq_hz;
    } else if (rate_hz > resources.max_freq_hz) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_cpm_clk_set_rate_hz(resources.module_clock,
                                  rate_hz);
    if (ret != IM_OK) {
        return ret;
    }

    return IM_OK;
}

uint32_t hal_mscaler_get_clock_rate(void)
{
    uint32_t actual_rate_hz;

    hal_mscaler_clock_resource_t resources = s_hal_mscaler_clock_resources;

    hal_cpm_clk_get_rate_hz(resources.module_clock,
                            &actual_rate_hz);

    return actual_rate_hz;
}

error_code_t hal_mscaler_set_configure(const hal_mscaler_input_param_t *param)
{
    hal_mscaler_context_t *ctx = &s_hal_mscaler_ctx;
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(param != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_mscaler_param_is_valid(param),
                              IM_ERR_INVALID_PARAM);
    hal_mscaler_warn_frame_size_if_over_spec(param);
    (void)memset(ctx, 0, sizeof(*ctx));
    ll_mscaler_enable_channel_work();
    hal_mscaler_cal_geometry(param, ctx);
    ctx->out_fmt = param->out_fmt;

    IM_HAL_PARAM_CHECK_RETURN(hal_mscaler_resize_steps_are_valid(ctx),
                              IM_ERR_INVALID_PARAM);
    hal_mscaler_set_param(param, ctx);

    ret = hal_mscaler_set_algo(param);
    if (ret != IM_OK) {
        return ret;
    }

    return IM_OK;
}

error_code_t hal_mscaler_start(const hal_mscaler_frame_t *frame)
{
    hal_mscaler_context_t *ctx = &s_hal_mscaler_ctx;
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(frame != NULL, IM_ERR_INVALID_PARAM);
    ret = hal_mscaler_set_addr(frame, ctx);
    if (ret != IM_OK) {
        return ret;
    }

    hal_mscaler_set_stride(ctx);

    ll_mscaler_enable_frame_end_intp();
    ll_mscaler_clear_interrupt_status(MSCALER_FRAME_END_MASK);

    ll_mscaler_enable_shadow_ctrl();
    ll_mscaler_enable_rdma();

    return IM_OK;
}

error_code_t hal_mscaler_get_result(const hal_mscaler_frame_t *frame)
{
    hal_mscaler_context_t *ctx = &s_hal_mscaler_ctx;
    void *dst_uv_addr;

    IM_HAL_PARAM_CHECK_RETURN(frame != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(frame->dst_y_addr != NULL, IM_ERR_INVALID_PARAM);

    sys_cache_data_invalidate_by_addr(frame->dst_y_addr, ctx->dst_y_size);

    if (ctx->out_fmt == HAL_MSCALER_FORMAT_NV12) {
        dst_uv_addr = frame->dst_uv_addr;
        if (dst_uv_addr == NULL) {
            dst_uv_addr = (void *)((uintptr_t)frame->dst_y_addr + ctx->dst_y_size);
        }
        sys_cache_data_invalidate_by_addr(dst_uv_addr, ctx->dst_uv_size);
    }
    return IM_OK;
}

error_code_t hal_mscaler_regs_dump(void)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_MSCALER_ENABLE_DEBUG_HELPERS)
    mscaler_regs_t *mscalerx = MSCALER;

    IM_LOGI("MSCALER register dump begin");
    IM_LOGI("MSCALER addr:   0x%08x", (unsigned int)(uintptr_t)mscalerx);

    hal_mscaler_dump_reg(0x000U, "SOFT_VERSION", mscalerx->soft_version);
    hal_mscaler_dump_reg(0x004U, "HARD_VERSION", mscalerx->hard_version);
    hal_mscaler_dump_skipped_reg(0x010U, "CTRL");
    hal_mscaler_dump_skipped_reg(0x014U, "TIZIANO_STOP");
    hal_mscaler_dump_skipped_reg(0x018U, "ALL_REG_RST");
    hal_mscaler_dump_reg(0x020U, "CH_WORK_EN", mscalerx->ch_work_en);
    hal_mscaler_dump_reg(0x034U, "COEF_FIX_EN", mscalerx->coef_fix_en);
    hal_mscaler_dump_reg(0x040U, "SRC_RSZ_SIZE", mscalerx->src_rsz_size);
    hal_mscaler_dump_reg(0x048U, "RSZ_STEP_W", mscalerx->rsz_step_w);
    hal_mscaler_dump_reg(0x04CU, "RSZ_STEP_H", mscalerx->rsz_step_h);
    hal_mscaler_dump_reg(0x058U, "RSZ_SIZE", mscalerx->rsz_size);
    hal_mscaler_dump_reg(0x060U, "WORK_STAT", mscalerx->work_stat);
    hal_mscaler_dump_reg(0x06CU, "OUT_FMT", mscalerx->out_fmt);
    hal_mscaler_dump_reg(0x07CU, "DMAOUT_Y_ADDR", mscalerx->dmaout_y_addr);
    hal_mscaler_dump_reg(0x080U, "DMAOUT_Y_STRIDE", mscalerx->dmaout_y_stride);
    hal_mscaler_dump_reg(0x08CU, "DMAOUT_UV_ADDR", mscalerx->dmaout_uv_addr);
    hal_mscaler_dump_reg(0x090U, "DMAOUT_UV_STRIDE", mscalerx->dmaout_uv_stride);
    hal_mscaler_dump_reg(0x094U, "CUB_W", mscalerx->cub_w);
    hal_mscaler_dump_reg(0x098U, "CUB_WS", mscalerx->cub_ws);
    hal_mscaler_dump_reg(0x09CU, "COEF_HCORE_0_1", mscalerx->coef_hcore_0_1);
    hal_mscaler_dump_reg(0x0A0U, "COEF_HCORE_2_3", mscalerx->coef_hcore_2_3);
    hal_mscaler_dump_reg(0x0A4U, "COEF_HCORE_4_5", mscalerx->coef_hcore_4_5);
    hal_mscaler_dump_reg(0x0A8U, "COEF_HCORE_6_7", mscalerx->coef_hcore_6_7);
    hal_mscaler_dump_reg(0x0ACU, "COEF_HCORE_8_9", mscalerx->coef_hcore_8_9);
    hal_mscaler_dump_reg(0x0B0U, "COEF_HCORE_10_11", mscalerx->coef_hcore_10_11);
    hal_mscaler_dump_reg(0x0B4U, "COEF_HCORE_12_13", mscalerx->coef_hcore_12_13);
    hal_mscaler_dump_reg(0x0B8U, "COEF_HCORE_14_15", mscalerx->coef_hcore_14_15);
    hal_mscaler_dump_reg(0x0BCU, "COEF_HCORE_16", mscalerx->coef_hcore_16);
    hal_mscaler_dump_reg(0x0C0U, "COEF_WCORE_0_1", mscalerx->coef_wcore_0_1);
    hal_mscaler_dump_reg(0x0C4U, "COEF_WCORE_2_3", mscalerx->coef_wcore_2_3);
    hal_mscaler_dump_reg(0x0C8U, "COEF_WCORE_4_5", mscalerx->coef_wcore_4_5);
    hal_mscaler_dump_reg(0x0CCU, "COEF_WCORE_6_7", mscalerx->coef_wcore_6_7);
    hal_mscaler_dump_reg(0x0D0U, "COEF_WCORE_8_9", mscalerx->coef_wcore_8_9);
    hal_mscaler_dump_reg(0x0D4U, "COEF_WCORE_10_11", mscalerx->coef_wcore_10_11);
    hal_mscaler_dump_reg(0x0D8U, "COEF_WCORE_12_13", mscalerx->coef_wcore_12_13);
    hal_mscaler_dump_reg(0x0DCU, "COEF_WCORE_14_15", mscalerx->coef_wcore_14_15);
    hal_mscaler_dump_reg(0x0E0U, "COEF_WCORE_16", mscalerx->coef_wcore_16);
    hal_mscaler_dump_reg(0x0E8U, "RDMA_Y_ADDR", mscalerx->rdma_y_addr);
    hal_mscaler_dump_reg(0x0ECU, "RDMA_Y_STRIDE", mscalerx->rdma_y_stride);
    hal_mscaler_dump_reg(0x0F0U, "RDMA_UV_ADDR", mscalerx->rdma_uv_addr);
    hal_mscaler_dump_reg(0x0F4U, "RDMA_UV_STRIDE", mscalerx->rdma_uv_stride);
    hal_mscaler_dump_reg(0x100U, "OUT_BUFF_NUM", mscalerx->out_buff_num);
    hal_mscaler_dump_reg(0x104U, "OUT_BLINE_NUM", mscalerx->out_bline_num);
    hal_mscaler_dump_reg(0x10CU, "RDMA_ENABLE", mscalerx->rdma_enable);
    hal_mscaler_dump_reg(0x220U, "INT_COMMON_0_EN", mscalerx->int_common_0_en);
    hal_mscaler_dump_skipped_reg(0x224U, "INT_COMMON_0_CLR");
    hal_mscaler_dump_reg(0x228U, "INT_COMMON_0_INFO", mscalerx->int_common_0_info);
    hal_mscaler_dump_reg(0x22CU, "INT_COMMON_0_MASK", mscalerx->int_common_0_mask);

    IM_LOGI("MSCALER register dump end");
    return IM_OK;
#else
    return IM_ERR_UNSUPPORTED;
#endif
}
