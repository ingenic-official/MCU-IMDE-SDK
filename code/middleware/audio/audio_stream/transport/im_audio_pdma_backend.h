/**
 * @file im_audio_pdma_backend.h
 * @brief PDMA audio backend for the generic audio DMA transport.
 */
#ifndef IM_AUDIO_PDMA_BACKEND_H
#define IM_AUDIO_PDMA_BACKEND_H

#include "im_dma.h"
#include "im_audio_dma_transport.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Runtime for one audio stream PDMA channel. */
typedef struct {
    im_dma_t dma;
    im_audio_dma_backend_period_cb_t period_cb;
    im_audio_dma_backend_error_cb_t error_cb;
    void *event_context;
    void *buffer;
    uintptr_t peripheral_address;
    uint32_t buffer_bytes;
    uint32_t period_bytes;
    uint32_t period_count;
    uint32_t segment_index;
    im_audio_dma_direction_t direction;
    uint8_t request_id;
    bool initialized;
    bool opened;
    volatile bool running;
    volatile bool stop_requested;
} im_audio_pdma_backend_t;

/** PDMA audio operations consumed by im_audio_dma_transport. */
extern const im_audio_dma_backend_ops_t im_audio_pdma_backend_ops;

/**
 * @brief Initialize one caller-owned backend object before transport registration.
 * @note One backend object may be bound to only one transport at a time.
 */
error_code_t im_audio_pdma_backend_init(im_audio_pdma_backend_t *backend);

#ifdef __cplusplus
}
#endif

#endif /* IM_AUDIO_PDMA_BACKEND_H */
