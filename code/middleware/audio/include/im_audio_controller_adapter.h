/**
 * @file im_audio_controller_adapter.h
 * @brief Common audio controller object used by middleware adapters.
 */
#ifndef IM_AUDIO_CONTROLLER_ADAPTER_H
#define IM_AUDIO_CONTROLLER_ADAPTER_H

#include "im_audio_dai_types.h"
#include "audio/audio_gain.h"
#include "im_error.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Middleware lifecycle state of one audio controller. */
typedef enum {
    IM_AUDIO_CONTROLLER_STATE_RESET = 0U,
    IM_AUDIO_CONTROLLER_STATE_READY,
    IM_AUDIO_CONTROLLER_STATE_ERROR,
} im_audio_controller_state_t;

/** @brief Sample service mode requested from an audio controller. */
typedef enum {
    IM_AUDIO_TRANSFER_POLLING = (1UL << 0U),
    IM_AUDIO_TRANSFER_INTERRUPT = (1UL << 1U),
    IM_AUDIO_TRANSFER_DMA = (1UL << 2U),
} im_audio_transfer_mode_t;

typedef struct im_audio_controller im_audio_controller_t;
typedef struct im_audio_controller_ops im_audio_controller_ops_t;
typedef struct im_audio_controller_capabilities im_audio_controller_capabilities_t;

/** @brief Controller-specific DMA endpoint description for a stream. */
typedef struct {
    /** MMIO FIFO data address consumed or produced by the DMA channel. */
    uintptr_t data_address;
    /** Platform DMA request identifier interpreted by the transport backend. */
    uint32_t request_id;
    /** Source/destination bus width in bytes. */
    uint32_t bus_width_bytes;
    /** Bytes transferred for one peripheral request service transaction. */
    uint32_t request_unit_bytes;
} im_audio_dma_endpoint_t;

/** @brief Static capabilities of one controller adapter. */
struct im_audio_controller_capabilities {
    /** Supported streams composed from im_audio_stream_t. */
    uint32_t stream_mask;
    /** Streams configured through the serial DAI operation. */
    uint32_t dai_stream_mask;
    /** Supported sample-service modes composed from im_audio_transfer_mode_t. */
    uint32_t transfer_mode_mask;
};

/** @brief Hardware operations implemented by a concrete controller adapter. */
struct im_audio_controller_ops {
    error_code_t (*init)(im_audio_controller_t *controller);
    error_code_t (*deinit)(im_audio_controller_t *controller);
    error_code_t (*configure_stream)(im_audio_controller_t *controller,
                                     im_audio_stream_t stream,
                                     const im_audio_stream_format_t *format);
    error_code_t (*configure_dai)(im_audio_controller_t *controller,
                                  im_audio_stream_t stream,
                                  const im_audio_dai_config_t *config);
    /** Forget one inactive stream configuration without resetting hardware. */
    error_code_t (*unconfigure_stream)(im_audio_controller_t *controller,
                                       im_audio_stream_t stream);
    error_code_t (*get_dma_endpoint)(im_audio_controller_t *controller,
                                     im_audio_stream_t stream,
                                     const im_audio_stream_format_t *format,
                                     uint32_t fifo_threshold,
                                     im_audio_dma_endpoint_t *endpoint_out);
    /** Configure the actual FIFO service threshold, when the controller has one. */
    error_code_t (*configure_fifo_threshold)(im_audio_controller_t *controller,
                                             im_audio_stream_t stream,
                                             uint32_t fifo_threshold);
    error_code_t (*start)(im_audio_controller_t *controller,
                          im_audio_stream_t stream,
                          im_audio_transfer_mode_t mode);
    error_code_t (*stop)(im_audio_controller_t *controller,
                         im_audio_stream_t stream);
    /**
     * @brief Finalize one stopped stream after its external transport stopped.
     * @note Optional. This is used for controller-local cleanup that must not
     *       race the DMA transport stop, such as PWMA DMA request shutdown.
     */
    error_code_t (*post_stop)(im_audio_controller_t *controller,
                              im_audio_stream_t stream);
    /** Query a controller-local gain path, when the endpoint has no codec. */
    error_code_t (*gain_capability_get)(const im_audio_controller_t *controller,
                                        im_audio_stream_t stream,
                                        im_audio_gain_domain_t domain,
                                        im_audio_gain_capability_t *capability_out);
    /** Set a controller-local gain path, when the endpoint has no codec. */
    error_code_t (*gain_set)(im_audio_controller_t *controller,
                             im_audio_stream_t stream,
                             im_audio_gain_domain_t domain,
                             im_audio_gain_unit_t unit,
                             int32_t gain_value);
};

/** @brief Caller-owned common object for one audio controller adapter. */
struct im_audio_controller {
    const char *name;
    const im_audio_controller_ops_t *ops;
    const im_audio_controller_capabilities_t *capabilities;
    void *driver_data;
    im_audio_controller_state_t state;
    uint32_t active_stream_mask;
};

/** Initialize a bound controller adapter and enter READY state. */
error_code_t im_audio_controller_init(im_audio_controller_t *controller);

/** Deinitialize an idle controller adapter and return it to RESET state. */
error_code_t im_audio_controller_deinit(im_audio_controller_t *controller);

/** Configure one inactive stream without a serial DAI. */
error_code_t im_audio_controller_stream_configure(im_audio_controller_t *controller,
                                                  im_audio_stream_t stream,
                                                  const im_audio_stream_format_t *format);

/** Configure one serial DAI stream while every controller stream is inactive. */
error_code_t im_audio_controller_dai_configure(im_audio_controller_t *controller,
                                               im_audio_stream_t stream,
                                               const im_audio_dai_config_t *config);

/**
 * @brief Invalidate one inactive stream configuration.
 * @note Register values may remain programmed; a later configure operation
 *       must overwrite every value required by the selected stream.
 */
error_code_t im_audio_controller_stream_unconfigure(im_audio_controller_t *controller,
                                                    im_audio_stream_t stream);

/** Start one configured stream using the selected sample-service mode. */
error_code_t im_audio_controller_stream_start(im_audio_controller_t *controller,
                                              im_audio_stream_t stream,
                                              im_audio_transfer_mode_t mode);

/** Stop one active stream immediately. */
error_code_t im_audio_controller_stream_stop(im_audio_controller_t *controller,
                                             im_audio_stream_t stream);

/**
 * @brief Finalize a stopped stream after its external transport stopped.
 * @note A controller without post-stop work returns IM_OK.
 */
error_code_t im_audio_controller_stream_post_stop(im_audio_controller_t *controller,
                                                  im_audio_stream_t stream);

/**
 * @brief Get the DMA endpoint for one inactive controller stream.
 * @note The request identifier is interpreted by the platform DMA transport;
 *       this common adapter layer does not include a DMA HAL header.
 */
error_code_t im_audio_controller_dma_endpoint_get(im_audio_controller_t *controller,
                                                  im_audio_stream_t stream,
                                                  const im_audio_stream_format_t *format,
                                                  uint32_t fifo_threshold,
                                                  im_audio_dma_endpoint_t *endpoint_out);

/**
 * @brief Configure one inactive controller FIFO service threshold.
 * @return IM_ERR_UNSUPPORTED when the controller has no programmable FIFO
 *         threshold, such as a controller-only endpoint with fixed service
 *         requests.
 */
error_code_t im_audio_controller_fifo_threshold_configure(im_audio_controller_t *controller,
                                                          im_audio_stream_t stream,
                                                          uint32_t fifo_threshold);

#ifdef __cplusplus
}
#endif

#endif /* IM_AUDIO_CONTROLLER_ADAPTER_H */
