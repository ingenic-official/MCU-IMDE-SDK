/**
 * @file hal_aes.h
 * @brief Phase-oriented HAL APIs for the G32S10 AES engine.
 *
 * The AES HAL owns one caller-provided hardware session and exposes CPU block,
 * DMA segment, and EFUSE read primitives. SoC IRQ registration, thread waiters,
 * cache maintenance, DMA staging buffers, virtual-to-physical address
 * conversion, whole-request cursors, padding, and application callbacks belong
 * to middleware or tests above this layer.
 */
#ifndef HAL_AES_H
#define HAL_AES_H

#include "im_cache.h"
#include "im_error.h"
#include "im_types.h"
#include "ll_aes.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief AES hardware block size in bytes. */
#define HAL_AES_BLOCK_SIZE_BYTES           AES_BLOCK_SIZE_BYTES

/** @brief AES DMA buffer alignment recommended for users of the DMA primitive. */
#define HAL_AES_DMA_BUFFER_ALIGN_BYTES     IM_CACHE_MAX_LINE_SIZE_BYTES

/** @brief Compatibility alias for older code using HAL_AES_BUFFER_ALIGN. */
#define HAL_AES_BUFFER_ALIGN               HAL_AES_DMA_BUFFER_ALIGN_BYTES

/** @brief Maximum supported software key size in bytes. */
#define HAL_AES_MAX_KEY_SIZE_BYTES         32U

/** @brief AES DMA block-count unit in bytes; ASBNUM is counted in AES blocks. */
#define HAL_AES_DMA_BLOCK_BYTES            HAL_AES_BLOCK_SIZE_BYTES

/** @brief Words in the segment register window: ASSA, ASSTC, ASDA, ASDTC, ASBNUM. */
#define HAL_AES_DMA_SEGMENT_WINDOW_WORDS   5U

/** @brief Bytes in the segment register window. */
#define HAL_AES_DMA_SEGMENT_WINDOW_BYTES \
    (HAL_AES_DMA_SEGMENT_WINDOW_WORDS * sizeof(uint32_t))

/**
 * @brief Segment register window handed to a DMA engine owned by the caller.
 */
typedef struct {
    /** Virtual address of ASSA, the first register of the window. */
    volatile uint32_t *address;
    /** Words to write, in register order: ASSA, ASSTC, ASDA, ASDTC, ASBNUM. */
    uint32_t words[HAL_AES_DMA_SEGMENT_WINDOW_WORDS];
} hal_aes_dma_segment_window_t;

/**
 * @brief AES DMA page-size selection.
 */
typedef enum {
    HAL_AES_PAGE_SIZE_DONT_CARE = AES_ASCR_PS_DONT_CARE, /**< Don't-care page size. */
    HAL_AES_PAGE_SIZE_1KB = AES_ASCR_PS_1KB,             /**< 1 KB page size. */
    HAL_AES_PAGE_SIZE_2KB = AES_ASCR_PS_2KB,             /**< 2 KB page size. */
    HAL_AES_PAGE_SIZE_4KB = AES_ASCR_PS_4KB,             /**< 4 KB page size. */
    HAL_AES_PAGE_SIZE_8KB = AES_ASCR_PS_8KB,             /**< 8 KB page size. */
    HAL_AES_PAGE_SIZE_16KB = AES_ASCR_PS_16KB,           /**< 16 KB page size. */
} hal_aes_page_size_t;

/**
 * @brief AES operation direction.
 */
typedef enum {
    HAL_AES_DIRECTION_ENCRYPT = 0, /**< Encrypt input into output. */
    HAL_AES_DIRECTION_DECRYPT,     /**< Decrypt input into output. */
} hal_aes_direction_t;

/**
 * @brief AES key length selection.
 */
typedef enum {
    HAL_AES_KEY_LENGTH_128 = AES_ASCR_KEYL_128, /**< AES-128 key. */
    HAL_AES_KEY_LENGTH_192 = AES_ASCR_KEYL_192, /**< AES-192 key. */
    HAL_AES_KEY_LENGTH_256 = AES_ASCR_KEYL_256, /**< AES-256 key. */
} hal_aes_key_length_t;

/**
 * @brief AES block mode selection.
 */
