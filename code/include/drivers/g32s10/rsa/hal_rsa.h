/**
 * @file hal_rsa.h
 * @brief Phase-oriented HAL APIs for the G32S10 RSA controller.
 *
 * The HAL exposes raw modular exponentiation hardware phases only. Middleware
 * owns SoC IRQ registration, task lifetime, timeout policy, waiter handling,
 * and application-visible output buffers.
 */
#ifndef HAL_RSA_H
#define HAL_RSA_H

#include "im_config.h"
#include "im_error.h"
#include "im_types.h"
#include "rsa_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief RSA operand word width at the HAL API boundary. */
#define HAL_RSA_WORD_BITS   32U

/** @brief Minimum RSA modulus size supported by this HAL, in bits. */
#define HAL_RSA_MIN_N_BITS  96U

/** @brief Maximum RSA modulus size supported by this HAL, in bits. */
#define HAL_RSA_MAX_N_BITS  4096U

/** @brief Maximum RSA operand size supported by this HAL, in 32-bit words. */
#define HAL_RSA_MAX_WORDS   128U

/** @brief Default switch for optional RSA debug helper APIs. */
#ifndef CONFIG_RSA_ENABLE_DEBUG_HELPERS
#define CONFIG_RSA_ENABLE_DEBUG_HELPERS  (0U)
#endif

/**
 * @brief RSA HAL device configuration.
 */
typedef struct {
    /** RSA register block base pointer, currently RSA. */
    rsa_regs_t *instance;
} hal_rsa_config_t;

/**
 * @brief RSA input parameters for one raw modular-exponentiation operation.
 * @note All word arrays use most-significant word first order at the HAL API
 * boundary. HAL maps this order to the RSA controller FIFO sequence.
 * @note hal_rsa_configure_it() consumes these input arrays before it returns. It
 * does not retain input pointers or an application output pointer.
 */
typedef struct {
    /** Input message M words. Must not be NULL. */
    const uint32_t *message_words;
    /** Exponent E words. Must not be NULL. */
    const uint32_t *exponent_words;
    /** Modulus N words. Must not be NULL. */
    const uint32_t *modulus_words;
    /**
     * Modulus length in bits. Must be HAL_RSA_WORD_BITS aligned and within
     * HAL_RSA_MIN_N_BITS to HAL_RSA_MAX_N_BITS.
     */
    uint32_t n_bits;
    /** Number of valid words in message_words; 1 to HAL_RSA_MAX_WORDS. */
    uint32_t message_word_count;
    /** Number of valid words in exponent_words; 1 to HAL_RSA_MAX_WORDS. */
    uint32_t exponent_word_count;
    /** Number of valid words in modulus_words; exactly n_bits / HAL_RSA_WORD_BITS. */
    uint32_t modulus_word_count;
} hal_rsa_modexp_config_t;

/** @brief HAL runtime state for one RSA controller. */
typedef enum {
    HAL_RSA_STATE_RESET = 0, /**< Handle is not initialized. */
    HAL_RSA_STATE_READY,     /**< Controller can start a new operation. */
    HAL_RSA_STATE_BUSY,      /**< Modulus configuration or operation phase is active. */
    HAL_RSA_STATE_ERROR,     /**< A controller error requires abort or deinit before reuse. */
} hal_rsa_state_t;

/** @brief HAL phase of the active interrupt-driven RSA operation. */
typedef enum {
    HAL_RSA_PHASE_IDLE = 0, /**< No active operation. */
    HAL_RSA_PHASE_N_CONFIG, /**< M/E/N are loaded and hardware configures N. */
    HAL_RSA_PHASE_OPERATION, /**< Modular exponentiation is active. */
    HAL_RSA_PHASE_DONE, /**< Completion was reported and result may be read. */
} hal_rsa_phase_t;

/**
 * @brief Events delivered by hal_rsa_irq_handler().
 */
