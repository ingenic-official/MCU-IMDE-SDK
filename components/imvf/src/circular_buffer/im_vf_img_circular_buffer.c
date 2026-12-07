#include <stdint.h>
#include <string.h>
#include "im_log.h"
#include "im_vf_img_circular_buffer.h"
#include "malloc.h"
#include <os.h>
#include <os/mutex.h>

typedef struct {
    im_vf_image_t img;
    uint8_t *data;
    int32_t ref_cnt;
} im_vf_internal_img_buf;

struct im_vf_img_circular_buf {
    im_vf_internal_img_buf *frames;
    size_t capacity;
    size_t max_data_size;
    size_t count;
    size_t write_idx;
    size_t read_idx;
    struct mutex mutex;
};

/* Rebase plane addresses onto the cache-owned copy of the same payload. */
static void img_buffer_set_image(im_vf_internal_img_buf *cached_frame, const im_vf_image_t *frame)
{
    cached_frame->img = *frame;
    cached_frame->img.vaddr[0] = cached_frame->data;
    for (size_t i = 1; i < 3; i++) {
        uintptr_t offset = (uintptr_t)frame->vaddr[i] - (uintptr_t)frame->vaddr[0];
        cached_frame->img.vaddr[i] = frame->vaddr[i] != NULL && offset < frame->data_size ?
                            cached_frame->data + offset : NULL;
    }
}

// Calculate the next buffer index.
static size_t next_idx(size_t idx, size_t capacity)
{
    return (idx + 1) % capacity;
}

// Lock the mutex.
static bool img_buffer_mutex_lock(struct mutex *mutex)
{
    if (mutex == NULL) {
        return false;
    }

    return os_mutex_lock_timeout(
               mutex,
               (unsigned int)OS_TIMEOUT_NOT_LIMIT_MS) == 0;
}

// Helper function: unlock the mutex.
static void img_buffer_mutex_unlock(struct mutex *mutex)
{
    if (mutex != NULL) {
        os_mutex_unlock(mutex);
    }
}

int im_vf_img_circular_buf_create(size_t capacity, size_t max_data_size, im_vf_img_circular_buf_handle_t *out_handle)
{
    struct im_vf_img_circular_buf *buf;
    size_t frame_bytes;
    size_t i;

    if (out_handle == NULL) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_ARG;
    }
    *out_handle = NULL;

    if (capacity == 0 || max_data_size == 0) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_ARG;
    }

    if (capacity > SIZE_MAX / sizeof(im_vf_internal_img_buf)) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_ARG;
    }
    frame_bytes = capacity * sizeof(im_vf_internal_img_buf);

    // Allocate the buffer control block.
    buf = (struct im_vf_img_circular_buf *)malloc(sizeof(*buf));
    if (buf == NULL) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_NO_MEMORY;
    }
    memset(buf, 0, sizeof(*buf));

    // Initialize buffer parameters.
    buf->capacity = capacity;
    buf->max_data_size = max_data_size;
    buf->count = 0;
    buf->write_idx = 0;
    buf->read_idx = 0;

    os_mutex_init(&buf->mutex);

    // Allocate the frame array.
    buf->frames = (im_vf_internal_img_buf *)malloc(frame_bytes);
    if (buf->frames == NULL) {
        os_mutex_uninit(&buf->mutex);
        free(buf);
        return IM_VF_IMG_CIRCULAR_BUF_ERR_NO_MEMORY;
    }
    memset(buf->frames, 0, frame_bytes);

    // Preallocate each frame data buffer and initialize its reference count.
    for (i = 0; i < capacity; i++) {
        /* JPEGE reads this payload through DMA and requires a 256-byte address. */
        buf->frames[i].data = (uint8_t *)memalign(256U, max_data_size);
        if (buf->frames[i].data == NULL) {
            // Release previously allocated resources.
            while (i > 0) {
                i--;
                free(buf->frames[i].data);
            }
            free(buf->frames);
            os_mutex_uninit(&buf->mutex);
            free(buf);
            return IM_VF_IMG_CIRCULAR_BUF_ERR_NO_MEMORY;
        }
        memset(&buf->frames[i].img, 0, sizeof(buf->frames[i].img));
        buf->frames[i].ref_cnt = 0; // Initialize the reference count to 0 (not in use).
    }

    *out_handle = buf;
    return IM_VF_IMG_CIRCULAR_BUF_OK;
}

