#include "im_msca_to_jpeg.h"

#include "im_check.h"
#include "im_log.h"
#include "im_utils.h"
#include "os/mutex.h"

#include <string.h>

static DEFINE_MUTEX(s_im_msca_to_jpeg_lock);

#define IM_MSCA_TO_JPEG_DEFAULT_MSCALER_TIMEOUT_MS  (3000U)
#define IM_MSCA_TO_JPEG_DEFAULT_JPEGE_TIMEOUT_MS    (5000U)

typedef struct {
    bool initialized;
    bool configured;
    uint32_t mscaler_timeout_ms;
    uint32_t jpege_timeout_ms;
    im_msca_to_jpeg_job_t job;
    im_mscaler_frame_t mscaler_frame;
    im_jpege_job_t jpege_job;
    im_jpege_frame_t jpege_frame;
} im_msca_to_jpeg_runtime_t;

static im_msca_to_jpeg_runtime_t s_im_msca_to_jpeg;

static uint32_t im_msca_to_jpeg_mcu_width(hal_mscaler_format_t out_fmt)
{
    return (out_fmt == HAL_MSCALER_FORMAT_Y) ? 8U : 16U;
}

static uint32_t im_msca_to_jpeg_mcu_height(hal_mscaler_format_t out_fmt)
{
    return (out_fmt == HAL_MSCALER_FORMAT_NV12) ? 16U : 8U;
}

