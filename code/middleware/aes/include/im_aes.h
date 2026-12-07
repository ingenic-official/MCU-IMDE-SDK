/**
 * @file im_aes.h
 * @brief Synchronous DMA/IRQ AES middleware APIs.
 *
 * Provides ECB, CBC and CTR with software or EFUSE keys. Requests are split
 * into DMA segments, and completion is reported through the AES DMA_DONE IRQ.
 *
 * The middleware exposes one blocking AES crypt API for AES-ECB, AES-CBC and
 * AES-CTR with software keys or EFUSE keys. Complete requests are split into DMA
 * segments and each segment is completed through the AES DMA_DONE IRQ. The
 * segment's ASSA/ASSTC/ASDA/ASDTC/ASBNUM window is written by the CPU directly
 * by default, or by the IM DMA (PDMA) middleware when
 * MIDDLEWARE_AES_REG_WINDOW_PDMA is enabled; the AES DMA engine then reads the
 * caller buffers itself. The calling task waits on internal thread_waiter_t
 * objects, so these IRQ-driven implementation details are not exposed as an
 * asynchronous public API.
 *
 * Mode support is SoC-dependent and is validated by the selected HAL before
 * any AES register is modified. Unsupported requests return IM_ERR_UNSUPPORTED.
 */
#ifndef IM_AES_H
#define IM_AES_H

#include "hal_aes.h"
#include "im_config.h"
#include "im_error.h"
#include "im_types.h"
#include "os/thread_waiter.h"

#ifndef CONFIG_MIDDLEWARE_AES_REG_WINDOW_PDMA
#define CONFIG_MIDDLEWARE_AES_REG_WINDOW_PDMA 0
#endif

#if CONFIG_MIDDLEWARE_AES_REG_WINDOW_PDMA
#include "im_dma.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

/** @brief AES block size in bytes. */
#define IM_AES_BLOCK_SIZE_BYTES           HAL_AES_BLOCK_SIZE_BYTES

/** @brief AES IV size in bytes for CBC mode. */
#define IM_AES_IV_SIZE_BYTES              HAL_AES_BLOCK_SIZE_BYTES

/** @brief AES CTR nonce size in bytes (96 bit). */
#define IM_AES_CTR_NONCE_SIZE_BYTES       12U

/** @brief CTR counter-address alignment required by the hardware, in bytes. */
#define IM_AES_CTR_ADDR_ALIGN_BYTES       16U

/** @brief CTR counter-address advance per 128-bit block, in bytes. */
#define IM_AES_CTR_ADDR_STEP_BYTES        16U

/** @brief Maximum supported software-key size in bytes. */
#define IM_AES_MAX_KEY_SIZE_BYTES         32U

/** @brief AES DMA staging-buffer alignment required by this middleware. */
#define IM_AES_DMA_BUFFER_ALIGN_BYTES     HAL_AES_BUFFER_ALIGN

/** @brief Default DMA segment size used when callers do not override it. */
#define IM_AES_DEFAULT_DMA_BUFFER_SIZE    1024U

/** @brief AES middleware device object forward declaration. */
typedef struct im_aes im_aes_t;

/**
 * @brief AES operation direction.
 */
typedef enum {
    IM_AES_DIRECTION_ENCRYPT = 0, /**< Encrypt input into output. */
    IM_AES_DIRECTION_DECRYPT,     /**< Decrypt input into output. */
} im_aes_direction_t;

/**
 * @brief AES block mode exposed by the middleware.
 */
typedef enum {
    IM_AES_MODE_ECB = 0, /**< Electronic Codebook mode. */
    IM_AES_MODE_CBC,     /**< Cipher Block Chaining mode. */
    /** Counter mode; needs a nonce and a counter address. */
    IM_AES_MODE_CTR,
} im_aes_mode_t;

/**
 * @brief AES middleware runtime state.
 * @note This type is exposed because im_aes_t uses caller-owned static storage.
 * The middleware provides no public state-query API.
 */