int im_vf_img_circular_buf_prefill_uv(im_vf_img_circular_buf_handle_t handle, uint16_t width, uint16_t height)
{
    size_t y_size;
    size_t uv_size;
    size_t i;

    if (handle == NULL || width == 0 || height == 0) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_ARG;
    }

    y_size = (size_t)width * (size_t)height;
    uv_size = y_size / 2U;
    if ((y_size & 1U) != 0 || y_size + uv_size > handle->max_data_size) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_ARG;
    }

    if (!img_buffer_mutex_lock(&handle->mutex)) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_STATE;
    }

    for (i = 0; i < handle->capacity; i++) {
        if (handle->frames[i].data != NULL) {
            memset(handle->frames[i].data + y_size, 0x80, uv_size);
        }
    }

    img_buffer_mutex_unlock(&handle->mutex);

    return IM_VF_IMG_CIRCULAR_BUF_OK;
}

int im_vf_img_circular_buf_write(im_vf_img_circular_buf_handle_t handle, const im_vf_image_t *frame)
{
    if (handle == NULL || frame == NULL || frame->vaddr[0] == NULL || frame->data_size > handle->max_data_size) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_ARG;
    }

    if (!img_buffer_mutex_lock(&handle->mutex)) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_STATE;
    }

    if (handle->count >= handle->capacity) {
        size_t count = handle->count;
        size_t capacity = handle->capacity;
        img_buffer_mutex_unlock(&handle->mutex);
        IM_LOGE("Buffer full: frame id:%lu (count=%lu, capacity=%lu)\n",
                (unsigned long)frame->frame_id, (unsigned long)count,
                (unsigned long)capacity);
        return IM_VF_IMG_CIRCULAR_BUF_ERR_FULL;
    }

    im_vf_internal_img_buf *write_frame = &handle->frames[handle->write_idx];
    int result = IM_VF_IMG_CIRCULAR_BUF_ERR_BUSY;
    if (write_frame->ref_cnt == 0) {
        // dmacpy(write_frame->data, data, frame->data_size);
        memcpy(write_frame->data, frame->vaddr[0], frame->data_size);
        img_buffer_set_image(write_frame, frame);
        write_frame->ref_cnt = 0;
        handle->write_idx = next_idx(handle->write_idx, handle->capacity);
        handle->count++;
        result = IM_VF_IMG_CIRCULAR_BUF_OK;
    } else {
        IM_LOGE("Buffer slot busy: frame_id:%lu, write_idx=%lu, ref_cnt=%ld\n",
                (unsigned long)frame->frame_id,
                (unsigned long)handle->write_idx,
                (long)write_frame->ref_cnt);
    }

    img_buffer_mutex_unlock(&handle->mutex);
    return result;
}

int im_vf_img_circular_buf_write_latest(im_vf_img_circular_buf_handle_t handle, const im_vf_image_t *frame)
{
    im_vf_internal_img_buf *read_frame;
    im_vf_internal_img_buf *write_frame;
    size_t write_idx;

    if (handle == NULL || frame == NULL || frame->vaddr[0] == NULL ||
        frame->data_size > handle->max_data_size) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_ARG;
    }

    if (!img_buffer_mutex_lock(&handle->mutex)) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_STATE;
    }

    if (handle->count == 0) {
        write_idx = handle->write_idx;
        write_frame = &handle->frames[write_idx];
        if (write_frame->ref_cnt != 0) {
            img_buffer_mutex_unlock(&handle->mutex);
            return IM_VF_IMG_CIRCULAR_BUF_ERR_BUSY;
        }

        handle->read_idx = write_idx;
        handle->write_idx = next_idx(write_idx, handle->capacity);
        handle->count = 1;
    } else {
        read_frame = &handle->frames[handle->read_idx];
        if (read_frame->ref_cnt > 0) {
            if (handle->capacity < 2) {
                img_buffer_mutex_unlock(&handle->mutex);
                return IM_VF_IMG_CIRCULAR_BUF_ERR_BUSY;
            }

            /* Preserve the frame in use and keep only the latest frame pending. */
            write_idx = next_idx(handle->read_idx, handle->capacity);
            write_frame = &handle->frames[write_idx];
            if (write_frame->ref_cnt != 0) {
                img_buffer_mutex_unlock(&handle->mutex);
                return IM_VF_IMG_CIRCULAR_BUF_ERR_BUSY;
            }

            handle->write_idx = next_idx(write_idx, handle->capacity);
            handle->count = 2;
        } else {
            /* If no frame is in use, discard queued frames and overwrite the next frame to read. */
            write_idx = handle->read_idx;
            write_frame = read_frame;
            handle->write_idx = next_idx(write_idx, handle->capacity);
            handle->count = 1;
        }
    }

    memcpy(write_frame->data, frame->vaddr[0], frame->data_size);
    img_buffer_set_image(write_frame, frame);
    write_frame->ref_cnt = 0;

    img_buffer_mutex_unlock(&handle->mutex);
    return IM_VF_IMG_CIRCULAR_BUF_OK;
}

