/**
 * @file im_dma.h
 * @brief DMA transfer middleware APIs for G32S10 devices.
 *
 * IM DMA owns the SDK PDMA interrupt registrations and manages logical DMA
 * requests. It does not configure a peripheral protocol, wait for a transfer,
 * or maintain caller data-buffer caches. Context storage is allocated by
 * im_dma_request(); descriptor storage is allocated on first start. Both are
 * released by im_dma_release().
 */
#ifndef IM_DMA_H
#define IM_DMA_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"
#include "hal_dma.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Maximum descriptor count supported by linked and cyclic transfers. */
#define IM_DMA_MAX_SEGMENT_COUNT 128U

/**
 * @brief Select PDMA autonomous transfer sizing (DCM.TSZ=7, DCM.RDIL=5).
 *
 * This hardware mode requires IM_DMA_BUS_WIDTH_32BIT and an 8-byte-aligned
 * transfer length. Transfer lengths remain expressed in bytes.
 */
#define IM_DMA_UNIT_SIZE_AUTO 0U

/** @brief Source and destination DMA bus width. */
typedef enum {
    IM_DMA_BUS_WIDTH_8BIT = 1,
    IM_DMA_BUS_WIDTH_16BIT = 2,
    IM_DMA_BUS_WIDTH_32BIT = 4,
} im_dma_bus_width_t;

/** @brief Observable state of one logical IM DMA request. */
typedef enum {
    IM_DMA_STATE_RELEASED,
    IM_DMA_STATE_READY,
    IM_DMA_STATE_BUSY,
    IM_DMA_STATE_ERROR,
} im_dma_state_t;

/** @brief Event type reported by the IM DMA middleware. */
typedef enum {
    IM_DMA_EVENT_NONE = 0,
    IM_DMA_EVENT_DESCRIPTOR_COMPLETE,
    IM_DMA_EVENT_TRANSFER_COMPLETE,
    IM_DMA_EVENT_ERROR,
} im_dma_event_t;

/**
 * @brief Snapshot of the most recent event delivered to an IM DMA callback.
 *
 * The structure is owned by the middleware API. HAL event types and HAL
 * callback state are intentionally not exposed to middleware users.
 */
typedef struct {
    im_dma_event_t type;
    uint32_t descriptor_index;
    uint32_t descriptor_advance;
} im_dma_event_info_t;

struct im_dma_context;

/**
 * @brief Caller-owned IM DMA handle.
 *
 * Initialize static or automatic storage to zero before its first
 * im_dma_request() call. The middleware allocates its private context during
 * im_dma_request() and releases it during im_dma_release(). Do not copy or
 * modify this object while requested.
 */
typedef struct {
    struct im_dma_context *private_context;
} im_dma_t;

/**
 * @brief DMA callback.
 * @param dma Requested DMA handle.
 * @param status IM_OK for an observed successful completion, otherwise the
 *        terminal hardware error.
 * @param user_data Context supplied to im_dma_request().
 * @note The callback runs in PDMA interrupt context and must not block.
 *       Do not call im_dma_request(), im_dma_start*(), or im_dma_release()
 *       from this callback because those APIs may allocate or free descriptor
 *       memory.
 *       Normal and linked transfers invoke it once at terminal completion.
 *       Cyclic transfers invoke it for each observed descriptor completion;
 *       descriptor IRQ pending is a bit, so callbacks are not a count
 *       guarantee.
 */
typedef void (*im_dma_callback_t)(im_dma_t *dma,
                                  error_code_t status,
                                  void *user_data);

/**
 * @brief Request one logical DMA service.
 *
 * IM DMA is the sole owner of the four PDMA SoC IRQ registrations. The first
 * request lazily initializes the shared subsystem and registers them; later
 * requests only acquire logical DMA services and reuse those registrations.
 * Users must not register PDMA IRQs directly.
 *
 * This function initializes the DMA HAL and acquires the four PDMA IRQ lines
 * on first use. IM DMA allocates a private context for the request; descriptor
 * storage is allocated lazily when a transfer is started. Either allocation
 * can return IM_ERR_NO_MEMORY.
 *
 * @param unit_size Bytes per transfer unit, or IM_DMA_UNIT_SIZE_AUTO.
 *        Autonomous sizing requires IM_DMA_BUS_WIDTH_32BIT and 8-byte-aligned
 *        transfer lengths.
 *
 * @return IM_OK on success, IM_ERR_ALREADY_EXISTS if @p dma is already
 *         requested, otherwise an error code.
 */
