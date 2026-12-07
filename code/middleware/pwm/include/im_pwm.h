/**
 * @file im_pwm.h
 * @brief Basic channel-oriented PWM middleware APIs.
 */
#ifndef IM_PWM_H
#define IM_PWM_H

#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** PWM P/N output channels. PWM0/PWM1 through PWM14/PWM15 are group pairs. */
typedef enum {
    IM_PWM_CHANNEL_PWM0 = 0U, /**< PWM output 0. */
    IM_PWM_CHANNEL_PWM1, /**< PWM output 1. */
    IM_PWM_CHANNEL_PWM2, /**< PWM output 2. */
    IM_PWM_CHANNEL_PWM3, /**< PWM output 3. */
    IM_PWM_CHANNEL_PWM4, /**< PWM output 4. */
    IM_PWM_CHANNEL_PWM5, /**< PWM output 5. */
    IM_PWM_CHANNEL_PWM6, /**< PWM output 6. */
    IM_PWM_CHANNEL_PWM7, /**< PWM output 7. */
    IM_PWM_CHANNEL_PWM8, /**< PWM output 8. */
    IM_PWM_CHANNEL_PWM9, /**< PWM output 9. */
    IM_PWM_CHANNEL_PWM10, /**< PWM output 10. */
    IM_PWM_CHANNEL_PWM11, /**< PWM output 11. */
    IM_PWM_CHANNEL_PWM12, /**< PWM output 12. */
    IM_PWM_CHANNEL_PWM13, /**< PWM output 13. */
    IM_PWM_CHANNEL_PWM14, /**< PWM output 14. */
    IM_PWM_CHANNEL_PWM15, /**< PWM output 15. */
    IM_PWM_CHANNEL_COUNT, /**< Number of PWM output channels. */
} im_pwm_channel_t;

/** PWM middleware initialization state. */
typedef enum {
    IM_PWM_STATE_RESET = 0U, /**< Middleware is uninitialized or deinitialized. */
    IM_PWM_STATE_READY = 1U, /**< Middleware is initialized and ready for use. */
} im_pwm_state_t;

/** Width of the PWM period counter register. */
#define IM_PWM_PERIOD_COUNT_BITS       16U
/** Largest period count accepted by the PWM hardware. */
#define IM_PWM_PERIOD_COUNT_MAX        ((1U << IM_PWM_PERIOD_COUNT_BITS) - 1)
/** Duty-cycle scale used by `im_pwm_channel_config_t.duty_percent`. */
#define IM_PWM_DUTY_PERCENT_MAX        100U
/** PWM module input clock programmed by im_pwm_init(), in hertz. */
#define IM_PWM_MODULE_CLOCK_HZ         200000000U

/** Complete configuration for one PWM P or N output channel. */
typedef struct {
    uint32_t frequency_hz; /**< Requested PWM frequency in hertz. */
    uint8_t duty_percent; /**< Selected channel duty, 0 through 100. */
} im_pwm_channel_config_t;

/**
 * @brief Initialize the PWM middleware.
 * @return IM_OK on success, IM_ERR_NOT_READY if the PWM clock is unavailable,
 *         or an error code from CPM or HAL.
 * @note This function opens the PWM CPM gate, programs the PWM module clock to
 *       IM_PWM_MODULE_CLOCK_HZ and reads the applied rate back.
 * @note Call only from task context; this function is not safe to call from
 *       an interrupt service routine. The middleware is not thread-safe;
 *       serialize calls from multiple tasks with an external mutex.
 */
error_code_t im_pwm_init(void);

/**
 * @brief Deinitialize the PWM middleware.
 * @return IM_OK on success, or an error code from HAL or CPM.
 * @note This function disables configured groups, triggers PWM soft reset,
 *       clears MID records, and closes the PWM module clock and CPM gate.
 *       Call im_pwm_init() again before configuring or enabling PWM.
 * @note Call only from task context; this function is not safe to call from
 *       an interrupt service routine. The middleware is not thread-safe;
 *       serialize calls from multiple tasks with an external mutex.
 */
error_code_t im_pwm_deinit(void);