typedef enum {
    /** Modulus configuration completed; middleware may start the operation phase. */
    HAL_RSA_CALLBACK_N_CFG_DONE = 0,
    /** Modular exponentiation completed; middleware may read the result FIFO. */
    HAL_RSA_CALLBACK_COMPLETE,
    /** Controller reported an error; middleware must start error recovery. */
    HAL_RSA_CALLBACK_ERROR,
    /** Number of supported RSA callback types. */
    HAL_RSA_CALLBACK_COUNT,
} hal_rsa_callback_type_t;

/** @brief RSA HAL handle forward declaration. */
typedef struct hal_rsa_handle hal_rsa_handle_t;

/**
 * @brief HAL-to-middleware IRQ bridge callback.
 * @param handle RSA HAL handle that raised the event.
 * @param user_data Context installed with hal_rsa_user_data_set(). The
 * callback reads the current result or error from handle->error_code.
 * @note The callback executes in the caller's IRQ context. It must not block,
 * wait, call im_rsa_modexp(), or invoke application-level callbacks.
 */
typedef void (*hal_rsa_callback_t)(hal_rsa_handle_t *handle,
                                   void *user_data);

/**
 * @brief RSA HAL handle and controller-owned runtime state.
 * @warning HAL initializes and modifies all fields. Middleware and applications
 * must treat this object as read-only and obtain it only through hal_rsa_init().
 * @note The fields are public to match the SDK's static-handle driver pattern;
 * they replace the former private RSA context object.
 */
struct hal_rsa_handle {
    /** Controlled RSA register block. */
    rsa_regs_t *instance;
    /** Active modulus size in 32-bit words. Valid while state is BUSY or DONE. */
    uint32_t n_words;
    /** Result of the most recent HAL phase or hardware operation. */
    error_code_t error_code;
    /** True while this static handle is reserved by hal_rsa_init(). */
    bool in_use;
    /** True when this session enabled the RSA clock gate (deinit disables it). */
    bool clock_enabled;
    /** HAL controller state shared between task and IRQ contexts. */
    volatile hal_rsa_state_t state;
    /** Active operation phase shared between task and IRQ contexts. */
    volatile hal_rsa_phase_t phase;
    /** Called after N_CFG_DONE; middleware starts the operation phase. */
    hal_rsa_callback_t n_cfg_done_callback;
    /** Called after INT_DONE; middleware reads the result FIFO. */
    hal_rsa_callback_t complete_callback;
    /** Called after a local RSA error; middleware starts recovery. */
    hal_rsa_callback_t error_callback;
    /** Middleware-owned context passed to all registered callbacks. */
    void *user_data;
};

/**
 * @brief Initialize one caller-owned RSA HAL handle.
 * @param handle HAL handle storage to initialize. Must not be NULL and must be
 * zero initialized before its first call to this API.
 * @param config RSA HAL configuration. instance must be a supported controller.
 * @return IM_OK on success, IM_ERR_BUSY when handle is already initialized,
 * otherwise an error code.
 * @note This API initializes the handle fields but does not register or enable
 * the SoC RSA IRQ. The caller owns handle storage and must not modify HAL
 * runtime fields directly after initialization. Call hal_rsa_deinit() before
 * reinitializing a handle.
 */
error_code_t hal_rsa_init(hal_rsa_handle_t *handle,
                          const hal_rsa_config_t *config);

/**
 * @brief Register one middleware bridge callback for a HAL IRQ event.
 * @param handle Initialized RSA HAL handle.
 * @param type HAL event to register.
 * @param callback Callback to install; NULL unregisters the event callback.
 * @return IM_OK on success, otherwise an error code.
 * @note This API only stores a callback. It does not enable SoC IRQ delivery.
 */
error_code_t hal_rsa_callback_register(hal_rsa_handle_t *handle,
                                       hal_rsa_callback_type_t type,
                                       hal_rsa_callback_t callback);

