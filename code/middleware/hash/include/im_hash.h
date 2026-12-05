/**
 * @file im_hash.h
 * @brief Synchronous DMA/IRQ HASH middleware APIs for G32S10.
 *
 * The middleware exposes streaming begin/update/final APIs and a synchronous
 * one-shot digest API. Complete HASH blocks are transferred through the HASH
 * DMA path. The middleware waits for each MRD completion with an internal
 * thread_waiter_t, so the calling task blocks without CPU busy polling.
 *
 * This header intentionally provides no asynchronous start, wait, state-query,
 * or application callback API. HASH IRQ handling and HAL callbacks are internal
 * middleware implementation details.
 */
#ifndef IM_HASH_H
#define IM_HASH_H

#include "im_error.h"
#include "im_types.h"
#include "hal_hash.h"
#include "os/thread_waiter.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief HASH DMA source-address alignment required by this middleware. */
#define IM_HASH_DMA_BUFFER_ALIGN_BYTES       HAL_HASH_DMA_BUFFER_ALIGN_BYTES

/** @brief Maximum HASH algorithm block size, in bytes. */
#define IM_HASH_MAX_BLOCK_BYTES              HAL_HASH_MAX_BLOCK_BYTES

/** @brief HASH middleware device object forward declaration. */
typedef struct im_hash im_hash_t;

/**
 * @brief HASH middleware runtime state.
 * @note This type is exposed because im_hash_t uses caller-owned static storage.
 * The middleware intentionally provides no public state-query API.
 */
typedef enum {
    IM_HASH_STATE_RESET = 0, /**< Device is not initialized or was deinitialized. */
    IM_HASH_STATE_READY,     /**< Device can start one HASH message. */
    IM_HASH_STATE_ACTIVE,    /**< A streaming HASH message is active. */
    IM_HASH_STATE_WAITING,   /**< A complete block is in flight and the task is waiting. */
    IM_HASH_STATE_TIMEOUT,   /**< Timeout recovery is stopping the active operation. */
    IM_HASH_STATE_ERROR,     /**< Recovery failed; only im_hash_deinit() is allowed. */
} im_hash_state_t;

/**
 * @brief HASH middleware initialization configuration.
 *
 * The middleware supports only HAL_HASH_MODE_DMA. hal_config.mode must be
 * HAL_HASH_MODE_DMA; im_hash_init() rejects CPU mode. The selected algorithm
 * determines the required DMA transfer and staging-buffer block alignment:
 * 64 bytes for MD5/SHA1/SHA224/SHA256 and 128 bytes for SHA384/SHA512.
 */
typedef struct {
    /** HASH HAL configuration. instance, alg, and DMA mode are required. */
    hal_hash_config_t hal_config;
    /**
     * Caller-owned DMA staging buffer. The middleware copies each complete
     * HASH block or segment here before starting HASH DMA.
     *
     * It must be CPU accessible, device visible, aligned to
     * IM_HASH_DMA_BUFFER_ALIGN_BYTES, and remain valid from successful
     * im_hash_init() until im_hash_deinit() returns. The middleware never
     * allocates or frees this buffer.
     */
    uint8_t *dma_buffer;
    /**
     * Size of dma_buffer in bytes. It must be at least one selected algorithm
     * block and an integer multiple of that algorithm block size.
     */
    uint32_t dma_buffer_size;
    /** G32S10 HASH interrupt ID; it must be IRQ_HASH. */
    uint32_t irq_id;
    /** Optional IRQ registration name; NULL selects the middleware default name. */
    const char *irq_name;
} im_hash_config_t;

/**
 * @brief HASH middleware device object.
 * @warning Allocate one object per active HASH controller and do not modify its
 * fields directly. The object must be zero initialized before its first
 * im_hash_init() call. Reinitialize it only after im_hash_deinit().
 */
struct im_hash {
    /* Configuration snapshot. Read-only after successful im_hash_init(). */
    im_hash_config_t config;

    /* HAL session and middleware-owned IRQ/wait resources. */
    hal_hash_handle_t hal_handle;
    thread_waiter_t waiter;
    bool irq_registered;
    bool irq_enabled;
    bool in_use;

    /* State shared by the calling task and HASH IRQ callback path. */
    volatile im_hash_state_t state;
    volatile error_code_t completion_status;
    volatile bool message_active;

    /* Current message metadata owned by middleware. */
    uint64_t total_size_bytes;
    /* Effective per-DMA-segment timeout for the active message. */
    uint32_t active_timeout_ms;
    uint32_t block_size_bytes;
    uint32_t digest_size_bytes;
    uint32_t length_size_bytes;
    uint32_t tail_size_bytes;
    uint8_t tail[IM_HASH_MAX_BLOCK_BYTES];
    uint32_t digest_words[IM_HASH_MAX_BLOCK_BYTES / sizeof(uint32_t)];
};

