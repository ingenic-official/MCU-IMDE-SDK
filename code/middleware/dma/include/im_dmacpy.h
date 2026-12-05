/**
 * @file im_dmacpy.h
 * @brief Blocking thread-safe DMA memory copy service for G32S10 devices.
 *
 * im_dmacpy builds a fixed pool of memory-to-memory IM DMA requests on top of
 * the IM DMA middleware. Callers share the pool and are blocked until the DMA
 * transfer completes, fails, or times out. Source and destination buffers
 * must be aligned to the runtime data-cache line size and the transfer length
 * must be a multiple of that size. Cache maintenance for caller data buffers
 * is performed by this service.
 */
#ifndef IM_DMACPY_H
#define IM_DMACPY_H

#include <stddef.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize the DMA memory copy service.
 *
 * Pre-requests CONFIG_MIDDLEWARE_DMACPY_CHANNEL_NUM logical
 * memory-to-memory DMA requests and prepares the shared channel pool. The
 * service remains usable when only some requests can be created; a warning is
 * logged in that case.
 *
 * @return IM_OK on success, IM_ERR_BUSY when no DMA request is available.
 * @note Call once before the first im_dmacpy*() call. Calling again while the
 *       service is initialized is a no-op.
 */
error_code_t im_dmacpy_init(void);

/**
 * @brief Copy memory with DMA, blocking until completion or timeout.
 *
 * @param dest Destination buffer, cache-line aligned.
 * @param src Source buffer, cache-line aligned.
 * @param len Transfer length in bytes, cache-line aligned and non-zero.
 * @param timeout_ms Wait timeout in milliseconds, or
 *        OS_TIMEOUT_NOT_LIMIT_MS for infinite wait.
 * @return @p dest on success, otherwise NULL.
 *
 * @note Blocks the calling thread. Must not be called from interrupt or any
 *       other context that cannot block.
 * @note @p timeout_ms bounds each of the three waits performed by this call:
 *       acquiring the channel-pool mutex, waiting for an idle channel, and
 *       waiting for the transfer to complete. The total blocking time can
 *       therefore reach approximately three times @p timeout_ms.
 */
void *im_dmacpy_timeout(void *dest,
                        const void *src,
                        size_t len,
                        uint32_t timeout_ms);

/**
 * @brief Copy memory with DMA, blocking until completion.
 *
 * Blocking equivalent of im_dmacpy_timeout() with an infinite timeout.
 *
 * @param dest Destination buffer, cache-line aligned.
 * @param src Source buffer, cache-line aligned.
 * @param len Transfer length in bytes, cache-line aligned and non-zero.
 * @return @p dest on success, otherwise NULL.
 *
 * @note Blocks the calling thread. Must not be called from interrupt or any
 *       other context that cannot block.
 */
void *im_dmacpy(void *dest, const void *src, size_t len);

/**
 * @brief Deinitialize the DMA memory copy service.
 *
 * Releases the pre-requested DMA requests. Performs no partial teardown: when
 * any transfer is active the service keeps all resources and IM_ERR_BUSY is
 * returned.
 *
 * The shared mutex and condition variable are intentionally retained so that a
 * thread already inside im_dmacpy_timeout() never touches a destroyed
 * synchronization object; the next im_dmacpy_init() call reuses them.
 *
 * @return IM_OK on success, IM_ERR_BUSY when a transfer is active.
 */
error_code_t im_dmacpy_deinit(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_DMACPY_H */
