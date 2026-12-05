/**
 * @file im_camera_frame.c
 * @brief Frame buffer allocation and queue management for VIC camera middleware.
 */
#include <malloc.h>
#include <stdint.h>
#include <string.h>

#include "hal_vic.h"
#include "im_cache.h"
#include "im_mmio.h"
#include "im_time.h"
#include "im_camera_frame.h"

struct camera_frame {
    struct list_head link;
    camera_frame_status_t status;
    void *addr;
    camera_frame_info_t info;
};

static void camera_add_free_frame(camera_device_t *dev, camera_frame_t *frame);
static void camera_add_usable_frame(camera_device_t *dev, camera_frame_t *frame);
static camera_frame_t *camera_take_free_frame(camera_device_t *dev);
static camera_frame_t *camera_take_usable_frame(camera_device_t *dev);
static error_code_t camera_submit_frame(camera_device_t *dev, camera_frame_t *frame);

/* buffer helpers */

static void *camera_dma_alloc(uint32_t align, size_t size)
{
    uint32_t line_size = (uint32_t)sys_cache_data_line_size_get();
    size_t aligned_size = size;

    if (line_size != 0U) {
        aligned_size = ((size + line_size - 1U) / line_size) * line_size;
    }

    return memalign((size_t)align, (size_t)aligned_size);
}

static void camera_dma_free(void *mem)
{
    free(mem);
}

void camera_release_buffers(camera_device_t *dev)
{
    if (dev->frames != NULL) {
        camera_dma_free(dev->frames);
    }

    if (dev->mem != NULL) {
        camera_dma_free(dev->mem);
    }

    dev->frames = NULL;
    dev->mem = NULL;
    dev->frame_count = 0U;
    memset(&dev->format, 0, sizeof(dev->format));
    memset(&dev->sensor_path, 0, sizeof(dev->sensor_path));
    memset(&dev->isp_pipeline, 0, sizeof(dev->isp_pipeline));
    INIT_LIST_HEAD(&dev->free_list);
    INIT_LIST_HEAD(&dev->usable_list);
    dev->available_frame_count = 0U;
    dev->drop_next_completed_frame = false;
    dev->dma_frame = NULL;
    dev->wait_timeout = false;
    memset(&dev->frame_stats, 0, sizeof(dev->frame_stats));
}

error_code_t camera_allocate_buffers(camera_device_t *dev,
                                     const camera_format_context_t *format)
{
    uint32_t index;
    size_t frame_mem_size;
    size_t frame_meta_size;

    dev->frame_count = CAMERA_FRAME_BUFFER_COUNT;
    frame_mem_size = (size_t)format->frame_align_size * dev->frame_count;
    frame_meta_size = sizeof(dev->frames[0]) * dev->frame_count;

    dev->mem = camera_dma_alloc(CAMERA_FRAME_ALIGN_SIZE, frame_mem_size);
    if (dev->mem == NULL) {
        camera_release_buffers(dev);
        return IM_ERR_NOT_READY;
    }

    dev->frames = camera_dma_alloc(64U, frame_meta_size);
    if (dev->frames == NULL) {
        camera_release_buffers(dev);
        return IM_ERR_NOT_READY;
    }

    memset(dev->frames, 0, frame_meta_size);

    INIT_LIST_HEAD(&dev->free_list);
    INIT_LIST_HEAD(&dev->usable_list);
    for (index = 0U; index < dev->frame_count; ++index) {
        camera_frame_t *frame = &dev->frames[index];

        INIT_LIST_HEAD(&frame->link);
        frame->addr = (uint8_t *)dev->mem + (format->frame_align_size * index);
        frame->info.index = index;
        frame->info.width = format->width;
        frame->info.height = format->height;
        frame->info.pixel_format = format->output_pixel_format;
        frame->info.yuv422_byte_order = format->output_yuv422_byte_order;
        frame->info.size = format->frame_align_size;
        frame->info.vaddr = frame->addr;
        frame->info.paddr = (uint32_t)im_mmio_virt_to_phys(frame->addr);
        camera_add_free_frame(dev, frame);
    }

    return IM_OK;
}

uint32_t camera_get_buffer_phys_base(const camera_device_t *dev)
{
    if ((dev == NULL) || (dev->frames == NULL) || (dev->frame_count == 0U)) {
        return 0U;
    }

    return dev->frames[0].info.paddr;
}

/* queue helpers */

static void camera_cache_sync(void *mem, uint32_t size)
{
    sys_cache_data_invalidate_by_addr(mem, size);
}

static void camera_add_free_frame(camera_device_t *dev, camera_frame_t *frame)
{
    frame->status = CAMERA_FRAME_STATUS_FREE;
    list_add_tail(&frame->link, &dev->free_list);
}