typedef enum {
    HAL_AES_MODE_ECB = AES_ASCR_MODE_ECB, /**< Electronic Codebook mode. */
    HAL_AES_MODE_CBC = AES_ASCR_MODE_CBC, /**< Cipher Block Chaining mode. */
    /** Counter mode. The G32S10 HAL rejects this mode as unsupported. */
    HAL_AES_MODE_CTR = 2,
} hal_aes_mode_t;

/**
 * @brief AES input/output data-path endian selection.
 */
typedef enum {
    HAL_AES_ENDIAN_BIG = AES_ENDIAN_BIG,       /**< Big-endian data path. */
    HAL_AES_ENDIAN_LITTLE = AES_ENDIAN_LITTLE, /**< Little-endian data path. */
} hal_aes_endian_t;

/**
 * @brief AES key source selection.
 */
typedef enum {
    HAL_AES_KEY_SOURCE_SOFTWARE = 0U, /**< Use a caller-provided software key. */
    HAL_AES_KEY_SOURCE_EFUSE,         /**< Use an EFUSE-loaded key through EKEY_USE. */
} hal_aes_key_source_t;

/**
 * @brief AES transfer path selection used by legacy driver-test examples.
 */
typedef enum {
    HAL_AES_TRANSFER_CPU = 0U, /**< CPU data path. */
    HAL_AES_TRANSFER_DMA,      /**< DMA data path. */
} hal_aes_transfer_t;

/**
 * @brief EFUSE user-key mode selection.
 */
typedef enum {
    HAL_AES_EFUSE_KEY_MODE_0 = AES_ASCR_EKEY_MODE_0, /**< EFUSE key mode 0. */
    HAL_AES_EFUSE_KEY_MODE_1 = AES_ASCR_EKEY_MODE_1, /**< EFUSE key mode 1. */
    HAL_AES_EFUSE_KEY_MODE_2 = AES_ASCR_EKEY_MODE_2, /**< EFUSE key mode 2. */
    HAL_AES_EFUSE_KEY_MODE_3 = AES_ASCR_EKEY_MODE_3, /**< EFUSE key mode 3. */
} hal_aes_efuse_key_mode_t;

/**
 * @brief AES HAL runtime state.
 * @note This type is exposed because hal_aes_handle_t uses caller-owned static
 * storage. The HAL provides no public polling state model for middleware tasks.
 */
typedef enum {
    HAL_AES_STATE_RESET = 0, /**< Handle is not initialized or was deinitialized. */
    HAL_AES_STATE_READY,     /**< Hardware session is initialized and idle. */
    HAL_AES_STATE_WAITING_CPU,    /**< CPU block is in flight; wait for AESD. */
    HAL_AES_STATE_WAITING_DMA,    /**< DMA segment is in flight; wait for DMAD. */
    HAL_AES_STATE_WAITING_EKEYRD, /**< EFUSE key read is in flight; wait for EKEY_RDD. */
    HAL_AES_STATE_WAITING_EIDRD,  /**< EFUSE ID read is in flight; wait for EID_RDD. */
    HAL_AES_STATE_ERROR,          /**< Hardware session needs task-context recovery. */
} hal_aes_state_t;

/**
 * @brief AES HAL callback selector.
 */
typedef enum {
    HAL_AES_CALLBACK_CPU_DONE = 0, /**< CPU block completed with ASSR.AESD. */
    HAL_AES_CALLBACK_DMA_DONE,     /**< DMA segment completed with ASSR.DMAD. */
    HAL_AES_CALLBACK_EKEYRD_DONE,  /**< EFUSE key read completed with ASSR.EKEY_RDD. */
    HAL_AES_CALLBACK_EIDRD_DONE,   /**< EFUSE ID read completed with ASSR.EID_RDD. */
    HAL_AES_CALLBACK_COUNT,        /**< Number of callback slots. */
} hal_aes_callback_type_t;

/** @brief Forward declaration for the AES HAL handle. */
typedef struct hal_aes_handle hal_aes_handle_t;

/**
 * @brief AES HAL callback type.
 * @param haes AES HAL handle that raised the callback.
 * @param status IM_OK for expected completion, otherwise an error code.
 * @param user_data Caller-provided context pointer.
 * @note Callback functions may run in AES IRQ context. They must not block,
 * sleep, wait on locks, or perform heavy logging.
 */
typedef void (*hal_aes_callback_t)(hal_aes_handle_t *haes,
                                   error_code_t status,
                                   void *user_data);

