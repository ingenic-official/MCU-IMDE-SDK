/**
 * @file im_rsa.h
 * @brief Synchronous raw modular-exponentiation middleware APIs for G32S10.
 *
 * The middleware exposes one blocking raw RSA primitive, P = M^E mod N. It
 * uses the RSA IRQ and an internal thread_waiter_t to avoid CPU busy waiting;
 * this IRQ-driven implementation detail is not an asynchronous public API.
 */
#ifndef IM_RSA_H
#define IM_RSA_H

#include "im_types.h"
#include "hal_rsa.h"
#include "im_error.h"
#include "os/thread_waiter.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Default name used when im_rsa_config_t::irq_name is NULL. */
#ifndef IM_RSA_DEFAULT_IRQ_NAME
#define IM_RSA_DEFAULT_IRQ_NAME      "im_rsa"
#endif

/** @brief Maximum byte length of one supported RSA modulus. */
#define IM_RSA_MAX_MODULUS_BYTES     (HAL_RSA_MAX_N_BITS / 8U)

/** @brief RSA middleware device object forward declaration. */
typedef struct im_rsa im_rsa_t;

/**
 * @brief RSA middleware runtime state.
 * @note This type supports the statically allocated device object. The
 * middleware intentionally provides no public state-query API.
 */
typedef enum {
    IM_RSA_STATE_RESET = 0, /**< Device is not initialized or has been deinitialized. */
    IM_RSA_STATE_READY,     /**< Device can accept one modular-exponentiation request. */
    IM_RSA_STATE_BUSY,      /**< A request is active and is waiting for an IRQ event. */
    IM_RSA_STATE_TIMEOUT,   /**< Timeout recovery is aborting the active request. */
    IM_RSA_STATE_ERROR,     /**< Recovery failed; abort or im_rsa_deinit() is required. */
} im_rsa_state_t;

/**
 * @brief RSA public key material used by one raw modular-exponentiation request.
 * @note modulus and exponent use unsigned big-endian byte order. This type does
 * not imply RSA encryption, decryption, signing, or verification semantics.
 */
typedef struct {
    /** Modulus N in unsigned big-endian byte order. */
    const uint8_t *modulus;
    /** Number of valid bytes in modulus; must equal modulus_bits / 8. */
    size_t modulus_size;
    /** Modulus width in bits; 96 to 4096 and a multiple of 32. */
    uint32_t modulus_bits;
    /** Exponent E in unsigned big-endian byte order. */
    const uint8_t *exponent;
    /** Number of valid bytes in exponent; 1 to modulus_size. */
    size_t exponent_size;
} im_rsa_key_t;

/**
 * @brief One synchronous raw modular-exponentiation request.
 * @note input and output use unsigned big-endian byte order. input can be
 * shorter than the modulus and is left-padded with zeroes by the middleware.
 */
typedef struct {
    /** Key containing modulus N and exponent E. */
    const im_rsa_key_t *key;
    /** Input message M in unsigned big-endian byte order. */
    const uint8_t *input;
    /** Number of valid input bytes; zero to key->modulus_size. */
    size_t input_size;
    /** Result buffer P in unsigned big-endian byte order. */
    uint8_t *output;
    /** Number of writable bytes in output; at least key->modulus_size. */
    size_t output_size;
} im_rsa_modexp_request_t;

/**
 * @brief RSA middleware initialization configuration.
 * @note Initialize this structure with im_rsa_config_struct_init() before
 * overriding fields. Timeout is selected per request by im_rsa_modexp(); a zero
 * request timeout uses the modulus-bit-length-based automatic policy. Modulus,
 * exponent, input, and output are per-request data and must not be stored in
 * this configuration.
 */
typedef struct {
    /** RSA HAL configuration, including the RSA register-block instance. */
    hal_rsa_config_t hal_config;
    /** G32S10 RSA interrupt ID; it must be IRQ_RSA. */
    uint32_t irq_id;
    /** Optional IRQ registration name; NULL selects IM_RSA_DEFAULT_IRQ_NAME. */
    const char *irq_name;
} im_rsa_config_t;