static void camera_add_usable_frame(camera_device_t *dev, camera_frame_t *frame)
{
    frame->status = CAMERA_FRAME_STATUS_USABLE;
    list_add_tail(&frame->link, &dev->usable_list);
    dev->available_frame_count++;
}

static camera_frame_t *camera_take_free_frame(camera_device_t *dev)
{
    camera_frame_t *frame;

    if (list_empty(&dev->free_list)) {
        return NULL;
    }

    frame = list_first_entry(&dev->free_list, camera_frame_t, link);
    list_del_init(&frame->link);
    return frame;
}

static camera_frame_t *camera_take_usable_frame(camera_device_t *dev)
{
    camera_frame_t *frame;

    if (list_empty(&dev->usable_list)) {
        return NULL;
    }

    frame = list_first_entry(&dev->usable_list, camera_frame_t, link);
    list_del_init(&frame->link);
    if (dev->available_frame_count != 0U) {
        dev->available_frame_count--;
    }

    return frame;
}

static error_code_t camera_submit_frame(camera_device_t *dev, camera_frame_t *frame)
{
    hal_isp_wdma_frame_config_t frame_config;
    error_code_t ret;

    if (frame == NULL) {
        return IM_ERR_NOT_READY;
    }

    frame->status = CAMERA_FRAME_STATUS_TRANS;

    hal_isp_wdma_frame_struct_init(&frame_config);
    frame_config.ispx = dev->isp;
    frame_config.start_address = frame->info.paddr & 0x1FFFFFF8U;
    frame_config.enable_chroma = dev->format.enable_chroma;
    if (dev->format.enable_chroma) {
        frame_config.chroma_start_address = frame_config.start_address + dev->format.uv_data_offset;
    }

    /* Static config is needed so the HAL can re-apply it after a FIFO reset. */
    ret = hal_isp_wdma_start_frame(&frame_config, &dev->isp_pipeline.wdma);
    if (ret != IM_OK) {
        frame->status = CAMERA_FRAME_STATUS_FREE;
    }

    return ret;
}

void camera_reset_lists(camera_device_t *dev)
{
    uint32_t index;

    INIT_LIST_HEAD(&dev->free_list);
    INIT_LIST_HEAD(&dev->usable_list);
    dev->available_frame_count = 0U;
    dev->drop_next_completed_frame = false;
    memset(&dev->frame_stats, 0, sizeof(dev->frame_stats));
    dev->wait_timeout = false;
    dev->dma_frame = NULL;

    for (index = 0U; index < dev->frame_count; ++index) {
        INIT_LIST_HEAD(&dev->frames[index].link);
        camera_add_free_frame(dev, &dev->frames[index]);
    }
}

error_code_t camera_prime_wdma(camera_device_t *dev)
{
    camera_frame_t *frame = camera_take_free_frame(dev);
    error_code_t ret;

    if (frame == NULL) {
        return IM_ERR_NOT_READY;
    }
    ret = camera_submit_frame(dev, frame);
    if (ret != IM_OK) {
        camera_add_free_frame(dev, frame);
        return ret;
    }

    dev->dma_frame = frame;
    return IM_OK;
}

error_code_t camera_enqueue_buffer(camera_device_t *dev, void *buffer)
{
    uint32_t frame_index;

    if (!camera_device_is_initialized(dev) || (dev->frames == NULL) || (dev->mem == NULL) ||
        (dev->format.frame_align_size == 0U)) {
        return IM_ERR_NOT_READY;
    }

    if ((uintptr_t)buffer < (uintptr_t)dev->mem) {
        return IM_ERR_INVALID_PARAM;
    }

    frame_index = (uint32_t)(((uintptr_t)buffer - (uintptr_t)dev->mem) /
                             dev->format.frame_align_size);
    if ((frame_index >= dev->frame_count) || (dev->frames[frame_index].info.vaddr != buffer)) {
        return IM_ERR_INVALID_PARAM;
    }

    return camera_enqueue_frame(dev, &dev->frames[frame_index].info);
}

void camera_skip_usable_frames(camera_device_t *dev, uint32_t frames)
{
    os_enter_critical();
    while (frames != 0U) {
        camera_frame_t *frame = camera_take_usable_frame(dev);

        if (frame == NULL) {
            break;
        }
        camera_add_free_frame(dev, frame);
        frames--;
    }
    os_exit_critical();
}

/* Called inside the frame ISR critical section. Only one buffer is submitted.
 * Unread frames can be recycled; borrowed frames cannot be overwritten. */
