/**
 * @file im_audio_transport.h
 * @brief Neutral transport resource types shared by BSP, adapters, and middleware.
 */
#ifndef IM_AUDIO_TRANSPORT_H
#define IM_AUDIO_TRANSPORT_H

#include "im_audio_controller_adapter.h"
#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct im_audio_stream_handle im_audio_stream_handle_t;

/** @brief Attach/detach operations supplied by one transport resource. */
typedef struct {
    error_code_t (*attach)(void *context,
                           im_audio_stream_handle_t *stream);
    error_code_t (*detach)(void *context);
} im_audio_stream_transport_provider_ops_t;

/** @brief Persistent transport resource description for one stream direction. */
typedef struct {
    const im_audio_stream_transport_provider_ops_t *ops;
    void *context;
    im_audio_transfer_mode_t transfer_mode;
} im_audio_stream_transport_t;

#ifdef __cplusplus
}
#endif

#endif /* IM_AUDIO_TRANSPORT_H */