/**
 * @brief Fill an HASH middleware configuration with default values.
 * @param config Configuration structure to initialize.
 * @note Passing NULL has no effect. Application code must set hal_config.instance,
 * hal_config.alg, hal_config.mode, dma_buffer, dma_buffer_size, and irq_id before
 * calling im_hash_init(). HASH DMA waiter timeout uses the middleware default
 * timeout unless overridden by im_hash_digest() or the active message settings.
 */
void im_hash_config_struct_init(im_hash_config_t *config);

/**
 * @brief Initialize one HASH middleware device.
 * @param dev Caller-owned HASH middleware object, zero initialized before first use.
 * @param config Initialization configuration copied into dev on success.
 * @return IM_OK on success, IM_ERR_BUSY when dev is already initialized,
 * otherwise an error code.
 *
 * This function initializes the HAL session, an internal thread waiter, and the
 * SoC HASH IRQ. It registers internal HAL completion callbacks that only wake
 * the waiting task; no application callback is registered or exposed.
 *
 * This API must not be called from IRQ context. Call im_hash_deinit() before
 * reinitializing dev.
 */
error_code_t im_hash_init(im_hash_t *dev, const im_hash_config_t *config);

/**
 * @brief Start one streaming HASH message.
 * @param dev Initialized HASH middleware device in READY state.
 * @return IM_OK on success, otherwise an error code.
 *
 * This API starts a new HASH hardware round and clears middleware tail and
 * original-message length state. It does not submit message data, add padding,
 * or produce a digest.
 */
error_code_t im_hash_begin(im_hash_t *dev);

/**
 * @brief Append original message bytes to the active streaming HASH message.
 * @param dev Initialized HASH middleware device with an active message.
 * @param data Original input bytes; it may be NULL only when length is zero.
 * @param length Number of original input bytes to append.
 * @return IM_OK on success, IM_ERR_TIMEOUT after recovered DMA timeout, or
 * another error code.
 *
 * Incomplete data is retained internally as tail data. For each complete
 * algorithm block or DMA staging segment, the middleware copies bytes to its
 * configured DMA buffer, performs cache maintenance and address conversion,
 * starts HASH DMA through HAL, then waits for MRD IRQ completion with its
 * internal thread waiter, using the middleware default timeout for each DMA
 * segment. This function is synchronous and must not be called from IRQ context.
 */
error_code_t im_hash_update(im_hash_t *dev,
                            const uint8_t *data,
                            size_t length);

/**
 * @brief Finish the active HASH message and write its digest.
 * @param dev Initialized HASH middleware device with an active message.
 * @param digest Output buffer for digest bytes.
 * @param digest_size Writable size of digest; it must equal the selected
 * algorithm digest size.
 * @return IM_OK when digest contains a valid result, IM_ERR_TIMEOUT after
 * recovered DMA timeout, or another error code.
 *
 * Each final DMA segment uses the middleware default timeout. The middleware
 * appends standard HASH padding and the original-message bit length, submits
 * one or two final DMA blocks, waits for MRD IRQ completion, reads the digest
 * through HAL, and returns dev to READY on successful or recovered-error
 * completion. No more update calls are allowed for this message. This function
 * is synchronous and must not be called from IRQ context.
 */
error_code_t im_hash_final(im_hash_t *dev,
                           uint8_t *digest,
                           size_t digest_size);

/**
 * @brief Compute a digest for one contiguous input buffer.
 * @param dev Initialized HASH middleware device in READY state.
 * @param data Original input bytes; it may be NULL only when length is zero.
 * @param length Number of original input bytes.
 * @param digest Output buffer for digest bytes.
 * @param digest_size Writable size of digest; it must equal the selected
 * algorithm digest size.
 * @param timeout_ms Per-DMA-segment timeout in milliseconds; zero uses the
 * middleware default timeout.
 * @return IM_OK when digest contains a valid result, IM_ERR_TIMEOUT after
 * recovered timeout, or another error code.
 *
 * This is a synchronous convenience wrapper for begin, update, and final. The
 * implementation uses IRQ plus an internal thread_waiter_t rather than normal
 * CPU busy polling. This API must not be called from IRQ context or concurrently
 * with another im_hash_* message operation for the same dev.
 */
error_code_t im_hash_digest(im_hash_t *dev,
                            const uint8_t *data,
                            size_t length,
                            uint8_t *digest,
                            size_t digest_size,
                            uint32_t timeout_ms);

/**
 * @brief Deinitialize a HASH middleware device and release owned resources.
 * @param dev HASH middleware device to deinitialize.
 * @return IM_OK on success, otherwise the first cleanup error encountered.
 *
 * An active message is stopped before the SoC HASH IRQ, HAL session, and waiter
 * are released. The caller-owned DMA staging buffer is not freed. On return,
 * dev is in RESET state and must be initialized again before reuse.
 */
error_code_t im_hash_deinit(im_hash_t *dev);

#ifdef __cplusplus
}
#endif

#endif /* IM_HASH_H */
