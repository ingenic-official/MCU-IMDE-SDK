#include "im_vf_internal.h"

#include <stdint.h>

#include "im_vf_jpege_backend.h"

typedef struct {
    uint8_t *arena;
    uint32_t capacity;
    uint32_t input_offset;
    uint32_t input_capacity;
    uint32_t output_offset;
    uint32_t output_capacity;
} im_vf_jpege_scratch_t;

typedef struct {
    uint32_t user_count;
    bool backend_initialized;
    im_vf_jpege_scratch_t scratch;
} im_vf_jpege_runtime_t;

/* Statically initialized so concurrent business init calls cannot race os_mutex_init(). */
static DEFINE_MUTEX(g_jpege_lock);
static im_vf_jpege_runtime_t g_jpege;

static uint32_t im_vf_jpege_align(uint32_t value)
{
    return IM_VF_ALIGN_UP(value, IM_VF_JPEGE_DMA_ALIGN);
}

static void im_vf_jpege_scratch_release(void)
{
    if (g_jpege.scratch.arena == NULL) {
        return;
    }

    IM_LOGD("im_vf jpege: scratch free bytes=%u", (unsigned)g_jpege.scratch.capacity);
    free(g_jpege.scratch.arena);
    memset(&g_jpege.scratch, 0, sizeof(g_jpege.scratch));
}

static int im_vf_jpege_scratch_reserve(uint32_t input_size, uint32_t output_size)
{
    uint32_t input_capacity = im_vf_jpege_align(input_size);
    uint32_t output_capacity = im_vf_jpege_align(output_size);
    uint32_t required_size = input_capacity + output_capacity;
    uint32_t old_capacity;
    uint32_t new_capacity;
    uint8_t *new_arena;

    if (required_size == 0U) {
        return IM_VF_OK;
    }

    if (g_jpege.scratch.capacity >= required_size) {
        g_jpege.scratch.input_capacity = input_capacity;
        g_jpege.scratch.output_offset = input_capacity;
        g_jpege.scratch.output_capacity =
            g_jpege.scratch.capacity - input_capacity;
        return IM_VF_OK;
    }

    old_capacity = g_jpege.scratch.capacity;
    new_capacity = old_capacity != 0U ? old_capacity * 2U :
                   IM_VF_CFG_JPEGE_SCRATCH_INITIAL_SIZE;
    if (new_capacity < required_size) {
        new_capacity = required_size;
    }
    new_capacity = im_vf_jpege_align(new_capacity);

    new_arena = memalign(IM_VF_JPEGE_DMA_ALIGN, new_capacity);
    if (new_arena == NULL) {
        IM_LOGE("im_vf jpege: scratch alloc failed bytes=%u", (unsigned)new_capacity);
        return IM_VF_ERR_NO_MEMORY;
    }

    if (g_jpege.scratch.arena != NULL) {
        free(g_jpege.scratch.arena);
    }
    g_jpege.scratch.arena = new_arena;
    g_jpege.scratch.capacity = new_capacity;
    g_jpege.scratch.input_offset = 0U;
    g_jpege.scratch.input_capacity = input_capacity;
    g_jpege.scratch.output_offset = input_capacity;
    g_jpege.scratch.output_capacity = new_capacity - input_capacity;

    IM_LOGD("im_vf jpege: scratch alloc bytes=%u", (unsigned)new_capacity);
    return IM_VF_OK;
}

static uint32_t im_vf_jpege_row_bytes(im_vf_pixel_format_t format,
                                     uint16_t width)
{
    switch (format) {
    case IM_VF_FMT_YUYV:
        return (uint32_t)width * 2U;
    case IM_VF_FMT_GREY:
    case IM_VF_FMT_NV12:
    case IM_VF_FMT_NV21:
        return width;
    default:
        return 0U;
    }
}

static bool im_vf_jpege_is_contiguous(const im_vf_image_t *src)
{
    uint32_t stride;

    if (src == NULL || src->vaddr[0] == NULL) {
        return false;
    }
    stride = src->stride[0] != 0U ? src->stride[0] :
             im_vf_img_default_stride(src->format, src->width);

    if (src->format != IM_VF_FMT_NV12 && src->format != IM_VF_FMT_NV21) {
        return true;
    }
    if (src->vaddr[1] == NULL) {
        return true;
    }
    return (uint8_t *)src->vaddr[1] ==
           (uint8_t *)src->vaddr[0] + stride * src->height;
}

