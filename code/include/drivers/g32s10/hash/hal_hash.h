/**
 * @file hal_hash.h
 * @brief Hardware-session HAL APIs for the G32S10 HASH controller.
 *
 * HAL configures one HASH controller and submits complete hardware input
 * blocks. Message streaming, tail buffering, padding, DMA staging, cache
 * maintenance, address conversion, IRQ registration, task waiting, and timeout
 * policy belong to middleware.
 */
#ifndef HAL_HASH_H
#define HAL_HASH_H

#include "im_config.h"
#include "im_error.h"
#include "im_types.h"
#include "ll_hash.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HAL_HASH_DMA_BUFFER_ALIGN_BYTES  4U
#define HAL_HASH_DMA_BLOCK_BYTES         64U
#define HAL_HASH_MAX_BLOCK_BYTES         128U

#ifndef CONFIG_HASH_ENABLE_DEBUG_HELPERS
#define CONFIG_HASH_ENABLE_DEBUG_HELPERS  (0U)
#endif

typedef enum {
    HAL_HASH_MD5_DIGEST_SIZE = 16U,
    HAL_HASH_SHA1_DIGEST_SIZE = 20U,
    HAL_HASH_SHA224_DIGEST_SIZE = 28U,
    HAL_HASH_SHA256_DIGEST_SIZE = 32U,
    HAL_HASH_SHA384_DIGEST_SIZE = 48U,
    HAL_HASH_SHA512_DIGEST_SIZE = 64U,
} hal_hash_digest_size_t;

typedef enum {
    HAL_HASH_ALG_MD5 = 0,
    HAL_HASH_ALG_SHA1,
    HAL_HASH_ALG_SHA224,
    HAL_HASH_ALG_SHA256,
    HAL_HASH_ALG_SHA384,
    HAL_HASH_ALG_SHA512,
    HAL_HASH_ALG_COUNT,
} hal_hash_alg_t;

typedef enum {
    HAL_HASH_MODE_CPU = 0,
    HAL_HASH_MODE_DMA,
    HAL_HASH_MODE_COUNT,
} hal_hash_mode_t;

/** @brief Public HASH algorithm metadata used by HAL clients. */
typedef struct {
    uint32_t block_size_bytes;
    uint32_t digest_size_bytes;
    uint32_t length_size_bytes;
} hal_hash_alg_info_t;

/** @brief Query HASH algorithm block, digest, and padding-length sizes. */
bool hal_hash_alg_info_get(hal_hash_alg_t alg, hal_hash_alg_info_t *info);

/** @brief Controller configuration fixed for the lifetime of one HAL handle. */
typedef struct {
    hash_regs_t *instance;
    hal_hash_alg_t alg;
    hal_hash_mode_t mode;
    /* Fixed device-visible source address used by all DMA segments. */
    uintptr_t dma_source_phys_addr;
} hal_hash_config_t;

typedef enum {
    HAL_HASH_STATE_RESET = 0,
    HAL_HASH_STATE_READY,
    HAL_HASH_STATE_ACTIVE,
    HAL_HASH_STATE_WAITING,
    HAL_HASH_STATE_ERROR,
} hal_hash_state_t;

/**
 * @brief HASH input-completion events delivered by hal_hash_irq_handler().
 *
 * HASH has no independent hardware error-interrupt status bit. Configuration
 * and start failures return directly from HAL APIs; an IRQ-path anomaly is
 * reported to the callback for the current input path with a non-IM_OK status.
 */
typedef enum {
    HAL_HASH_CALLBACK_CPU_DONE = 0,
    HAL_HASH_CALLBACK_DMA_DONE,
    HAL_HASH_CALLBACK_COUNT,
} hal_hash_callback_type_t;

typedef struct hal_hash_handle hal_hash_handle_t;

/**
 * @brief HAL-to-middleware input-segment completion notification.
 * @note Called from the SoC HASH IRQ context. It must not block, start another
 * HASH segment, read a digest, generate padding, maintain cache, abort, or
 * invoke application callbacks.
 */
typedef void (*hal_hash_callback_t)(hal_hash_handle_t *handle,
                                    error_code_t status,
                                    void *user_data);

/**
 * @brief Caller-owned HASH HAL handle.
 * @warning Zero initialize before the first hal_hash_init(). HAL owns all
 * fields after initialization; callers must treat them as read-only.
 */
