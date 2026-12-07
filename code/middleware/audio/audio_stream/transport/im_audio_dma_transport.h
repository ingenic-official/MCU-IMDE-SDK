/**
 * @file im_audio_dma_transport.h
 * @brief DMA transport boundary for basic audio streams.
 */
#ifndef IM_AUDIO_DMA_TRANSPORT_H
#define IM_AUDIO_DMA_TRANSPORT_H

#include "im_audio_buffer_types.h"
#include "im_audio_controller_adapter.h"
#include "im_audio_transport.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct im_audio_dma_transport im_audio_dma_transport_t;

/** @brief Direction of a peripheral DMA transfer. */
typedef enum {
    IM_AUDIO_DMA_PERIPHERAL_TO_MEMORY = 0U,
    IM_AUDIO_DMA_MEMORY_TO_PERIPHERAL,
} im_audio_dma_direction_t;

/**
 * @brief Successful period completion reported by a platform backend.
 * @param event_context Opaque context supplied when the backend was prepared.
 * @param completed_period_index Index of the completed period modulo the
 * configured period count.
 * @param timestamp_us Completion timestamp in microseconds.
 * @note This callback runs in interrupt context and must not block. It shall
 * not perform logging, acquire a mutex, or execute any other long-running
 * operation.
 */
typedef void (*im_audio_dma_backend_period_cb_t)(void *event_context,
                                                 uint32_t completed_period_index,
                                                 uint64_t timestamp_us);

/**
 * @brief Terminal transport error reported by a platform backend.
 * @param event_context Opaque context supplied when the backend was prepared.
 * @param error_flags Nonzero bitmask of IM_AUDIO_STREAM_EVENT_FLAG_* values
 * describing the terminal error.
 * @note This callback runs in interrupt context and must not block. It shall
 * not perform logging, acquire a mutex, or execute any other long-running
 * operation.
 */
typedef void (*im_audio_dma_backend_error_cb_t)(void *event_context,
                                                uint32_t error_flags);

/**
 * @brief Platform DMA operations consumed by the generic audio transport.
 *
 * This boundary intentionally does not expose a DMA HAL handle. Platform
 * backends map these operations to their own channel and descriptor APIs.
 */
typedef struct {
    error_code_t (*prepare)(void *backend_context,
                            const im_audio_dma_endpoint_t *endpoint,
                            im_audio_dma_direction_t direction,
                            void *buffer,
                            uint32_t period_bytes,
                            uint32_t period_count,
                            im_audio_dma_backend_period_cb_t period_cb,
                            im_audio_dma_backend_error_cb_t error_cb,
                            void *event_context,
                            void **backend_state_out);
    error_code_t (*start)(void *backend_context,
                          void *backend_state);
    error_code_t (*stop)(void *backend_context,
                         void *backend_state);
    error_code_t (*release)(void *backend_context,
                            void *backend_state);
    error_code_t (*read_sync)(void *backend_context,
                              void *backend_state,
                              void *data,
                              uint32_t data_bytes);
    error_code_t (*write_sync)(void *backend_context,
                               void *backend_state,
                               const void *data,
                               uint32_t data_bytes);
} im_audio_dma_backend_ops_t;

/** @brief Audio DMA transport state. */
struct im_audio_dma_transport {
    im_audio_stream_handle_t *stream;
    im_audio_controller_t *controller;
    im_audio_stream_t stream_id;
    uint32_t fifo_threshold;
    const im_audio_dma_backend_ops_t *backend_ops;
    void *backend_context;
    void *backend_state;
    im_audio_dma_endpoint_t endpoint;
    bool prepared;
    bool running;
};

/** Generic provider operations used to attach an audio DMA transport. */
extern const im_audio_stream_transport_provider_ops_t im_audio_dma_transport_provider_ops;

/**
 * @brief Register a caller-owned DMA transport for one directional stream.
 * @param transport Caller-owned DMA transport state to initialize.
 * @param controller Audio controller that owns the stream DMA endpoint.
 * @param stream Single directional stream identifier.
 * @param fifo_threshold Controller FIFO threshold, or zero when the controller
 *        has no programmable threshold. A zero value skips threshold setup and
 *        is still forwarded when requesting the controller DMA endpoint.
 * @param backend_ops Platform DMA backend operations used by this transport.
 * @param backend_context Opaque backend context passed to backend_ops.
 * @return IM_OK on success, otherwise IM_ERR_INVALID_PARAM for a NULL or
 *         invalid argument.
 */
error_code_t im_audio_dma_transport_register(im_audio_dma_transport_t *transport,
                                             im_audio_controller_t *controller,
                                             im_audio_stream_t stream,
                                             uint32_t fifo_threshold,
                                             const im_audio_dma_backend_ops_t *backend_ops,
                                             void *backend_context);

/**
 * @brief Attach the transport to a basic stream and register its operations.
 * @param transport Caller-owned DMA transport previously initialized by
 *        im_audio_dma_transport_register().
 * @param stream Basic stream handle to attach.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for a NULL argument,
 *         IM_ERR_BUSY when the transport is already attached/prepared or the
 *         stream identifier does not match, or the error from
 *         im_audio_stream_transport_attach() otherwise.
 */
error_code_t im_audio_dma_transport_attach(im_audio_dma_transport_t *transport,
                                           im_audio_stream_handle_t *stream);

/**
 * @brief Detach one released DMA transport from its configured basic stream.
 * @param transport Caller-owned DMA transport to detach.
 * @return IM_OK when detached or already detached, IM_ERR_INVALID_PARAM for a
 *         NULL argument, IM_ERR_BUSY when the transport is prepared or running,
 *         or the error from im_audio_stream_transport_detach() otherwise.
 * @note The stream remains configured and keeps its PCM buffer attachment.
 */
error_code_t im_audio_dma_transport_detach(im_audio_dma_transport_t *transport);

#ifdef __cplusplus
}
#endif

#endif /* IM_AUDIO_DMA_TRANSPORT_H */