typedef enum {
    IM_AES_STATE_RESET = 0, /**< Device is not initialized or was deinitialized. */
    IM_AES_STATE_READY,     /**< Device can accept one AES request. */
    IM_AES_STATE_WAITING,   /**< One DMA segment is in flight and the task is waiting. */
    IM_AES_STATE_TIMEOUT,   /**< Timeout recovery is stopping the active request. */
    IM_AES_STATE_ERROR,     /**< Recovery failed; only im_aes_deinit() is allowed. */
} im_aes_state_t;

/**
 * @brief AES middleware initialization configuration.
 *
 * The middleware supports only the DMA data path. Application code must provide
 * caller-owned DMA staging buffers; the middleware never allocates or frees DMA
 * workspace memory. timeout_ms is selected per request by im_aes_crypt(); a
 * zero request timeout uses the middleware default timeout.
 */
typedef struct {
    /** AES HAL initialization configuration, including endian and page-size policy. */
    hal_aes_init_config_t hal_config;
    /**
     * Caller-owned DMA input staging buffer.
     *
     * It must be CPU accessible, device visible, aligned to
     * IM_AES_DMA_BUFFER_ALIGN_BYTES, and remain valid from successful
     * im_aes_init() until im_aes_deinit() returns.
     */
    uint8_t *dma_input_buffer;
    /**
     * Caller-owned DMA output staging buffer.
     *
     * It must be CPU accessible, device visible, aligned to
     * IM_AES_DMA_BUFFER_ALIGN_BYTES, and remain valid from successful
     * im_aes_init() until im_aes_deinit() returns.
     */
    uint8_t *dma_output_buffer;
    /**
     * Size of each DMA staging buffer in bytes. It must be at least one AES
     * block and an integer multiple of IM_AES_BLOCK_SIZE_BYTES.
     */
    uint32_t dma_buffer_size;
    /** SoC AES interrupt ID; it must be IRQ_AES. */
    uint32_t irq_id;
    /** Optional IRQ registration name; NULL selects the middleware default name. */
    const char *irq_name;
} im_aes_config_t;

/**
 * @brief AES key source selection.
 */
typedef enum {
    IM_AES_KEY_SOURCE_SOFTWARE = 0, /**< Use a caller-provided software key. */
    IM_AES_KEY_SOURCE_EFUSE,        /**< Use an EFUSE-loaded key. */
} im_aes_key_source_t;

/**
 * @brief One segment of a scatter request.
 * @note The middleware programs the AES DMA directly on these buffers, so they
 * must be DMA visible, aligned to IM_AES_DMA_BUFFER_ALIGN_BYTES and already word
 * swapped for the AES DMA data path (hal_config.input_endian /
 * output_endian == HAL_AES_ENDIAN_BIG); the middleware only performs cache
 * maintenance, it does not reorder bytes.
 */
typedef struct {
    /** Segment plaintext or ciphertext input buffer. */
    const uint8_t *input;
    /** Segment output buffer. */
    uint8_t *output;
    /** Segment length in bytes; must be non-zero and 16-byte aligned. */
    size_t length_bytes;
} im_aes_segment_t;

/**
 * @brief One synchronous AES crypt request.
 *
 * input and output buffers must remain valid for the full duration of
 * im_aes_crypt(). output is valid only when im_aes_crypt() returns IM_OK.
 */