/**
 * @brief AES HAL initialization configuration.
 * @note Initialize this structure with hal_aes_config_struct_init() before
 * overriding fields. SoC IRQ registration and wait policy are not part of this
 * configuration; middleware or tests own them.
 */
typedef struct {
    /** AES register block base pointer, for example AES. */
    aes_regs_t *instance;
    /** DMA page-size field used by DMA primitives. */
    hal_aes_page_size_t page_size;
    /** Input data-path endian value. */
    hal_aes_endian_t input_endian;
    /** Output data-path endian value. */
    hal_aes_endian_t output_endian;

} hal_aes_config_t;

/** @brief Compatibility alias for the previous AES HAL initialization type. */
typedef hal_aes_config_t hal_aes_init_config_t;

/**
 * @brief One CPU-path AES block operation.
 * @note input is consumed before hal_aes_cpu_block_start() returns. output is
 * filled by hal_aes_cpu_result_read() after CPU_DONE. input, key, iv, and the
 * block structure itself do not need to remain valid after start returns.
 */
typedef struct {
    /** Encrypt or decrypt direction. */
    hal_aes_direction_t direction;
    /** ECB or CBC block mode. */
    hal_aes_mode_t mode;
    /** AES key length. */
    hal_aes_key_length_t key_length;
    /** Software key or EFUSE key selection. */
    hal_aes_key_source_t key_source;
    /** Key bytes. Required for HAL_AES_KEY_SOURCE_SOFTWARE, and for EFUSE
     *  AES-256 mode 0/1/2 (16 bytes); otherwise must be NULL. */
    const uint8_t *key;
    /** Key length in bytes. Must match the key source:
     *  - HAL_AES_KEY_SOURCE_SOFTWARE: 16, 24, or 32.
     *  - EFUSE AES-256 mode 0/1/2: exactly 16 (the register key).
     *  - EFUSE AES-128/192 and AES-256 mode 3: exactly 0. */
    size_t key_size_bytes;
    /** EFUSE key mode. Used only for HAL_AES_KEY_SOURCE_EFUSE. */
    hal_aes_efuse_key_mode_t efuse_key_mode;
    /** true to enable EFUSE chip-id fusion for this block. */
    bool id_fusion_enable;
    /** CBC IV, exactly one AES block. Required for CBC and ignored for ECB. */
    const uint8_t *iv;
    /** One AES block of input bytes. */
    const uint8_t *input;
} hal_aes_cpu_block_t;

/**
 * @brief One DMA-path AES segment operation.
 * @note src_phys_addr and dst_phys_addr must remain valid and device-visible
 * until DMA_DONE. key, iv, and the segment structure itself are consumed before
 * hal_aes_dma_segment_start() returns.
 */
typedef struct {
    /** Encrypt or decrypt direction. */
    hal_aes_direction_t direction;
    /** ECB or CBC block mode. */
    hal_aes_mode_t mode;
    /** AES key length. */
    hal_aes_key_length_t key_length;
    /** Software key or EFUSE key selection. */
    hal_aes_key_source_t key_source;
    /** Key bytes. Required for HAL_AES_KEY_SOURCE_SOFTWARE, and for EFUSE
     *  AES-256 mode 0/1/2 (16 bytes); otherwise must be NULL. */
    const uint8_t *key;
    /** Key length in bytes. Must match the key source:
     *  - HAL_AES_KEY_SOURCE_SOFTWARE: 16, 24, or 32.
     *  - EFUSE AES-256 mode 0/1/2: exactly 16 (the register key).
     *  - EFUSE AES-128/192 and AES-256 mode 3: exactly 0. */
    size_t key_size_bytes;
    /** EFUSE key mode. Used only for HAL_AES_KEY_SOURCE_EFUSE. */
    hal_aes_efuse_key_mode_t efuse_key_mode;
    /** true to enable EFUSE chip-id fusion for this segment. */
    bool id_fusion_enable;
    /** CBC IV, exactly one AES block. Required for CBC and ignored for ECB. */
    const uint8_t *iv;
    /** DMA source physical address. */
    uintptr_t src_phys_addr;
    /** DMA destination physical address. */
    uintptr_t dst_phys_addr;
    /** Transfer size in bytes; must be non-zero and 16-byte aligned. */
    uint32_t byte_count;
} hal_aes_dma_segment_t;