/**
 * @brief Install the context passed to every HAL bridge callback.
 * @param handle Initialized RSA HAL handle.
 * @param user_data Middleware-owned context, normally im_rsa_t.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_rsa_user_data_set(hal_rsa_handle_t *handle, void *user_data);

/**
 * @brief Start the modulus-configuration phase of one raw modular exponentiation.
 * @param handle Initialized RSA HAL handle in READY state.
 * @param modexp Input message, exponent, modulus, and length parameters.
 * @return IM_OK after all input FIFO data has been consumed and N_CFG_DONE IRQ
 * is enabled; otherwise an error code.
 * @note Successful return does not mean modulus configuration or modular
 * exponentiation has completed. middleware must wait for
 * HAL_RSA_CALLBACK_N_CFG_DONE before calling hal_rsa_operation_start().
 * @note HAL does not retain modexp input pointers after this function returns.
 */
error_code_t hal_rsa_configure_it(hal_rsa_handle_t *handle,
                                  const hal_rsa_modexp_config_t *modexp);

/**
 * @brief Start the modular-exponentiation operation phase after N_CFG_DONE.
 * @param handle RSA HAL handle with a completed modulus-configuration phase.
 * @return IM_OK on success, otherwise an error code.
 * @note This API enables INT_DONE and ERROR local interrupts. Middleware must
 * call it from task context after HAL_RSA_CALLBACK_N_CFG_DONE has notified
 * the configuration waiter; it must not be called by the IRQ callback itself.
 */
error_code_t hal_rsa_operation_start(hal_rsa_handle_t *handle);

/**
 * @brief Read the completed result FIFO into a middleware-owned word buffer.
 * @param handle RSA HAL handle with a completed operation phase.
 * @param output_words Result destination in most-significant word first order.
 * @param output_word_count Available output words; it must be at least
 * n_bits / HAL_RSA_WORD_BITS for the active modulus.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when output_words is NULL or
 * output_word_count is smaller than the active modulus word count, otherwise
 * an error code.
 * @note This API validates output_word_count before reading the result FIFO.
 * On IM_ERR_INVALID_PARAM, output_words is not modified. This API must only
 * be called after HAL_RSA_CALLBACK_COMPLETE. It does not own, retain, or
 * translate application output buffers.
 */
error_code_t hal_rsa_result_read(hal_rsa_handle_t *handle,
                                 uint32_t *output_words,
                                 uint32_t output_word_count);

/**
 * @brief Confirm local RSA IRQ state and call the matching bridge callback.
 * @param handle RSA HAL handle associated with the dispatched SoC RSA IRQ.
 * @note This API only reads status, clears local W1C status, updates the
 * minimal HAL phase, and dispatches N_CFG_DONE, COMPLETE, or ERROR. It does
 * not start the operation, read the result FIFO, abort the task, or notify an
 * application callback.
 */
void hal_rsa_irq_handler(hal_rsa_handle_t *handle);

/**
 * @brief Abort and recover an active RSA HAL operation.
 * @param handle Initialized RSA HAL handle in BUSY or ERROR state.
 * @return IM_OK only when hardware recovery completed and HAL returned to
 * READY; otherwise an error code and HAL remains in ERROR state.
 * @note Before IM_OK is returned, this function stops the controller, disables
 * local RSA interrupts, clears N_CFG_DONE, INT_DONE, and error pending status,
 * and clears the HAL asynchronous phase. It must not be called from IRQ
 * context.
 */
error_code_t hal_rsa_abort(hal_rsa_handle_t *handle);

/**
 * @brief Dump readable RSA register values for debugging.
 * @param handle Initialized RSA HAL handle.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when debug helpers are disabled,
 * otherwise an error code.
 * @note Write-only and sensitive FIFO registers are reported as skipped.
 */
error_code_t hal_rsa_regs_dump(const hal_rsa_handle_t *handle);

/**
 * @brief Deinitialize one RSA HAL handle.
 * @param handle RSA HAL handle to deinitialize.
 * @return IM_OK on success, otherwise an error code.
 * @note This API releases HAL state only. It does not release the SoC IRQ;
 * middleware must stop IRQ delivery before deinitializing the HAL session.
 */
error_code_t hal_rsa_deinit(hal_rsa_handle_t *handle);

#ifdef __cplusplus
}
#endif

#endif /* HAL_RSA_H */
