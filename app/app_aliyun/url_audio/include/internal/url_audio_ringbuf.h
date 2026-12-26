/**
 * @file url_audio_ringbuf.h
 * @brief Share buffered MP3 data between the download and playback tasks.
 */

#ifndef IM_URL_AUDIO_RINGBUF_H
#define IM_URL_AUDIO_RINGBUF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ring_buffer.h"
#include "internal/url_audio_common.h"

/** @brief Ring buffer storage, reader, writer, and access lock. */
typedef struct {
    uint8_t *buf;
    struct ring_buffer_writer writer;
    struct ring_buffer_reader reader;
    SemaphoreHandle_t lock;
} url_audio_ringbuf_t;

/**
 * @brief Allocate the ring buffer and its lock.
 * @param[out] rb Buffer context to initialize.
 * @param[in] size Capacity in bytes.
 * @return True on success; false on invalid input or allocation failure.
 */
bool url_audio_ringbuf_init(url_audio_ringbuf_t *rb, uint32_t size);
/**
 * @brief Discard buffered data while keeping the allocation.
 * @param[in,out] rb Buffer to reset.
 */
void url_audio_ringbuf_reset(url_audio_ringbuf_t *rb);
/**
 * @brief Release the ring buffer and its lock.
 * @param[in,out] rb Buffer to release.
 */
void url_audio_ringbuf_deinit(url_audio_ringbuf_t *rb);
/**
 * @brief Get the number of buffered bytes.
 * @param[in,out] rb Buffer to query.
 * @return The byte count, or zero if the buffer is unavailable.
 */
uint32_t url_audio_ringbuf_used_size(url_audio_ringbuf_t *rb);
/**
 * @brief Write data, waiting for space as needed.
 * @param[in,out] rb Destination ring buffer.
 * @param[in] data Source data.
 * @param[in] len Number of bytes to write.
 * @param[in] timeout Wait limit in FreeRTOS ticks.
 * @param[in] running Optional cancellation flag; false cancels the write.
 * @return True if all bytes were written; false on failure, timeout, or cancellation.
 * @note A failed write may already have stored part of the data.
 */
bool url_audio_ringbuf_write_wait(url_audio_ringbuf_t *rb,
                                  const void *data,
                                  size_t len,
                                  TickType_t timeout,
                                  const volatile bool *running);
/**
 * @brief Read available data, waiting if the buffer is initially empty.
 * @param[in,out] rb Source ring buffer.
 * @param[out] data Destination buffer.
 * @param[in] len Maximum number of bytes to read.
 * @param[in] timeout Wait limit in FreeRTOS ticks.
 * @param[in] running Optional flag indicating whether the pipeline is running.
 * @param[in] download_finished Optional flag indicating whether the producer has finished.
 * @return The number of bytes read, which can be less than @p len.
 */
size_t url_audio_ringbuf_read_wait(url_audio_ringbuf_t *rb,
                                   void *data,
                                   size_t len,
                                   TickType_t timeout,
                                   const volatile bool *running,
                                   const volatile bool *download_finished);

#endif