/**
 * @brief Store CTR parameters in a DMA segment.
 * @note G32S10 does not implement CTR; the mode check rejects it before use.
 */
static inline void hal_aes_dma_segment_set_ctr_params(
    hal_aes_dma_segment_t *segment,
    const uint8_t *nonce,
    uint32_t ctr_address)
{
    (void)segment;
    (void)nonce;
    (void)ctr_address;
}

/**
 * @brief EFUSE key or chip-id read request.
 * @note EKEY_RD and EID_RD are HAL validation primitives. Reset-read completion
 * is not interrupt driven; use hal_aes_efuse_reset_read_wait() to poll
 * ASSR.EKEY_RSTD in task context when reset-loaded EFUSE state is required.
 */
typedef struct {
    /** EFUSE key mode written to ASCR.EKEY_MODE. */
    hal_aes_efuse_key_mode_t efuse_key_mode;
    /** true to set ASCR.ID_FUSION while preparing EFUSE state. */
    bool id_fusion_enable;
    /** true to set ASCR.EKEY_USE while preparing EFUSE state. */
    bool use_efuse_key;
} hal_aes_efuse_request_t;

/**
 * @brief AES HAL handle.
 * @warning Allocate one object per active AES controller and do not modify its
 * fields directly. The object must be zero initialized before its first
 * hal_aes_init() call. Reinitialize it only after hal_aes_deinit().
 */
struct hal_aes_handle {
    /** AES register block base pointer. */
    aes_regs_t *instance;
    /** Initialization configuration copied at init time. */
    hal_aes_config_t config;
    /** Current HAL runtime state. */
    hal_aes_state_t state;
    /** Last HAL error code. */
    error_code_t error_code;
    /** Called after ASSR.AESD; upper layer may read ASDO in task context. */
    hal_aes_callback_t cpu_done_callback;
    /** Called after ASSR.DMAD; middleware may consume the DMA output buffer. */
    hal_aes_callback_t dma_done_callback;
    /** Called after ASSR.EKEY_RDD; HAL validation may continue EFUSE tests. */
    hal_aes_callback_t ekeyrd_done_callback;
    /** Called after ASSR.EID_RDD; HAL validation may continue EFUSE tests. */
    hal_aes_callback_t eidrd_done_callback;
    /** Caller-provided callback context. */
    void *user_data;
    /** true when hal_aes_init() completed and deinit has not run. */
    bool in_use;
    /** true when this session enabled the AES clock gate (deinit disables it). */
    bool clock_enabled;
    /** true after EKEY_CLR clears reset-loaded EFUSE state; EKEY_RSTD is no
     *  longer a valid ready check. */
    bool efuse_reset_state_cleared;
};

/**
 * @brief Fill an AES HAL configuration with default values.
 * @param config Configuration structure to initialize.
 * @note Passing NULL has no effect. Application code must set instance before
 * calling hal_aes_init().
 */
void hal_aes_config_struct_init(hal_aes_config_t *config);

/**
 * @brief Initialize one caller-owned AES HAL handle.
 * @param haes AES HAL handle, zero initialized before first use.
 * @param config Initialization configuration copied into haes on success.
 * @return IM_OK on success, IM_ERR_BUSY when haes is already initialized,
 * otherwise an error code.
 * @note This API owns the AES module clock: it enables the CPM AES clock gate
 * before the first register access, so the hardware defaults it applies are
 * effective, and hal_aes_deinit() releases that gate. It does not register or
 * enable the SoC AES IRQ.
 */
error_code_t hal_aes_init(hal_aes_handle_t *haes,
                          const hal_aes_config_t *config);

/**
 * @brief Register or unregister one AES HAL callback slot.
 * @param haes Initialized AES HAL handle.
 * @param type Callback slot to update.
 * @param callback Callback function pointer. Pass NULL to unregister.
 * @return IM_OK on success, otherwise an error code.
 * @note The HAL stores one user_data pointer for all callback slots; use
 * hal_aes_user_data_set() to set it.
 */
error_code_t hal_aes_callback_register(hal_aes_handle_t *haes,
                                       hal_aes_callback_type_t type,
                                       hal_aes_callback_t callback);