struct hal_hash_handle {
    hash_regs_t *instance;
    hal_hash_alg_t alg;
    hal_hash_mode_t mode;
    uint32_t block_size_bytes;
    uint32_t digest_size_bytes;
    error_code_t error_code;
    bool in_use;
    /** true when this session enabled the SC_HASH clock gate (deinit disables it). */
    bool clock_enabled;
    volatile hal_hash_state_t state;
    hal_hash_callback_t cpu_done_callback;
    hal_hash_callback_t dma_done_callback;
    void *user_data;
};

/**
 * @brief Initialize one caller-owned HASH controller handle.
 * @note In DMA mode, this also programs the fixed source address used by all
 * segments in this HAL session. It does not begin a hash round, register or
 * enable the SoC IRQ, allocate memory, or retain DMA buffers.
 */
error_code_t hal_hash_init(hal_hash_handle_t *handle,
                           const hal_hash_config_t *config);

/**
 * @brief Register one HAL IRQ bridge callback. NULL unregisters the callback.
 * @note This only stores a callback and does not enable SoC IRQ delivery.
 */
error_code_t hal_hash_callback_register(hal_hash_handle_t *handle,
                                        hal_hash_callback_type_t type,
                                        hal_hash_callback_t callback);

/** @brief Install middleware-owned context passed to registered callbacks. */
error_code_t hal_hash_user_data_set(hal_hash_handle_t *handle, void *user_data);

/**
 * @brief Start a new HASH round.
 * @note This initializes the controller chaining state. It does not submit
 * input, pad a message, or read a digest.
 */
error_code_t hal_hash_round_start(hal_hash_handle_t *handle);

/**
 * @brief Submit exactly one complete algorithm block through HSDI/ORD IRQ.
 * @param input_words CPU words in native memory order; word_count must equal
 * the selected algorithm block size divided by four.
 */
error_code_t hal_hash_cpu_block_start(hal_hash_handle_t *handle,
                                      const uint32_t *input_words,
                                      uint32_t word_count);

/**
 * @brief Submit one or more complete algorithm blocks through HASH DMA/MRD IRQ.
 * @param word_count Number of 32-bit words in this DMA segment.
 * @param dma_block_count Number of hardware 512-bit (64-byte) DMA blocks.
 * @note word_count and dma_block_count must describe the same byte count and
 * that byte count must be an integer multiple of the selected algorithm block.
 * Middleware owns staging, cache clean, and virtual-to-physical conversion.
 */
error_code_t hal_hash_dma_segment_start(hal_hash_handle_t *handle,
                                        uint32_t word_count,
                                        uint32_t dma_block_count);

/**
 * @brief Read digest words after middleware has submitted the final padded block.
 * @param output_words Destination for digest words in HSDO read order.
 * @param output_word_count Must equal the selected digest size divided by four.
 * @note On success, this function disables the HASH controller after reading
 *       the digest. Call hal_hash_round_start() before starting the next round.
 * @note Middleware owns conversion of these words to its public byte-array API.
 */
error_code_t hal_hash_digest_read(hal_hash_handle_t *handle,
                                  uint32_t *output_words,
                                  uint32_t output_word_count);

/**
 * @brief Confirm and clear local ORD/MRD IRQ state, then notify middleware.
 * @note This function does not submit another segment, read digest words,
 * generate padding, maintain cache, wait, abort, or call application callbacks.
 */
void hal_hash_irq_handler(hal_hash_handle_t *handle);

/**
 * @brief Stop the current hardware round and restore the handle to READY.
 * @note This API must not be called from IRQ context.
 */
error_code_t hal_hash_abort(hal_hash_handle_t *handle);

/**
 * @brief Deinitialize one caller-owned HASH HAL handle.
 * @param handle HASH HAL handle to deinitialize.
 * @return IM_OK on success, otherwise an error code.
 * @note This API releases HAL state only. It does not release the SoC IRQ;
 * middleware must stop IRQ delivery before deinitializing the HAL session.
 */
error_code_t hal_hash_deinit(hal_hash_handle_t *handle);

/**
 * @brief Dump readable HASH register values for debugging.
 * @param handle Initialized HASH HAL handle.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when debug helpers are disabled,
 * otherwise an error code.
 * @note Write-only and sensitive FIFO registers are reported as skipped.
 */
error_code_t hal_hash_regs_dump(const hal_hash_handle_t *handle);

#ifdef __cplusplus
}
#endif

#endif /* HAL_HASH_H */