static error_code_t im_msca_to_jpeg_pix_format_get(hal_mscaler_format_t out_fmt,
                                                   hal_jpege_pixel_format_t *pix_format_out)
{
    switch (out_fmt) {
    case HAL_MSCALER_FORMAT_Y:
        *pix_format_out = HAL_JPEGE_PIX_FMT_Y;
        return IM_OK;
    case HAL_MSCALER_FORMAT_NV12:
        *pix_format_out = HAL_JPEGE_PIX_FMT_NV12;
        return IM_OK;
    case HAL_MSCALER_FORMAT_YUYV:
        *pix_format_out = HAL_JPEGE_PIX_FMT_YUYV;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static void im_msca_to_jpeg_set_mscaler(const im_msca_to_jpeg_job_t *job)
{
    hal_mscaler_input_param_t *param = &s_im_msca_to_jpeg.mscaler_frame.param;
    const uint32_t align_w = im_msca_to_jpeg_mcu_width(job->out_fmt);
    const uint32_t align_h = im_msca_to_jpeg_mcu_height(job->out_fmt);

    param->out_fmt = job->out_fmt;
    param->src_width = IM_ALIGN_UP(job->src_width, align_w);
    param->src_height = IM_ALIGN_UP(job->src_height, align_h);
    param->dst_width = IM_ALIGN_UP(job->dst_width, align_w);
    param->dst_height = IM_ALIGN_UP(job->dst_height, align_h);
    param->mstj.out_buff_num = job->out_buff_num;
    param->mstj.is_enabled = true;
}

static error_code_t im_msca_to_jpeg_set_jpege(const im_msca_to_jpeg_job_t *job)
{
    hal_jpege_pixel_format_t pix_format;
    im_jpege_job_t *jpege_job = &s_im_msca_to_jpeg.jpege_job;
    error_code_t ret;

    ret = im_msca_to_jpeg_pix_format_get(job->out_fmt, &pix_format);
    if (ret != IM_OK) {
        return ret;
    }

    im_jpege_struct_init(jpege_job, &s_im_msca_to_jpeg.jpege_frame);
    jpege_job->param.width = job->dst_width;
    jpege_job->param.height = job->dst_height;
    jpege_job->param.pix_format = pix_format;
    jpege_job->param.qp = job->qp;
    jpege_job->config.codec.qt_mode = job->qt_mode;
    jpege_job->config.codec.qt_table = job->qt_table;
    jpege_job->config.codec.restart_markers_en = job->restart_markers_en;
    jpege_job->config.codec.restart_mcu_num = job->restart_mcu_num;
    jpege_job->config.reset_auto = job->reset_auto;
    if (job->hw_timeout.is_enabled) {
        jpege_job->config.hw_timeout = job->hw_timeout;
    }
    jpege_job->config.wrap = job->out_buff_num / 8U;
    jpege_job->config.start_auto = true;
    jpege_job->config.isp_en = true;

    return IM_OK;
}

static void im_msca_to_jpeg_set_frame(const im_msca_to_jpeg_frame_t *frame)
{
    im_mscaler_frame_t *mscaler_frame = &s_im_msca_to_jpeg.mscaler_frame;
    im_jpege_frame_t *jpege_frame = &s_im_msca_to_jpeg.jpege_frame;
    uint32_t dst_y_size;

    mscaler_frame->frame.src_y_addr = frame->src_y_addr;
    mscaler_frame->frame.src_uv_addr = frame->src_uv_addr;
    mscaler_frame->frame.dst_y_addr = frame->dst_y_addr;
    mscaler_frame->frame.dst_uv_addr = frame->dst_uv_addr;

    jpege_frame->hal_frame.src_addr = frame->dst_y_addr;
    jpege_frame->hal_frame.src_uv_addr = frame->dst_uv_addr;
    if ((frame->dst_uv_addr == NULL) &&
        (s_im_msca_to_jpeg.job.out_fmt == HAL_MSCALER_FORMAT_NV12)) {
        dst_y_size = mscaler_frame->param.dst_width *
                     mscaler_frame->param.dst_height;
        jpege_frame->hal_frame.src_uv_addr =
            (void *)((uintptr_t)frame->dst_y_addr + dst_y_size);
    }
    jpege_frame->hal_frame.dst_addr = frame->dst_jpeg_addr;
    jpege_frame->hal_frame.dst_buf_size = frame->dst_jpeg_size;
    jpege_frame->hal_frame.output_size = 0U;
}

void im_msca_to_jpeg_struct_init(im_msca_to_jpeg_job_t *job,
                                 im_msca_to_jpeg_frame_t *frame)
{
    hal_mscaler_input_param_t mscaler_param;
    hal_mscaler_frame_t mscaler_frame;

    if ((job == NULL) || (frame == NULL)) {
        return;
    }

    (void)memset(job, 0, sizeof(*job));
    (void)memset(frame, 0, sizeof(*frame));

    hal_mscaler_struct_init(&mscaler_param, &mscaler_frame);
    job->out_fmt = HAL_MSCALER_FORMAT_NV12;
    job->qt_mode = HAL_JPEGE_QT_MODE_HARD;
    job->qt_table = HAL_JPEGE_QT_TABLE_1;
    job->hw_timeout.is_enabled = false;
    job->out_buff_num = mscaler_param.mstj.out_buff_num;
}

static error_code_t im_msca_to_jpeg_ensure_session_locked(void)
{
    im_jpege_state_t jpege_state = im_jpege_get_state();
    im_mscaler_state_t mscaler_state = im_mscaler_get_state();
    error_code_t ret;

    if ((jpege_state == IM_JPEGE_STATE_CONFIGURED) &&
        (mscaler_state != IM_MSCALER_STATE_RESET)) {
        return IM_OK;
    }

    if (jpege_state != IM_JPEGE_STATE_CONFIGURED) {
        IM_LOGW("MSCA to JPEGE: rebuilding the JPEGE session (state=%d)",
                (int)jpege_state);

        ret = im_jpege_deinit();
        if (ret != IM_OK) {
            return ret;
        }

        ret = im_jpege_init(s_im_msca_to_jpeg.jpege_timeout_ms);
        if (ret != IM_OK) {
            return ret;
        }

        ret = im_jpege_set_configure(&s_im_msca_to_jpeg.jpege_job);
        if (ret != IM_OK) {
            (void)im_jpege_deinit();
            return ret;
        }
    }

    if (mscaler_state == IM_MSCALER_STATE_RESET) {
        IM_LOGW("MSCA to JPEGE: rebuilding the MSCALER session");

        ret = im_mscaler_init(s_im_msca_to_jpeg.mscaler_timeout_ms);
        if (ret != IM_OK) {
            (void)im_jpege_deinit();
            return ret;
        }
    }

    return IM_OK;
}

error_code_t im_msca_to_jpeg_init(uint32_t mscaler_timeout_ms,
                                  uint32_t jpege_timeout_ms)
{
    error_code_t ret;

    os_mutex_lock(&s_im_msca_to_jpeg_lock);

    if (s_im_msca_to_jpeg.initialized) {
        ret = IM_ERR_BUSY;
        goto out;
    }

    if (mscaler_timeout_ms == 0U) {
        mscaler_timeout_ms = IM_MSCA_TO_JPEG_DEFAULT_MSCALER_TIMEOUT_MS;
    }
    if (jpege_timeout_ms == 0U) {
        jpege_timeout_ms = IM_MSCA_TO_JPEG_DEFAULT_JPEGE_TIMEOUT_MS;
    }

    ret = im_mscaler_init(mscaler_timeout_ms);
    if (ret != IM_OK) {
        goto out;
    }

    ret = im_jpege_init(jpege_timeout_ms);
    if (ret != IM_OK) {
        (void)im_mscaler_deinit();
        goto out;
    }

    s_im_msca_to_jpeg.mscaler_timeout_ms = mscaler_timeout_ms;
    s_im_msca_to_jpeg.jpege_timeout_ms = jpege_timeout_ms;
    s_im_msca_to_jpeg.initialized = true;

out:
    os_mutex_unlock(&s_im_msca_to_jpeg_lock);
    return ret;
}

error_code_t im_msca_to_jpeg_set_configure(const im_msca_to_jpeg_job_t *job)
{
    error_code_t ret;

    IM_PARAM_CHECK_RETURN(job != NULL, IM_ERR_INVALID_PARAM);

    os_mutex_lock(&s_im_msca_to_jpeg_lock);

    if (!s_im_msca_to_jpeg.initialized) {
        ret = IM_ERR_NOT_READY;
        goto out;
    }

    ret = im_msca_to_jpeg_set_jpege(job);
    if (ret != IM_OK) {
        goto out;
    }

    im_msca_to_jpeg_set_mscaler(job);

    ret = im_jpege_set_configure(&s_im_msca_to_jpeg.jpege_job);
    if (ret != IM_OK) {
        goto out;
    }

    s_im_msca_to_jpeg.job = *job;
    s_im_msca_to_jpeg.configured = true;

out:
    os_mutex_unlock(&s_im_msca_to_jpeg_lock);
    return ret;
}

error_code_t im_msca_to_jpeg_convert(im_msca_to_jpeg_frame_t *frame)
{
    im_jpege_frame_t *jpege_frame = &s_im_msca_to_jpeg.jpege_frame;
    error_code_t ret;

    IM_PARAM_CHECK_RETURN(frame != NULL, IM_ERR_INVALID_PARAM);

    os_mutex_lock(&s_im_msca_to_jpeg_lock);

    if (!s_im_msca_to_jpeg.initialized) {
        ret = IM_ERR_NOT_READY;
        goto out;
    }
    if (!s_im_msca_to_jpeg.configured) {
        ret = IM_ERR_NOT_READY;
        goto out;
    }

    ret = im_msca_to_jpeg_ensure_session_locked();
    if (ret != IM_OK) {
        IM_LOGE("MSCA to JPEGE: session rebuild failed ret=%d", (int)ret);
        s_im_msca_to_jpeg.initialized = false;
        s_im_msca_to_jpeg.configured = false;
        goto out;
    }

    im_msca_to_jpeg_set_frame(frame);

    ret = im_jpege_start_frame(&jpege_frame->hal_frame);
    if (ret != IM_OK) {
        goto out;
    }

    ret = im_mscaler_convert(&s_im_msca_to_jpeg.mscaler_frame);
    if (ret != IM_OK) {
        (void)im_jpege_wait_frame(&jpege_frame->hal_frame);
        goto out;
    }

    ret = im_jpege_wait_frame(&jpege_frame->hal_frame);

    if (ret == IM_OK) {
        frame->output_size = jpege_frame->hal_frame.output_size;
    }

out:
    os_mutex_unlock(&s_im_msca_to_jpeg_lock);
    return ret;
}

error_code_t im_msca_to_jpeg_deinit(void)
{
    error_code_t ret = IM_OK;
    error_code_t deinit_ret;

    os_mutex_lock(&s_im_msca_to_jpeg_lock);

    if (!s_im_msca_to_jpeg.initialized) {
        goto out;
    }

    deinit_ret = im_jpege_deinit();
    if (deinit_ret != IM_OK) {
        ret = deinit_ret;
    }
    deinit_ret = im_mscaler_deinit();
    if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
        ret = deinit_ret;
    }
    if (ret == IM_OK) {
        s_im_msca_to_jpeg.initialized = false;
        s_im_msca_to_jpeg.configured = false;
    }

out:
    os_mutex_unlock(&s_im_msca_to_jpeg_lock);
    return ret;
}