typedef struct {
    /** Plaintext or ciphertext input buffer. */
    const uint8_t *input;
    /** Output buffer for ciphertext or plaintext. */
    uint8_t *output;
    /** Input and output length in bytes; must be non-zero and 16-byte aligned. */
    size_t length_bytes;
    /** Encrypt or decrypt direction. */
    im_aes_direction_t direction;
    /** ECB, CBC, or CTR block mode. */
    im_aes_mode_t mode;
    /** Software key or EFUSE key selection. */
    im_aes_key_source_t key_source;
    /** Software key bytes. Used when key_source is IM_AES_KEY_SOURCE_SOFTWARE,
     *  and for EFUSE AES-256 mode 0/1/2 (the 16-byte register key). */
    const uint8_t *key;
    /** Key length in bytes. Must match the key source:
     *  - IM_AES_KEY_SOURCE_SOFTWARE: 16, 24, or 32.
     *  - EFUSE AES-256 mode 0/1/2: exactly 16 (the register key).
     *  - EFUSE AES-128/192 and AES-256 mode 3: exactly 0. */
    size_t key_size_bytes;
    /** EFUSE key mode. Used when key_source is IM_AES_KEY_SOURCE_EFUSE. */
    hal_aes_efuse_key_mode_t efuse_key_mode;
    /** true to enable EFUSE chip-id fusion for this request. */
    bool id_fusion_enable;
    /** CBC IV buffer, exactly 16 bytes. Required for CBC and ignored otherwise. */
    const uint8_t *iv;
    /**
     * CTR nonce, IM_AES_CTR_NONCE_SIZE_BYTES bytes. Required for
     * IM_AES_MODE_CTR and ignored otherwise.
     */
    const uint8_t *nonce;
    /**
     * CTR counter address of the request's first block,
     * IM_AES_CTR_ADDR_ALIGN_BYTES aligned. Required for IM_AES_MODE_CTR and
     * ignored otherwise.
     *
     * The middleware feeds the AES engine one counter base per DMA segment and
     * advances it by the bytes already processed, so a scatter request produces
     * the same keystream as one contiguous run. It is the counter-block address
     * (the image's address), not a buffer address.
     */
    uint32_t ctr_address;
    /**
     * Optional scatter segment list. When non-NULL it replaces input/output/
     * length_bytes: the middleware walks @p segments in order, programs the AES
     * DMA on each segment (no staging copy) and relays the CBC IV from segment
     * to segment. This is the path for a big file that is stored in
     * non-contiguous memory.
     */
    const im_aes_segment_t *segments;
    /** Number of entries in @p segments; must be non-zero when it is set. */
    uint32_t segment_count;
} im_aes_request_t;

/**
 * @brief AES middleware device object.
 * @warning Allocate one object per active AES controller and do not modify its
 * fields directly. The object must be zero initialized before its first
 * im_aes_init() call. Reinitialize it only after im_aes_deinit().
 */
struct im_aes {
    /* Configuration snapshot. Read-only after successful im_aes_init(). */
    im_aes_config_t config;

    /* HAL session and middleware-owned IRQ/wait resources. */
    hal_aes_handle_t hal_handle;
#if CONFIG_MIDDLEWARE_AES_REG_WINDOW_PDMA
    /* Logical DMA request that writes every segment's register window. */
    im_dma_t dma;
#endif
    thread_waiter_t dma_waiter;
    /* Window handed back by hal_aes_dma_segment_prepare(). */
    hal_aes_dma_segment_window_t dma_window;
    volatile error_code_t dma_status;
    thread_waiter_t waiter;
    bool irq_registered;
    bool irq_enabled;
    bool in_use;

    /* State shared by the calling task and AES IRQ callback path. */
    volatile im_aes_state_t state;
    volatile error_code_t completion_status;
    volatile bool request_active;

    /* Active request cursor owned by middleware. */
    const uint8_t *input;
    uint8_t *output;
    size_t total_bytes;
    size_t offset_bytes;
    /* Active scatter request cursor; NULL for the contiguous request form. */
    const im_aes_segment_t *segments;
    uint32_t segment_count;
    uint32_t segment_index;