static bool im_vf_jpege_input_needs_scratch(const im_vf_image_t *src)
{
    uint32_t expected_stride;
    uint32_t source_stride;
    bool needs;

    if (src == NULL || src->vaddr[0] == NULL) {
        return true;
    }

    expected_stride = im_vf_jpege_row_bytes(src->format, src->width);
    source_stride = src->stride[0] != 0U ? src->stride[0] : expected_stride;
    needs = !im_vf_jpege_is_contiguous(src) || source_stride != expected_stride;

    if (im_vf_jpege_backend_requires_dma_alignment() &&
        (((uintptr_t)src->vaddr[0] % IM_VF_JPEGE_DMA_ALIGN) != 0U)) {
        needs = true;
    }
    if (im_vf_jpege_backend_requires_dma_alignment() &&
        src->vaddr[1] != NULL &&
        (((uintptr_t)src->vaddr[1] % IM_VF_JPEGE_DMA_ALIGN) != 0U)) {
        needs = true;
    }
    return needs;
}

static int im_vf_jpege_copy_packed(const im_vf_image_t *src, void *dst,
                                  uint32_t dst_size)
{
    uint32_t source_stride;
    uint32_t row_bytes;
    uint32_t y;
    uint8_t *dst_bytes = (uint8_t *)dst;
    const uint8_t *src_y;
    const uint8_t *src_uv;

    if (src == NULL || dst == NULL || src->vaddr[0] == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }
    row_bytes = im_vf_jpege_row_bytes(src->format, src->width);
    if (row_bytes == 0U) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    source_stride = src->stride[0] != 0U ? src->stride[0] : row_bytes;
    if (source_stride < row_bytes) {
        return IM_VF_ERR_INVALID_ARG;
    }

    if (src->format == IM_VF_FMT_NV12 || src->format == IM_VF_FMT_NV21) {
        uint32_t packed_size = (uint32_t)src->width * src->height * 3U / 2U;
        if (dst_size < packed_size) {
            return IM_VF_ERR_NO_MEMORY;
        }
        src_y = (const uint8_t *)src->vaddr[0];
        src_uv = src->vaddr[1] != NULL ?
                 (const uint8_t *)src->vaddr[1] :
                 src_y + source_stride * src->height;
        for (y = 0U; y < src->height; y++) {
            memcpy(dst_bytes + y * src->width,
                   src_y + y * source_stride,
                   src->width);
        }
        for (y = 0U; y < src->height / 2U; y++) {
            memcpy(dst_bytes + src->width * src->height + y * src->width,
                   src_uv + y * source_stride,
                   src->width);
        }
        return IM_VF_OK;
    }

    if (dst_size < (uint32_t)src->width * src->height *
                   (src->format == IM_VF_FMT_YUYV ? 2U : 1U)) {
        return IM_VF_ERR_NO_MEMORY;
    }
    for (y = 0U; y < src->height; y++) {
        memcpy(dst_bytes + y * row_bytes,
               (const uint8_t *)src->vaddr[0] + y * source_stride,
               row_bytes);
    }
    return IM_VF_OK;
}

int im_vf_jpege_init(void)
{
    int ret;

    os_mutex_lock(&g_jpege_lock);
    if (g_jpege.user_count == 0U) {
        ret = im_vf_jpege_backend_init();
        if (ret != IM_VF_OK) {
            os_mutex_unlock(&g_jpege_lock);
            return ret;
        }
        g_jpege.backend_initialized = true;
    }
    g_jpege.user_count++;
    os_mutex_unlock(&g_jpege_lock);
    return IM_VF_OK;
}