int im_vf_img_circular_buf_write_grey_as_nv12(im_vf_img_circular_buf_handle_t handle, const im_vf_image_t *frame)
{
    size_t y_size;
    size_t uv_size;
    size_t nv12_size;
    im_vf_internal_img_buf *write_frame;
    im_vf_image_t dst_header;

    if (handle == NULL || frame == NULL || frame->vaddr[0] == NULL ||
        frame->width == 0 || frame->height == 0) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_ARG;
    }

    /* Only luma-plane inputs can be copied into an NV12 Y plane. */
    if (frame->format != IM_VF_FMT_GREY && frame->format != IM_VF_FMT_NV12) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_NOT_SUPPORTED;
    }

    y_size = (size_t)frame->width * (size_t)frame->height;
    uv_size = y_size / 2;
    nv12_size = y_size + uv_size;
    if ((y_size & 1U) != 0 || frame->data_size < y_size ||
        nv12_size > handle->max_data_size) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_ARG;
    }

    if (!img_buffer_mutex_lock(&handle->mutex)) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_STATE;
    }

    if (handle->count >= handle->capacity) {
        img_buffer_mutex_unlock(&handle->mutex);
        return IM_VF_IMG_CIRCULAR_BUF_ERR_FULL;
    }

    write_frame = &handle->frames[handle->write_idx];
    if (write_frame->ref_cnt != 0) {
        img_buffer_mutex_unlock(&handle->mutex);
        return IM_VF_IMG_CIRCULAR_BUF_ERR_BUSY;
    }

    memcpy(write_frame->data, frame->vaddr[0], y_size);
    memset(write_frame->data + y_size, 0x80, uv_size);

    dst_header = *frame;
    dst_header.format = IM_VF_FMT_NV12;
    dst_header.data_size = (uint32_t)nv12_size;
    dst_header.stride[0] = frame->width;
    dst_header.stride[1] = frame->width;
    dst_header.stride[2] = 0;
    dst_header.vaddr[1] = (uint8_t *)frame->vaddr[0] + y_size;
    dst_header.vaddr[2] = NULL;
    img_buffer_set_image(write_frame, &dst_header);
    write_frame->ref_cnt = 0;
    handle->write_idx = next_idx(handle->write_idx, handle->capacity);
    handle->count++;

    img_buffer_mutex_unlock(&handle->mutex);
    return IM_VF_IMG_CIRCULAR_BUF_OK;
}

int im_vf_img_circular_buf_write_y_only(im_vf_img_circular_buf_handle_t handle, const im_vf_image_t *frame)
{
    size_t y_size;
    size_t uv_size;
    size_t nv12_size;
    im_vf_internal_img_buf *write_frame;
    im_vf_image_t dst_header;

    if (handle == NULL || frame == NULL || frame->vaddr[0] == NULL ||
        frame->width == 0 || frame->height == 0) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_ARG;
    }

    /* Only luma-plane inputs can be copied into an NV12 Y plane. */
    if (frame->format != IM_VF_FMT_GREY && frame->format != IM_VF_FMT_NV12) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_NOT_SUPPORTED;
    }

    y_size = (size_t)frame->width * (size_t)frame->height;
    uv_size = y_size / 2;
    nv12_size = y_size + uv_size;
    if ((y_size & 1U) != 0 || frame->data_size < y_size ||
        nv12_size > handle->max_data_size) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_ARG;
    }

    if (!img_buffer_mutex_lock(&handle->mutex)) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_STATE;
    }

    if (handle->count >= handle->capacity) {
        img_buffer_mutex_unlock(&handle->mutex);
        return IM_VF_IMG_CIRCULAR_BUF_ERR_FULL;
    }

    write_frame = &handle->frames[handle->write_idx];
    if (write_frame->ref_cnt != 0) {
        img_buffer_mutex_unlock(&handle->mutex);
        return IM_VF_IMG_CIRCULAR_BUF_ERR_BUSY;
    }

    memcpy(write_frame->data, frame->vaddr[0], y_size);

    dst_header = *frame;
    dst_header.format = IM_VF_FMT_NV12;
    dst_header.data_size = (uint32_t)nv12_size;
    dst_header.stride[0] = frame->width;
    dst_header.stride[1] = frame->width;
    dst_header.stride[2] = 0;
    dst_header.vaddr[1] = (uint8_t *)frame->vaddr[0] + y_size;
    dst_header.vaddr[2] = NULL;
    img_buffer_set_image(write_frame, &dst_header);
    write_frame->ref_cnt = 0;
    handle->write_idx = next_idx(handle->write_idx, handle->capacity);
    handle->count++;

    img_buffer_mutex_unlock(&handle->mutex);
    return IM_VF_IMG_CIRCULAR_BUF_OK;
}

