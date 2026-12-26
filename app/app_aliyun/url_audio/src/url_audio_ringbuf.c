/**
 * @file url_audio_ringbuf.c
 * @brief Synchronize access to the MP3 download buffer.
 */

#include <string.h>
#include <stdlib.h>

#include "internal/url_audio_ringbuf.h"

bool url_audio_ringbuf_init(url_audio_ringbuf_t *rb, uint32_t size)
{
    if (rb == NULL || size == 0) {
        URL_AUDIO_LOG_E("invalid ring buffer param");
        return false;
    }

    memset(rb, 0, sizeof(*rb));
    rb->buf = malloc(size);
    if (rb->buf == NULL) {
        URL_AUDIO_LOG_E("alloc ring buffer memory failed, size=%u", size);
        return false;
    }

    rb->lock = xSemaphoreCreateMutex();
    if (rb->lock == NULL) {
        URL_AUDIO_LOG_E("create ring buffer mutex failed");
        free(rb->buf);
        rb->buf = NULL;
        return false;
    }

    memset(rb->buf, 0, size);
    ring_buffer_writer_init(&rb->writer, rb->buf, size);
    ring_buffer_reader_init(&rb->reader, &rb->writer);
    return true;
}

void url_audio_ringbuf_reset(url_audio_ringbuf_t *rb)
{
    uint32_t size;

    if (rb == NULL || rb->buf == NULL || rb->lock == NULL) {
        return;
    }

    if (xSemaphoreTake(rb->lock, portMAX_DELAY) == pdTRUE) {
        size = rb->writer.buffer_size;
        memset(rb->buf, 0, size);
        ring_buffer_writer_init(&rb->writer, rb->buf, size);
        ring_buffer_reader_init(&rb->reader, &rb->writer);
        xSemaphoreGive(rb->lock);
    }
}

void url_audio_ringbuf_deinit(url_audio_ringbuf_t *rb)
{
    if (rb == NULL) {
        return;
    }

    if (rb->lock) {
        vSemaphoreDelete(rb->lock);
        rb->lock = NULL;
    }

    if (rb->buf) {
        free(rb->buf);
        rb->buf = NULL;
    }

    memset(rb, 0, sizeof(*rb));
}

uint32_t url_audio_ringbuf_used_size(url_audio_ringbuf_t *rb)
{
    uint32_t used = 0;

    if (rb == NULL || rb->lock == NULL) {
        return 0;
    }

    if (xSemaphoreTake(rb->lock, portMAX_DELAY) == pdTRUE) {
        used = ring_buffer_used_size(&rb->reader);
        xSemaphoreGive(rb->lock);
    }

    return used;
}

bool url_audio_ringbuf_write_wait(url_audio_ringbuf_t *rb,
                                  const void *data,
                                  size_t len,
                                  TickType_t timeout,
                                  const volatile bool *running)
{
    const uint8_t *ptr = (const uint8_t *)data;
    size_t written = 0;
    TickType_t start_tick;

    if (rb == NULL || rb->lock == NULL || data == NULL) {
        return false;
    }

    start_tick = xTaskGetTickCount();
    while (written < len) {
        size_t free_size = 0;
        size_t to_write;

        if (running && !*running) {
            return false;
        }

        if (xSemaphoreTake(rb->lock, portMAX_DELAY) == pdTRUE) {
            free_size = ring_buffer_free_size(&rb->reader);
            if (free_size > 0) {
                to_write = len - written;
                if (to_write > free_size) {
                    to_write = free_size;
                }
                ring_buffer_write(&rb->writer, (void *)(ptr + written), to_write);
                written += to_write;
            }
            xSemaphoreGive(rb->lock);
        }

        if (written >= len) {
            break;
        }
        if ((xTaskGetTickCount() - start_tick) >= timeout) {
            return false;
        }

        vTaskDelay(pdMS_TO_TICKS(URL_AUDIO_RINGBUF_WAIT_SLICE_MS));
    }

    return true;
}

size_t url_audio_ringbuf_read_wait(url_audio_ringbuf_t *rb,
                                   void *data,
                                   size_t len,
                                   TickType_t timeout,
                                   const volatile bool *running,
                                   const volatile bool *download_finished)
{
    uint8_t *ptr = (uint8_t *)data;
    size_t total_read = 0;
    TickType_t start_tick;

    if (rb == NULL || rb->lock == NULL || data == NULL || len == 0) {
        return 0;
    }

    start_tick = xTaskGetTickCount();
    while (total_read < len) {
        size_t to_read = 0;

        if (xSemaphoreTake(rb->lock, portMAX_DELAY) == pdTRUE) {
            uint32_t used = ring_buffer_used_size(&rb->reader);
            if (used > 0) {
                to_read = len - total_read;
                if (to_read > used) {
                    to_read = used;
                }
                total_read += ring_buffer_read(&rb->reader, ptr + total_read, to_read);
            }
            xSemaphoreGive(rb->lock);
        }

        if (total_read >= len) {
            break;
        }
        if (download_finished && *download_finished && url_audio_ringbuf_used_size(rb) == 0) {
            break;
        }
        if (running && !*running && !(download_finished && *download_finished)) {
            break;
        }
        if (total_read > 0) {
            break;
        }
        if ((xTaskGetTickCount() - start_tick) >= timeout) {
            break;
        }

        vTaskDelay(pdMS_TO_TICKS(URL_AUDIO_RINGBUF_WAIT_SLICE_MS));
    }

    return total_read;
}