/**
 * @brief Get the current PWM middleware initialization state.
 * @param state_out Pointer to store the current middleware state.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if @p state_out is NULL.
 * @note This function can be called before im_pwm_init() and after
 *       im_pwm_deinit(); in both cases it returns IM_PWM_STATE_RESET.
 * @note Call only from task context; this function is not safe to call from
 *       an interrupt service routine. The middleware is not thread-safe;
 *       serialize calls from multiple tasks with an external mutex.
 */
error_code_t im_pwm_state_get(im_pwm_state_t *state_out);

/**
 * @brief Configure one PWM P or N output channel.
 * @param channel One IM_PWM_CHANNEL_PWMx value.
 * @param config Channel configuration.
 * @return IM_OK on success, IM_ERR_NOT_READY if PWM is not initialized,
 *         IM_ERR_BUSY if the channel's group is enabled, or IM_ERR_INVALID_PARAM
 *         if a parameter is invalid.
 * @note P and N in the same group share one frequency.
 * @note Call only from task context; this function is not safe to call from
 *       an interrupt service routine. The middleware is not thread-safe;
 *       serialize calls from multiple tasks with an external mutex.
 */
error_code_t im_pwm_channel_configure(im_pwm_channel_t channel,
                                     const im_pwm_channel_config_t *config);

/**
 * @brief Read one configured PWM P or N output channel.
 * @param channel One IM_PWM_CHANNEL_PWMx value.
 * @param config_out Output configuration.
 * @return IM_OK on success, IM_ERR_NOT_READY if the channel's group is not
 *         configured, or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note Call only from task context; this function is not safe to call from
 *       an interrupt service routine. The middleware is not thread-safe;
 *       serialize calls from multiple tasks with an external mutex.
 */
error_code_t im_pwm_channel_get_config(im_pwm_channel_t channel,
                                       im_pwm_channel_config_t *config_out);

/**
 * @brief Update one configured PWM P or N output channel's frequency.
 * @param channel One IM_PWM_CHANNEL_PWMx value.
 * @param frequency_hz Requested PWM frequency in hertz.
 * @return IM_OK on success, IM_ERR_NOT_READY if the channel's group is not
 *         configured, IM_ERR_BUSY if the channel's group is enabled, or
 *         IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note The API takes one channel, but P and N in the same hardware group
 *       share one frequency; updating either channel also changes the paired
 *       channel's frequency.
 * @note Call only from task context; this function is not safe to call from
 *       an interrupt service routine. The middleware is not thread-safe;
 *       serialize calls from multiple tasks with an external mutex.
 */
error_code_t im_pwm_channel_frequency_update(im_pwm_channel_t channel,
                                             uint32_t frequency_hz);

/**
 * @brief Update one configured PWM P or N output channel's duty cycle.
 * @param channel One IM_PWM_CHANNEL_PWMx value.
 * @param duty_percent Selected channel duty, 0 through 100.
 * @return IM_OK on success, IM_ERR_NOT_READY if the channel's group is not
 *         configured, or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note Call only from task context; this function is not safe to call from
 *       an interrupt service routine. The middleware is not thread-safe;
 *       serialize calls from multiple tasks with an external mutex.
 */
error_code_t im_pwm_channel_duty_update(im_pwm_channel_t channel, uint8_t duty_percent);

/**
 * @brief Start the selected PWM channel's group.
 * @param channel One IM_PWM_CHANNEL_PWMx value.
 * @return IM_OK on success, IM_ERR_NOT_READY if the channel's group is not
 *         configured, or IM_ERR_INVALID_PARAM if the channel is invalid.
 * @note Call only from task context; this function is not safe to call from
 *       an interrupt service routine. The middleware is not thread-safe;
 *       serialize calls from multiple tasks with an external mutex.
 */
error_code_t im_pwm_channel_enable(im_pwm_channel_t channel);

/**
 * @brief Stop the selected PWM channel's group.
 * @param channel One IM_PWM_CHANNEL_PWMx value.
 * @return IM_OK on success, IM_ERR_NOT_READY if the channel's group is not
 *         configured, or IM_ERR_INVALID_PARAM if the channel is invalid.
 * @note Call only from task context; this function is not safe to call from
 *       an interrupt service routine. The middleware is not thread-safe;
 *       serialize calls from multiple tasks with an external mutex.
 */
error_code_t im_pwm_channel_disable(im_pwm_channel_t channel);

#ifdef __cplusplus
}
#endif

#endif /* IM_PWM_H */