int im_vf_img_circular_buf_write_yuyv_as_grey(im_vf_img_circular_buf_handle_t handle, const im_vf_image_t *frame)
{
    uint64_t y_bytes;
    uint64_t nv12_bytes;
    size_t y_size;
    size_t uv_size;
    size_t nv12_size;
    uint32_t x;
    uint32_t y;
    im_vf_internal_img_buf *write_frame;
    im_vf_image_t dst_header;

    if (handle == NULL || frame == NULL || frame->vaddr[0] == NULL ||
        frame->width == 0 || frame->height == 0) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_ARG;
    }

    if (frame->format != IM_VF_FMT_YUYV) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_NOT_SUPPORTED;
    }

    /* YUYV is 4:2:2; the NV12 destination is 4:2:0, so both dimensions must be even. */
    if ((frame->width & 1U) != 0 || (frame->height & 1U) != 0 ||
        frame->stride[0] < (uint64_t)frame->width * 2U ||
        (uint64_t)frame->stride[0] * frame->height > frame->data_size) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_ARG;
    }

    y_bytes = (uint64_t)frame->width * (uint64_t)frame->height;
    nv12_bytes = y_bytes + y_bytes / 2U;
    if (nv12_bytes > SIZE_MAX || nv12_bytes > handle->max_data_size) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_ARG;
    }
    y_size = (size_t)y_bytes;
    uv_size = (size_t)(y_bytes / 2U);
    nv12_size = (size_t)nv12_bytes;

    if (!img_buffer_mutex_lock(&handle->mutex)) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_STATE;
    }

    if (handle->count >= handle->capacity) {
        img_buffer_mutex_unlock(&handle->mutex);
        return IM_VF_IMG_CIRCULAR_BUF_ERR_FULL;
    }

    write_frame = &handle->frames[handle->write_idx];
    if (write_frame->ref_cnt != 0) {
        img_buffer_mutex_unlock(&handle->mutex);
        return IM_VF_IMG_CIRCULAR_BUF_ERR_BUSY;
    }

    /* YUYV stores Y0/U/Y1/V; take only the luma bytes and leave chroma neutral. */
    for (y = 0; y < frame->height; y++) {
        const uint8_t *src_row = (const uint8_t *)frame->vaddr[0] +
                                 (size_t)y * frame->stride[0];
        uint8_t *dst_row = write_frame->data + (size_t)y * frame->width;

        for (x = 0; x < frame->width; x++) {
            dst_row[x] = src_row[(size_t)x * 2U];
        }
    }
    memset(write_frame->data + y_size, 0x80, uv_size);

    dst_header = *frame;
    dst_header.format = IM_VF_FMT_NV12;
    dst_header.data_size = (uint32_t)nv12_size;
    dst_header.stride[0] = frame->width;
    dst_header.stride[1] = frame->width;
    dst_header.stride[2] = 0;
    dst_header.vaddr[1] = (uint8_t *)frame->vaddr[0] + y_size;
    dst_header.vaddr[2] = NULL;
    img_buffer_set_image(write_frame, &dst_header);
    write_frame->ref_cnt = 0;
    handle->write_idx = next_idx(handle->write_idx, handle->capacity);
    handle->count++;

    img_buffer_mutex_unlock(&handle->mutex);
    return IM_VF_IMG_CIRCULAR_BUF_OK;
}

void print_ptr_debug(im_vf_img_circular_buf_handle_t handle, const char *operation)
{
    (void)operation;

    if (handle == NULL)
        return;
    IM_LOGD("[debug] %s: read_idx=%lu (addr=%p), write_idx=%lu (addr=%p)\n",
            operation, (unsigned long)handle->read_idx,
            (void *)&handle->read_idx, (unsigned long)handle->write_idx,
            (void *)&handle->write_idx);
}