/**
 * @brief Set the user context pointer passed to AES HAL callbacks.
 * @param haes Initialized AES HAL handle.
 * @param user_data Caller-owned context pointer.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_aes_user_data_set(hal_aes_handle_t *haes,
                                   void *user_data);

/**
 * @brief Start one CPU-path AES block operation.
 * @param haes Initialized AES HAL handle in READY state.
 * @param block CPU block operation descriptor.
 * @return IM_OK on successful start, otherwise an error code.
 * @note Completion is reported by ASSR.AESD and the CPU_DONE callback from
 * hal_aes_irq_handler(). Read ASDO later with hal_aes_cpu_result_read().
 */
error_code_t hal_aes_cpu_block_start(hal_aes_handle_t *haes,
                                     const hal_aes_cpu_block_t *block);

/**
 * @brief Start one DMA-path AES segment operation.
 * @param haes Initialized AES HAL handle in READY state.
 * @param segment DMA segment operation descriptor.
 * @return IM_OK on successful start, otherwise an error code.
 * @note Completion is reported by ASSR.DMAD and the DMA_DONE callback from
 * hal_aes_irq_handler(). HAL does not copy DMA output or start the next segment.
 */
error_code_t hal_aes_dma_segment_start(hal_aes_handle_t *haes,
                                       const hal_aes_dma_segment_t *segment);

/**
 * @brief Arm one DMA-path AES segment and hand back its register window.
 *
 * Validates the segment, programs key, IV, direction and mode, and enables the
 * AES DMA engine; @p window then receives the address of ASSA together with the
 * ASSA/ASSTC/ASDA/ASDTC/ASBNUM words. The caller then either writes that window
 * with a DMA engine of its own (the manual's "PDMA updates every segment" path)
 * or writes it from the CPU with hal_aes_dma_segment_window_write(), and calls
 * hal_aes_dma_segment_kick(). Writing the words in register order keeps the
 * manual's "ADDR before TC" requirement.
 *
 * @param haes Initialized AES HAL handle in READY state.
 * @param segment DMA segment operation descriptor.
 * @param window Receives the window address and the words to write.
 * @return IM_OK on success, otherwise an error code.
 * @note Cache maintenance of @p window is the caller's responsibility. The AES
 *       block stays armed until hal_aes_dma_segment_kick() or hal_aes_abort().
 */
error_code_t hal_aes_dma_segment_prepare(hal_aes_handle_t *haes,
                                         const hal_aes_dma_segment_t *segment,
                                         hal_aes_dma_segment_window_t *window);

/**
 * @brief Write a prepared segment window into the AES registers from the CPU.
 *
 * CPU-side counterpart of the external-DMA path: stores @p window->words[] into
 * @p window->address[] (ASSA, ASSTC, ASDA, ASDTC, ASBNUM) in register order,
 * which keeps the manual's "ADDR before TC" requirement, and issues a write
 * barrier so the window reaches the AES registers before
 * hal_aes_dma_segment_kick() starts the engine.
 *
 * @param haes AES HAL handle armed by hal_aes_dma_segment_prepare().
 * @param window Window filled by hal_aes_dma_segment_prepare().
 * @return IM_OK on success, otherwise an error code.
 * @note Hal keeps register access and the platform barrier inside the driver
 *       layer; middleware only calls this helper.
 */
error_code_t hal_aes_dma_segment_window_write(
    hal_aes_handle_t *haes,
    const hal_aes_dma_segment_window_t *window);

/**
 * @brief Start one segment armed by hal_aes_dma_segment_prepare().
 * @param haes AES HAL handle armed by hal_aes_dma_segment_prepare().
 * @return IM_OK on successful start, otherwise an error code.
 * @note Completion is reported through ASSR.DMAD by hal_aes_irq_handler(), so
 *       the owner of IRQ_AES must call it (the middleware turns that into its
 *       thread-waiter wakeup).
 */
error_code_t hal_aes_dma_segment_kick(hal_aes_handle_t *haes);

/**
 * @brief Start an EFUSE user-key read operation.
 * @param haes Initialized AES HAL handle in READY state.
 * @param request EFUSE request descriptor.
 * @return IM_OK on successful start, otherwise an error code.
 * @note Completion is reported by ASSR.EKEY_RDD and the EKEYRD_DONE callback
 * from hal_aes_irq_handler().
 */
error_code_t hal_aes_efuse_key_read_start(hal_aes_handle_t *haes,
                                          const hal_aes_efuse_request_t *request);