int im_vf_jpege_encode_frame(const im_vf_image_t *src,
                            const im_vf_jpege_encode_cfg_t *cfg,
                            im_vf_jpege_output_t *output)
{
    im_vf_jpege_backend_frame_t backend_frame;
    uint8_t *input_data;
    void *output_data;
    uint32_t input_size = 0U;
    uint32_t jpeg_size = 0U;
    bool input_scratch;
    bool output_scratch;
    int ret;

    if (output != NULL) {
        output->size = 0U;
    }
    if (src == NULL || cfg == NULL || output == NULL ||
        src->vaddr[0] == NULL || output->data == NULL ||
        output->capacity == 0U) {
        IM_LOGE("im_vf jpege: invalid encode arguments");
        return IM_VF_ERR_INVALID_ARG;
    }
    if (cfg->qp > 98U) {
        IM_LOGE("im_vf jpege: invalid qp=%u", cfg->qp);
        return IM_VF_ERR_INVALID_ARG;
    }

    os_mutex_lock(&g_jpege_lock);
    if (!g_jpege.backend_initialized || g_jpege.user_count == 0U) {
        ret = IM_VF_ERR_BAD_STATE;
        goto out;
    }

    input_scratch = im_vf_jpege_input_needs_scratch(src);
    output_scratch = im_vf_jpege_backend_requires_dma_alignment() &&
                     (((uintptr_t)output->data % IM_VF_JPEGE_DMA_ALIGN) != 0U);

    if (input_scratch) {
        input_size = im_vf_img_calc_size(src->format, src->width,
                                           src->height, src->width);
        if (input_size == 0U) {
            ret = IM_VF_ERR_NOT_SUPPORTED;
            goto out;
        }
    } else if (src->format == IM_VF_FMT_NV12 || src->format == IM_VF_FMT_NV21) {
        input_size = src->stride[0] != 0U ?
                     src->stride[0] * src->height * 3U / 2U :
                     im_vf_img_calc_size(src->format, src->width,
                                           src->height, src->width);
    } else {
        input_size = src->data_size != 0U ? src->data_size :
                     im_vf_img_calc_size(src->format, src->width,
                                           src->height, src->stride[0]);
    }
    if (input_scratch || output_scratch) {
        ret = im_vf_jpege_scratch_reserve(input_scratch ? input_size : 0U,
                                         output_scratch ? output->capacity : 0U);
        if (ret != IM_VF_OK) {
            goto out;
        }
    }

    input_data = input_scratch ?
                 g_jpege.scratch.arena + g_jpege.scratch.input_offset :
                 (uint8_t *)src->vaddr[0];
    if (input_scratch) {
        ret = im_vf_jpege_copy_packed(src, input_data,
                                     g_jpege.scratch.input_capacity);
        if (ret != IM_VF_OK) {
            goto out;
        }
    }
    output_data = output_scratch ?
                  g_jpege.scratch.arena + g_jpege.scratch.output_offset :
                  output->data;

    memset(&backend_frame, 0, sizeof(backend_frame));
    backend_frame.format = src->format;
    backend_frame.width = src->width;
    backend_frame.height = src->height;
    backend_frame.stride[0] = input_scratch ? src->width : src->stride[0];
    backend_frame.stride[1] = backend_frame.stride[0];
    backend_frame.vaddr[0] = input_data;
    if (!input_scratch) {
        backend_frame.vaddr[1] = src->vaddr[1];
    } else if (src->format == IM_VF_FMT_NV12 ||
               src->format == IM_VF_FMT_NV21) {
        backend_frame.vaddr[1] = input_data + src->width * src->height;
    }
    backend_frame.data_size = input_size;
    backend_frame.jpeg_data = output_data;
    backend_frame.jpeg_capacity = output_scratch ?
                                  g_jpege.scratch.output_capacity :
                                  output->capacity;

    ret = im_vf_jpege_backend_encode(&backend_frame,
                                    cfg->qp ? cfg->qp : 30U,
                                    &jpeg_size);
    if (ret == IM_VF_OK && output_scratch) {
        if (jpeg_size > output->capacity) {
            ret = IM_VF_ERR_NO_MEMORY;
            goto out;
        }
        memcpy(output->data, output_data, jpeg_size);
    }
    if (ret == IM_VF_OK) {
        output->size = jpeg_size;
    }

out:
    os_mutex_unlock(&g_jpege_lock);
    if (ret != IM_VF_OK) {
        IM_LOGE("im_vf jpege: encode failed ret=%d", ret);
    }
    return ret;
}

int im_vf_jpege_deinit(void)
{
    os_mutex_lock(&g_jpege_lock);
    if (g_jpege.user_count == 0U) {
        os_mutex_unlock(&g_jpege_lock);
        return IM_VF_ERR_BAD_STATE;
    }

    g_jpege.user_count--;
    if (g_jpege.user_count == 0U) {
        if (g_jpege.backend_initialized) {
            im_vf_jpege_backend_deinit();
            g_jpege.backend_initialized = false;
        }
        im_vf_jpege_scratch_release();
    }
    os_mutex_unlock(&g_jpege_lock);
    return IM_VF_OK;
}