static void camera_rotate_completed_frame(camera_device_t *dev, bool drop_completed_frame)
{
    camera_frame_t *completed = dev->dma_frame;
    camera_frame_t *previous;
    camera_frame_t *next;
    hal_isp_wdma_done_info_t done;

    if (completed == NULL || hal_isp_wdma_read_done(dev->isp, &done) != IM_OK ||
        (done.done_address & 0x1FFFFFF8U) != (completed->info.paddr & 0x1FFFFFF8U) ||
        (dev->format.enable_chroma &&
         (done.chroma_done_address & 0x1FFFFFF8U) !=
         ((completed->info.paddr + dev->format.uv_data_offset) & 0x1FFFFFF8U))) {
        dev->frame_stats.frame_error_count++;
        return;
    }

    if (drop_completed_frame) {
        dev->frame_stats.frame_error_count++;
        if (camera_submit_frame(dev, completed) != IM_OK) {
            dev->dma_frame = NULL;
            camera_add_free_frame(dev, completed);
        }
        return;
    }

    next = camera_take_free_frame(dev);
    previous = camera_take_usable_frame(dev);
    if (next == NULL) {
        next = previous;
        previous = NULL;
    }
    if (previous != NULL) {
        camera_add_free_frame(dev, previous);
    }
    if (next == NULL) {
        /* Defensive fallback: never reuse a USER buffer, even on misuse. */
        next = completed;
        completed = NULL;
    }

    dev->dma_frame = next;
    if (camera_submit_frame(dev, next) != IM_OK) {
        dev->frame_stats.frame_error_count++;
        dev->dma_frame = NULL;
        camera_add_free_frame(dev, next);
    }
    if (completed != NULL) {
        completed->info.sequence = dev->frame_stats.frame_done_count;
        completed->info.timestamp_us = sys_time_get_us();
        camera_add_usable_frame(dev, completed);
        os_critical_thread_cond_signal(&dev->wait);
    }
}

void camera_handle_wdma_done(camera_device_t *dev, bool drop_completed_frame)
{
    os_enter_critical();

    if (!camera_device_is_streaming(dev)) {
        dev->frame_stats.frame_error_count++;
        os_exit_critical();
        return;
    }

    dev->frame_stats.frame_done_count++;
    camera_rotate_completed_frame(dev, drop_completed_frame);

    os_exit_critical();
}

/* Caller holds the frame queue critical section. */
static bool camera_has_user_frame(const camera_device_t *dev)
{
    for (uint32_t index = 0U; index < dev->frame_count; ++index) {
        if (dev->frames[index].status == CAMERA_FRAME_STATUS_USER) {
            return true;
        }
    }
    return false;
}

error_code_t camera_dequeue_frame(camera_device_t *dev,
                                  camera_frame_info_t *frame_out,
                                  uint32_t timeout_ms)
{
    camera_frame_t *frame;
    int wait_ret;

    if (frame_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    os_enter_critical();
    if (camera_has_user_frame(dev)) {
        os_exit_critical();
        return IM_ERR_BUSY;
    }
    frame = camera_take_usable_frame(dev);
    if ((frame == NULL) && (timeout_ms != 0U)) {
        wait_ret = os_critical_thread_cond_wait_timeout(&dev->wait, timeout_ms);
        if (wait_ret != 0) {
            dev->wait_timeout = true;
            os_exit_critical();
            return IM_ERR_TIMEOUT;
        }

        /* Another waiter may have borrowed a frame while we slept. */
        if (camera_has_user_frame(dev)) {
            os_exit_critical();
            return IM_ERR_BUSY;
        }
        frame = camera_take_usable_frame(dev);
    }

    if (frame == NULL) {
        os_exit_critical();
        return IM_ERR_NOT_READY;
    }

    frame->status = CAMERA_FRAME_STATUS_USER;
    camera_cache_sync(frame->addr, frame->info.size);
    *frame_out = frame->info;
    dev->wait_timeout = false;
    os_exit_critical();

    return IM_OK;
}

error_code_t camera_enqueue_frame(camera_device_t *dev, const camera_frame_info_t *frame)
{
    camera_frame_t *owned_frame;

    if ((dev == NULL) || (frame == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    if (frame->index >= dev->frame_count) {
        return IM_ERR_INVALID_PARAM;
    }

    if (!camera_device_is_initialized(dev) || (dev->frames == NULL)) {
        return IM_ERR_NOT_READY;
    }

    owned_frame = &dev->frames[frame->index];
    if ((owned_frame->info.paddr != frame->paddr) || (owned_frame->info.vaddr != frame->vaddr)) {
        return IM_ERR_INVALID_PARAM;
    }

    os_enter_critical();
    if (owned_frame->status != CAMERA_FRAME_STATUS_USER) {
        os_exit_critical();
        return IM_ERR_INVALID_PARAM;
    }

    camera_cache_sync(owned_frame->addr, owned_frame->info.size);
    camera_add_free_frame(dev, owned_frame);
    os_exit_critical();

    return IM_OK;
}