    /* Active request parameters copied before starting hardware work. */
    im_aes_direction_t direction;
    im_aes_mode_t mode;
    im_aes_key_source_t key_source;
    uint8_t key[IM_AES_MAX_KEY_SIZE_BYTES];
    size_t key_size_bytes;
    bool efuse_reg_key_enable;
    hal_aes_efuse_key_mode_t efuse_key_mode;
    bool id_fusion_enable;
    uint8_t working_iv[IM_AES_IV_SIZE_BYTES];
    /* Active CTR nonce; points into the request and is NULL outside CTR. */
    const uint8_t *ctr_nonce;
    /* Counter address of the next unprocessed block; CTR only. */
    uint32_t working_ctr_address;

    /* Effective per-DMA-segment timeout for the active request. */
    uint32_t active_timeout_ms;
};

/**
 * @brief Fill an AES middleware configuration with default values.
 * @param config Configuration structure to initialize.
 * @note Passing NULL has no effect. Application code must set the DMA staging
 * buffers, dma_buffer_size, and irq_id before calling im_aes_init(). The
 * middleware default timeout is used by im_aes_crypt() when its timeout_ms
 * argument is zero.
 */
void im_aes_config_struct_init(im_aes_config_t *config);

/**
 * @brief Initialize one AES middleware device.
 * @param dev Caller-owned AES middleware object, zero initialized before first use.
 * @param config Initialization configuration copied into dev on success.
 * @return IM_OK on success, IM_ERR_BUSY when dev is already initialized,
 * otherwise an error code.
 * @note This function initializes the HAL session, an internal thread waiter,
 * and the SoC AES IRQ. It registers internal HAL completion callbacks that only
 * wake the waiting task; no application callback is registered or exposed.
 * @note This API must not be called from IRQ context. Call im_aes_deinit()
 * before reinitializing dev.
 */
error_code_t im_aes_init(im_aes_t *dev, const im_aes_config_t *config);

/**
 * @brief Encrypt or decrypt one block-aligned AES request synchronously.
 * @param dev Initialized AES middleware device in READY state.
 * @param request AES input, output, key source, key material, IV, direction,
 * and mode.
 * @param timeout_ms Per-DMA-segment timeout in milliseconds; zero uses the
 * middleware default timeout.
 * @return IM_OK when output contains the complete result, IM_ERR_TIMEOUT after
 * recovered timeout, or another error code.
 * @note length_bytes must be non-zero and a multiple of
 * IM_AES_BLOCK_SIZE_BYTES. The middleware does not perform PKCS#7 padding,
 * zero padding, unpadding, or protocol framing.
 * @note key_source selects caller-provided software key material or EFUSE key
 * usage. Software-key mode requires key != NULL and key_size_bytes to be 16,
 * 24, or 32. EFUSE-key mode uses efuse_key_mode: for AES-128/192 and AES-256
 * mode 3, key == NULL and key_size_bytes == 0 (pure EKEY); for AES-256 mode
 * 0/1/2, key != NULL with key_size_bytes == 16 selects the EKEY+register-key
 * modes.
 * @note CBC mode copies request->iv into an internal working IV and never
 * modifies the caller-owned IV buffer. ECB mode ignores request->iv.
 * @note The implementation starts IRQ-driven DMA segments and waits on an
 * internal thread_waiter_t. It does not expose start, wait, callback, state, or
 * last-status APIs to the application.
 * @note This function must not be called from IRQ context or concurrently with
 * im_aes_crypt() or im_aes_deinit() for the same dev.
 */
error_code_t im_aes_crypt(im_aes_t *dev,
                          const im_aes_request_t *request,
                          uint32_t timeout_ms);

/**
 * @brief Deinitialize an AES middleware device and release owned resources.
 * @param dev AES middleware device to deinitialize.
 * @return IM_OK on success, otherwise the first cleanup error encountered.
 * @note An active request is aborted before the SoC AES IRQ, HAL session, and
 * waiter are released. Caller-owned DMA staging buffers are not freed. On
 * return, dev is in RESET state and must be initialized again before reuse.
 */
error_code_t im_aes_deinit(im_aes_t *dev);

#ifdef __cplusplus
}
#endif

#endif /* IM_AES_H */