/**
 * @brief RSA middleware device object.
 * @warning Allocate one object per active RSA controller and do not modify its
 * fields directly. Fields are visible only because the middleware uses static
 * caller-owned storage rather than dynamic allocation.
 */
struct im_rsa {
    /* Configuration snapshot. Read-only after successful im_rsa_init(). */
    im_rsa_config_t config;

    /* HAL session and middleware-owned IRQ/wait resources. */
    hal_rsa_handle_t hal_handle;
    thread_waiter_t ncfg_waiter;
    thread_waiter_t waiter;
    bool irq_registered;
    bool irq_enabled;

    /* Active request state. Accessed by thread and RSA IRQ callback paths. */
    volatile im_rsa_state_t state;
    volatile error_code_t final_status;
    volatile bool task_active;
    volatile bool waiter_woken;
    uint8_t *output;
    size_t output_size;
    uint32_t modulus_bits;
    uint32_t modulus_word_count;

    /* Big-endian byte data converted for the HAL word-oriented boundary. */
    uint32_t message_words[HAL_RSA_MAX_WORDS];
    uint32_t exponent_words[HAL_RSA_MAX_WORDS];
    uint32_t modulus_words[HAL_RSA_MAX_WORDS];
    uint32_t result_words[HAL_RSA_MAX_WORDS];
};

/**
 * @brief Fill an RSA middleware configuration with default values.
 * @param config Configuration structure to initialize.
 * @note Passing NULL has no effect. Application code must set
 * hal_config.instance and irq_id before calling im_rsa_init().
 */
void im_rsa_config_struct_init(im_rsa_config_t *config);

/**
 * @brief Initialize one RSA middleware device.
 * @param dev Caller-owned RSA middleware device object. It must be zero
 * initialized before its first call to this API.
 * @param config Initialization configuration copied into dev on success.
 * @return IM_OK on success, IM_ERR_BUSY when dev is already initialized,
 * otherwise an error code.
 * @note This function initializes the HAL session and waiter, registers HAL
 * callbacks, and registers and enables the SoC RSA IRQ. Call im_rsa_deinit()
 * before reinitializing dev. This API must not be called from IRQ context.
 */
error_code_t im_rsa_init(im_rsa_t *dev, const im_rsa_config_t *config);

/**
 * @brief Calculate one raw modular exponentiation, P = M^E mod N.
 * @param dev Initialized RSA middleware device in READY state.
 * @param request Modulus, exponent, input message, and result buffer.
 * @param timeout_ms Maximum wait time in milliseconds; zero selects the
 * modulus-bit-length-based automatic timeout.
 * @return IM_OK when output contains the result, IM_ERR_TIMEOUT after a
 * recovered timeout, or another error code.
 * @note The implementation starts the IRQ-driven HAL operation and waits on an
 * internal thread_waiter_t. It does not expose start, wait, callback, state, or
 * last-status APIs to the application.
 * @note N, E, M, and P are unsigned big-endian byte arrays. N must be odd, E
 * must be non-zero, and M must be less than N. output is valid only on IM_OK.
 * @note This function must not be called from IRQ context or concurrently with
 * im_rsa_modexp() or im_rsa_deinit() for the same dev.
 */
error_code_t im_rsa_modexp(im_rsa_t *dev,
                           const im_rsa_modexp_request_t *request,
                           uint32_t timeout_ms);

/**
 * @brief Deinitialize an RSA middleware device and release owned resources.
 * @param dev RSA middleware device to deinitialize.
 * @return IM_OK on success, otherwise the first cleanup error encountered.
 * @note An active request is aborted before the SoC IRQ and HAL session are
 * released. On return, dev is in RESET state and must be initialized again
 * before another modular-exponentiation request.
 */
error_code_t im_rsa_deinit(im_rsa_t *dev);

#ifdef __cplusplus
}
#endif

#endif /* IM_RSA_H */