int im_vf_img_circular_buf_read(im_vf_img_circular_buf_handle_t handle, const im_vf_image_t **frame)
{
    if (handle == NULL || frame == NULL) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_ARG;
    }

    if (!img_buffer_mutex_lock(&handle->mutex)) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_STATE;
    }

    // Check that read_idx is within the valid range.
    if (handle->read_idx >= handle->capacity) {
        IM_LOGE("Error: read_idx error!!！read_idx=%lu, capacity=%lu\n",
                (unsigned long)handle->read_idx,
                (unsigned long)handle->capacity);
        img_buffer_mutex_unlock(&handle->mutex);
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_STATE;
    }

    if (handle->count == 0) {
        img_buffer_mutex_unlock(&handle->mutex);
        return IM_VF_IMG_CIRCULAR_BUF_ERR_EMPTY;
    }

    /* A nonempty queue identifies a produced frame; its ID may be zero. */
    im_vf_internal_img_buf *read_frame = &handle->frames[handle->read_idx];
    int result = IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_STATE;
    if (read_frame->ref_cnt >= 0) {
        // Increment the reference count for a new consumer.
        read_frame->ref_cnt++;
        // Return the internal frame pointer using the public image type.
        *frame = &read_frame->img;
        result = IM_VF_IMG_CIRCULAR_BUF_OK;
    }
    // print_ptr_debug(handle, "read after");

    img_buffer_mutex_unlock(&handle->mutex);
    return result;
}

int im_vf_img_circular_buf_release(im_vf_img_circular_buf_handle_t handle, const im_vf_image_t *frame)
{
    if (handle == NULL || frame == NULL) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_ARG;
    }

    // Convert to the internal frame structure.
    im_vf_internal_img_buf *internal_frame = (im_vf_internal_img_buf *)frame;

    if (!img_buffer_mutex_lock(&handle->mutex)) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_STATE;
    }

    bool released_last_ref = false;
    if (internal_frame->ref_cnt > 0) {
        internal_frame->ref_cnt--;
        released_last_ref = (internal_frame->ref_cnt == 0);
    }

    // Remove the current read frame from the queue only after its last reference is released.
    if (released_last_ref && internal_frame == &handle->frames[handle->read_idx]) {
        handle->read_idx = next_idx(handle->read_idx, handle->capacity);
        if (handle->count > 0) {
            handle->count--;
        }
    }

    img_buffer_mutex_unlock(&handle->mutex);
    return IM_VF_IMG_CIRCULAR_BUF_OK;
}

bool im_vf_img_circular_buf_is_empty(im_vf_img_circular_buf_handle_t handle)
{
    if (handle == NULL) {
        return true;
    }

    if (!img_buffer_mutex_lock(&handle->mutex)) {
        IM_LOGE("im_vf_img_circular_buf_is_empty: lock fail！\n");
        return false; // Avoid reporting empty on failure; adjust as needed.
    }

    bool is_empty = (handle->count == 0);

    img_buffer_mutex_unlock(&handle->mutex);
    return is_empty;
}

bool im_vf_img_circular_buf_is_full(im_vf_img_circular_buf_handle_t handle)
{
    if (handle == NULL) {
        return false;
    }

    if (!img_buffer_mutex_lock(&handle->mutex)) {
        return false;
    }

    bool is_full = (handle->count >= handle->capacity);

    img_buffer_mutex_unlock(&handle->mutex);
    return is_full;
}

int im_vf_img_circular_buf_destroy(im_vf_img_circular_buf_handle_t handle)
{
    if (handle == NULL) {
        IM_LOGE("im_vf_img_circular_buf_destroy: handle is NULL\n");
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_ARG;
    }

    os_mutex_uninit(&handle->mutex);

    // Free all frame data buffers.
    for (size_t i = 0; i < handle->capacity; i++) {
        free(handle->frames[i].data);
    }

    // Free the frame array.
    free(handle->frames);

    // Free the control block, including its embedded mutex.
    free(handle);
    return IM_VF_IMG_CIRCULAR_BUF_OK;
}

// Implement the write index query interface.
int im_vf_img_circular_buf_get_write_index(im_vf_img_circular_buf_handle_t handle, size_t *out_index)
{
    if (handle == NULL || out_index == NULL) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_ARG;
    }
    if (!img_buffer_mutex_lock(&handle->mutex)) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_STATE;
    }
    size_t write_idx = handle->write_idx;
    img_buffer_mutex_unlock(&handle->mutex);
    *out_index = write_idx;
    return IM_VF_IMG_CIRCULAR_BUF_OK;
}

// Implement the read index query interface.
int im_vf_img_circular_buf_get_read_index(im_vf_img_circular_buf_handle_t handle, size_t *out_index)
{
    if (handle == NULL || out_index == NULL) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_ARG;
    }
    if (!img_buffer_mutex_lock(&handle->mutex)) {
        return IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_STATE;
    }
    size_t read_idx = handle->read_idx;
    img_buffer_mutex_unlock(&handle->mutex);
    *out_index = read_idx;
    return IM_VF_IMG_CIRCULAR_BUF_OK;
}