error_code_t im_dma_request(im_dma_t *dma,
                            hal_dma_request_t request,
                            im_dma_bus_width_t bus_width,
                            uint32_t unit_size,
                            im_dma_callback_t callback,
                            void *user_data);

/**
 * @brief Start one descriptor-backed asynchronous DMA transfer.
 * @return IM_ERR_NO_MEMORY when internal descriptor allocation fails.
 * @note This API may allocate descriptor storage and must not run in ISR
 *       context.
 */
error_code_t im_dma_start(im_dma_t *dma,
                          const void *source,
                          void *destination,
                          uint32_t length);

/**
 * @brief Start equal-size contiguous linked DMA segments.
 * @param segment_count Number of equal segments, from 1 through
 *        IM_DMA_MAX_SEGMENT_COUNT.
 * @return IM_ERR_NO_MEMORY when internal descriptor allocation fails.
 * @note This API may allocate descriptor storage and must not run in ISR
 *       context.
 */
error_code_t im_dma_start_linked(im_dma_t *dma,
                                 const void *source,
                                 void *destination,
                                 uint32_t length,
                                 uint32_t segment_count);

/**
 * @brief Start equal-size contiguous cyclic DMA segments.
 * @param segment_count Number of equal segments, from 1 through
 *        IM_DMA_MAX_SEGMENT_COUNT.
 * @return IM_ERR_NO_MEMORY when internal descriptor allocation fails.
 * @note This API may allocate descriptor storage and must not run in ISR
 *       context.
 */
error_code_t im_dma_start_cyclic(im_dma_t *dma,
                                 const void *source,
                                 void *destination,
                                 uint32_t length,
                                 uint32_t segment_count);

/**
 * @brief Stop an active DMA transfer immediately.
 *
 * Stop is synchronous and does not synthesize a completion callback. The
 * channel pending interrupt is cleared under a critical section before this
 * function returns, and the IRQ handler only dispatches callbacks for channels
 * with a pending bit set, so no callback for the stopped transfer is delivered
 * afterwards. A caller may therefore recycle the request, including the
 * @p user_data context passed to im_dma_request(), as soon as this call
 * returns.
 */
error_code_t im_dma_stop(im_dma_t *dma);

/**
 * @brief Read the event snapshot associated with the most recent DMA callback.
 *
 * This is intended for cyclic users that need descriptor progress such as
 * the CDOA-derived index and advance. It is safe to call from the DMA
 * callback.
 * @param dma Requested DMA handle.
 * @param event_out Output event snapshot. Must not be NULL.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for invalid arguments, or
 *         IM_ERR_NOT_READY when the request is not active/open.
 */
error_code_t im_dma_get_last_event(const im_dma_t *dma,
                                   im_dma_event_info_t *event_out);

/**
 * @brief Read the current or final DMA-visible source address.
 * @note The returned value is a DMA physical address. It is the final address
 *       after a completed or stopped transfer.
 */
error_code_t im_dma_read_src_addr(const im_dma_t *dma, uintptr_t *address);

/**
 * @brief Read the current or final DMA-visible destination address.
 * @note The returned value is a DMA physical address. It is the final address
 *       after a completed or stopped transfer.
 */
error_code_t im_dma_read_dst_addr(const im_dma_t *dma, uintptr_t *address);

/**
 * @brief Release an idle logical DMA request.
 * @return IM_ERR_BUSY while a transfer is active.
 * @note This API frees internal descriptor storage and must not run in ISR
 *       context.
 */
error_code_t im_dma_release(im_dma_t *dma);

/**
 * @brief Query the state of one DMA handle.
 *
 * A zero-initialized, released, or never-requested handle reports
 * IM_DMA_STATE_RELEASED.
 */
error_code_t im_dma_get_state(const im_dma_t *dma, im_dma_state_t *state);

#ifdef __cplusplus
}
#endif

#endif /* IM_DMA_H */
