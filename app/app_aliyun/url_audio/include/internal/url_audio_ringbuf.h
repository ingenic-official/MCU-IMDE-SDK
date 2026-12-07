#ifndef IM_URL_AUDIO_RINGBUF_H
#define IM_URL_AUDIO_RINGBUF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ring_buffer.h"
#include "internal/url_audio_common.h"

typedef struct {
    uint8_t *buf;
    struct ring_buffer_writer writer;
    struct ring_buffer_reader reader;
    SemaphoreHandle_t lock;
} url_audio_ringbuf_t;

bool url_audio_ringbuf_init(url_audio_ringbuf_t *rb, uint32_t size);
void url_audio_ringbuf_reset(url_audio_ringbuf_t *rb);
void url_audio_ringbuf_deinit(url_audio_ringbuf_t *rb);
uint32_t url_audio_ringbuf_used_size(url_audio_ringbuf_t *rb);
bool url_audio_ringbuf_write_wait(url_audio_ringbuf_t *rb,
                                  const void *data,
                                  size_t len,
                                  TickType_t timeout,
                                  const volatile bool *running);
size_t url_audio_ringbuf_read_wait(url_audio_ringbuf_t *rb,
                                   void *data,
                                   size_t len,
                                   TickType_t timeout,
                                   const volatile bool *running,
                                   const volatile bool *download_finished);

#endif