/**
 * @brief Start an EFUSE chip-id read operation.
 * @param haes Initialized AES HAL handle in READY state.
 * @param request EFUSE request descriptor.
 * @return IM_OK on successful start, otherwise an error code.
 * @note Completion is reported by ASSR.EID_RDD and the EIDRD_DONE callback from
 * hal_aes_irq_handler().
 */
error_code_t hal_aes_efuse_id_read_start(hal_aes_handle_t *haes,
                                         const hal_aes_efuse_request_t *request);

/**
 * @brief Wait for reset-loaded EFUSE state to become ready.
 * @param haes Initialized AES HAL handle.
 * @param timeout_us Timeout in microseconds.
 * @return IM_OK when ASSR.EKEY_RSTD is set, IM_ERR_TIMEOUT on timeout,
 * otherwise an error code.
 * @note EKEY_RSTD has no interrupt. This API polls in task context and does not
 * use hal_aes_irq_handler(). After EKEY_CLR, EKEY_RSTD is cleared and this
 * reset-read path is no longer valid; use EKEY_RD/EID_RD primitives instead.
 */
error_code_t hal_aes_efuse_reset_read_wait(hal_aes_handle_t *haes,
                                           uint32_t timeout_us);

/**
 * @brief Clear loaded or fused EFUSE key/chip-id state.
 * @param haes Initialized AES HAL handle.
 * @return IM_OK on success, otherwise an error code.
 * @note EKEY_CLR is not an interrupt-driven operation and is not the start bit
 * for EKEY_RSTD. It clears already loaded or fused EFUSE key/chip-id state and
 * clears the reset-read done state, so later EFUSE use must be prepared through
 * EKEY_RD/EID_RD instead of ASSR.EKEY_RSTD polling.
 */
error_code_t hal_aes_efuse_state_clear(hal_aes_handle_t *haes);

/**
 * @brief Read one CPU-path AES result block from ASDO.
 * @param haes Initialized AES HAL handle after CPU_DONE.
 * @param output Output buffer for one AES block.
 * @param output_size Writable output size; must be at least HAL_AES_BLOCK_SIZE_BYTES.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_aes_cpu_result_read(hal_aes_handle_t *haes,
                                     uint8_t *output,
                                     size_t output_size);

/**
 * @brief Handle one local AES interrupt status snapshot.
 * @param haes Initialized AES HAL handle.
 * @note This function only confirms and clears local ASSR.AESD, ASSR.DMAD,
 * ASSR.EKEY_RDD, and ASSR.EID_RDD status, updates minimal HAL state, and calls
 * the registered HAL callback. It does not advance middleware work, copy output,
 * update CBC IV, abort hardware, wake thread waiters directly, or log heavily.
 */
void hal_aes_irq_handler(hal_aes_handle_t *haes);

/**
 * @brief Abort the current AES HAL operation and restore the handle to READY.
 * @param haes Initialized AES HAL handle.
 * @return IM_OK on success, otherwise an error code.
 * @note This API runs in task context. It disables local AES interrupt sources,
 * clears W1C pending bits AESD/DMAD/EKEY_RDD/EID_RDD, resets local hardware
 * state, and leaves ASSR.EKEY_RSTD untouched.
 */
error_code_t hal_aes_abort(hal_aes_handle_t *haes);

/**
 * @brief Deinitialize one caller-owned AES HAL handle.
 * @param haes AES HAL handle to deinitialize.
 * @return IM_OK on success, otherwise an error code.
 * @note This API also releases the CPM AES clock gate acquired by
 * hal_aes_init(). It does not release the SoC IRQ; middleware or validation
 * code must stop IRQ delivery before deinitializing the HAL session.
 */
error_code_t hal_aes_deinit(hal_aes_handle_t *haes);

/**
 * @brief Dump readable AES register values for debugging.
 * @param haes Initialized AES HAL handle.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when debug helpers are disabled,
 * otherwise an error code.
 * @note Write-only and sensitive registers such as ASKY, ASIV, and ASDI are
 * reported as skipped. ASDO is skipped because reading it can disturb CPU-output
 * diagnostics.
 */
error_code_t hal_aes_regs_dump(const hal_aes_handle_t *haes);

#ifdef __cplusplus
}
#endif

#endif /* HAL_AES_H */
