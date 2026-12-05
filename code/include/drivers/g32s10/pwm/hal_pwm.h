/**
 * @file hal_pwm.h
 * @brief HAL APIs for G32S10 PWM control.
 */
#ifndef HAL_PWM_H
#define HAL_PWM_H

#include <stdbool.h>

#include "im_error.h"
#include "im_config.h"
#include "ll_pwm.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a PWM instance pointer is supported.
 * @param INSTANCE PWM register block pointer.
 */
#define IS_PWM_ALL_INSTANCE(INSTANCE)          ll_pwm_is_instance(INSTANCE)

/** @brief Number of PWM groups exposed by this HAL. */
#define HAL_PWM_GROUP_COUNT                    (8U)
/** @brief Number of PWM main IRQ callback types. */
#define HAL_PWM_IRQ_TYPE_COUNT                 (4U)
/** @brief Center-aligned default dead-time used by HAL helpers. */
#define HAL_PWM_CENTER_ALIGNED_DEAD_TIME       (1U)
/** @brief Minimum update IRQ period count exposed by HAL. */
#define HAL_PWM_UPDATE_IRQ_COUNT_MIN           (1U)
/** @brief Maximum update IRQ period count exposed by HAL. */
#define HAL_PWM_UPDATE_IRQ_COUNT_MAX           (0x20000U)

/** @brief Default switch for optional PWM debug helper APIs. */
#ifndef CONFIG_PWM_ENABLE_DEBUG_HELPERS
#define CONFIG_PWM_ENABLE_DEBUG_HELPERS        (0U)
#endif

/**
 * @brief PWM group selector.
 */
typedef enum {
    HAL_PWM_GROUP_NONE = 0U,           /**< No PWM group. */
    HAL_PWM_GROUP_0 = (1UL << 0U),     /**< PWM group 0. */
    HAL_PWM_GROUP_1 = (1UL << 1U),     /**< PWM group 1. */
    HAL_PWM_GROUP_2 = (1UL << 2U),     /**< PWM group 2. */
    HAL_PWM_GROUP_3 = (1UL << 3U),     /**< PWM group 3. */
    HAL_PWM_GROUP_4 = (1UL << 4U),     /**< PWM group 4. */
    HAL_PWM_GROUP_5 = (1UL << 5U),     /**< PWM group 5. */
    HAL_PWM_GROUP_6 = (1UL << 6U),     /**< PWM group 6. */
    HAL_PWM_GROUP_7 = (1UL << 7U),     /**< PWM group 7. */
    HAL_PWM_GROUP_ALL = 0xFFUL,        /**< All PWM groups. */
} hal_pwm_group_t;

/**
 * @brief PWM HAL handle lifecycle state.
 * @note Group working state is reported by the group-level status APIs and is
 *       intentionally not represented in the handle state.
 */
typedef enum {
    HAL_PWM_STATE_RESET = 0U, /**< PWM handle is not registered or was reset. */
    HAL_PWM_STATE_READY = 1U, /**< PWM handle is registered and ready for use. */
} hal_pwm_state_t;

/**
 * @brief PWM clock divider selector.
 */
typedef enum {
    HAL_PWM_CLK_DIV_1 = 0U,   /**< Divide source clock by 1. */
    HAL_PWM_CLK_DIV_2 = 1U,   /**< Divide source clock by 2. */
    HAL_PWM_CLK_DIV_4 = 2U,   /**< Divide source clock by 4. */
    HAL_PWM_CLK_DIV_8 = 3U,   /**< Divide source clock by 8. */
    HAL_PWM_CLK_DIV_16 = 4U,  /**< Divide source clock by 16. */
    HAL_PWM_CLK_DIV_32 = 5U,  /**< Divide source clock by 32. */
    HAL_PWM_CLK_DIV_64 = 6U,  /**< Divide source clock by 64. */
    HAL_PWM_CLK_DIV_128 = 7U, /**< Divide source clock by 128. */
} hal_pwm_clk_div_t;

/**
 * @brief PWM waveform mode selector.
 */
typedef enum {
    HAL_PWM_MODE_EDGE_ALIGNED = 0U,   /**< Edge-aligned waveform mode. */
    HAL_PWM_MODE_CENTER_ALIGNED = 1U, /**< Center-aligned complementary mode. */
} hal_pwm_wave_mode_t;

/**
 * @brief Single output level selector.
 */
typedef enum {
    HAL_PWM_LEVEL_LOW = 0U,  /**< Output low level. */
    HAL_PWM_LEVEL_HIGH = 1U, /**< Output high level. */
} hal_pwm_level_t;

/**
 * @brief Encoded P/N level field value.
 * @note In center-aligned mode, N effective level follows P with inversion.
 */
typedef enum {
    HAL_PWM_PL_NL = 0U, /**< P output low, N output low. */
    HAL_PWM_PH_NL = 1U, /**< P output high, N output low. */
    HAL_PWM_PL_NH = 2U, /**< P output low, N output high. */
    HAL_PWM_PH_NH = 3U, /**< P output high, N output high. */
} hal_pwm_pn_level_t;

/**
 * @brief Output software-control mode.
 */
typedef enum {
    HAL_PWM_OUTPUT_NORMAL = 0U, /**< Output follows normal PWM generation. */
    HAL_PWM_OUTPUT_L = 1U,      /**< Output is forced low. */
    HAL_PWM_OUTPUT_H = 2U,      /**< Output is forced high; hardware encodes 2 or 3. */
} hal_pwm_output_control_t;

/**
 * @brief ADC trigger endpoint selector used by PWM ADC trigger helpers.
 */
typedef enum {
    HAL_PWM_ADC0_TRIGGER0 = 0U, /**< ADC0 trigger slot 0. */
    HAL_PWM_ADC0_TRIGGER1 = 1U, /**< ADC0 trigger slot 1. */
    HAL_PWM_ADC1_TRIGGER0 = 2U, /**< ADC1 trigger slot 0. */
    HAL_PWM_ADC1_TRIGGER1 = 3U, /**< ADC1 trigger slot 1. */
} hal_pwm_adc_trigger_t;

/**
 * @brief ADC trigger debug IO selector.
 */
typedef enum {
    HAL_PWM_ADC_DEBUG_IO_0 = 0U, /**< Debug IO0 on PA18 with GPIO_FUNC_3. */
    HAL_PWM_ADC_DEBUG_IO_1 = 1U, /**< Debug IO1 on PA19 with GPIO_FUNC_3. */
    HAL_PWM_ADC_DEBUG_IO_2 = 2U, /**< Debug IO2 on PA20 with GPIO_FUNC_3. */
    HAL_PWM_ADC_DEBUG_IO_3 = 3U, /**< Debug IO3 on PA21 with GPIO_FUNC_3. */
} hal_pwm_adc_debug_io_t;

/**
 * @brief Fail function enable field value.
 */
typedef enum {
    HAL_PWM_FAIL_DISABLE = 0U,    /**< Disable IO fail and ADC fail. */
    HAL_PWM_FAIL_ENABLE_IO = 1U,  /**< Enable IO fail. */
    HAL_PWM_FAIL_ENABLE_ADC = 2U, /**< Enable ADC fail. */
    HAL_PWM_FAIL_ENABLE_BOTH = 3U /**< Enable IO fail and ADC fail. */
} hal_pwm_fail_enable_t;

/**
 * @brief Fail source selectors.
 * @note Combine one IO selector and one ADC selector with bitwise OR.
 */
typedef enum {
    HAL_PWM_FAIL_SOURCE_IO0 = 0U,  /**< Select IO fail source 0. */
    HAL_PWM_FAIL_SOURCE_IO1 = 1U,  /**< Select IO fail source 1. */
    HAL_PWM_FAIL_SOURCE_ADC0 = 0U, /**< Select ADC fail source 0. */
    HAL_PWM_FAIL_SOURCE_ADC1 = 2U, /**< Select ADC fail source 1. */
} hal_pwm_fail_source_t;

/**
 * @brief Fail bit selector inside one group's two-bit fail field.
 */
typedef enum {
    HAL_PWM_FAIL_BIT_NONE = 0U, /**< Select no fail bit. */
    HAL_PWM_FAIL_BIT_IO = 1U,   /**< Select IO fail bit. */
    HAL_PWM_FAIL_BIT_ADC = 2U,  /**< Select ADC fail bit. */
    HAL_PWM_FAIL_BIT_BOTH = 3U, /**< Select IO fail and ADC fail bits. */
} hal_pwm_fail_bits_t;

/** @brief PWM main interrupt callback selector. */
typedef enum {
    HAL_PWM_IRQ_TYPE_EVENT = 0U,    /**< ADC trigger event. */
    HAL_PWM_IRQ_TYPE_GLOBAL = 1U,   /**< Global event. */
    HAL_PWM_IRQ_TYPE_FAIL_IO = 2U,  /**< IO fail event. */
    HAL_PWM_IRQ_TYPE_FAIL_ADC = 3U, /**< ADC fail event. */
} hal_pwm_irq_type_t;

/** @brief Forward declaration for the PWM HAL handle. */
typedef struct hal_pwm_handle hal_pwm_handle_t;

/**
 * @brief PWM interrupt callback type.
 * @param hpwm PWM HAL handle passed by the IRQ handler.
 * @param pending_bits Unmasked pending bits for the registered callback type.
 *        EVENT and GLOBAL receive a group mask. FAIL_IO and FAIL_ADC receive
 *        packed FST bits containing only that source's bit for each group.
 * @note The callback may obtain caller context from hpwm->user_data.
 * @note The callback runs in IRQ context and must not block.
 */
typedef void (*hal_pwm_irq_callback_t)(hal_pwm_handle_t *hpwm,
                                       uint32_t pending_bits);

/**
 * @brief PWM update interrupt callback type.
 * @param hpwm PWM HAL handle passed by the IRQ handler.
 * @param pending_groups Pending update-interrupt group mask.
 * @note The callback may obtain caller context from hpwm->user_data.
 * @note The callback runs in IRQ context and must not block.
 */
typedef void (*hal_pwm_update_irq_callback_t)(hal_pwm_handle_t *hpwm,
                                              uint32_t pending_groups);

/**
 * @brief PWM fail protection configuration.
 */
typedef struct {
    hal_pwm_fail_enable_t mode;        /**< Fail enable mode. */
    hal_pwm_fail_source_t source;      /**< Combined IO and ADC fail source selection. */
    hal_pwm_level_t valid_level;       /**< IO fail valid level; only applies to IO fail. */
    hal_pwm_pn_level_t default_output; /**< P/N output level applied when fail is active. */
    uint8_t filter_div;                /**< IO fail filter divider; only applies to IO fail. */
} hal_pwm_fail_config_t;

/**
 * @brief PWM waveform parameter payload.
 * @note Special period/threshold values can generate static high/low output;
 *       the exact result depends on the selected waveform mode and initial level.
 */
typedef struct {
    uint16_t period_count; /**< Period count shared by P/N outputs in one group. */
    uint16_t p_threshold;  /**< P output threshold count. */
    uint16_t n_threshold;  /**< N output threshold count. */
    uint16_t p_dead_time;  /**< P output dead-time threshold count. */
    uint16_t n_dead_time;  /**< N output dead-time threshold count. */
} hal_pwm_param_config_t;

/**
 * @brief PWM group initialization payload.
 */
typedef struct {
    hal_pwm_clk_div_t clk_div;      /**< PWM group clock divider selector. */
    hal_pwm_wave_mode_t mode;       /**< PWM waveform mode selector. */
    hal_pwm_pn_level_t init_level;  /**< Initial P/N output level. */
    hal_pwm_pn_level_t idle_level;  /**< Idle P/N output level. */
    hal_pwm_param_config_t param;   /**< Initial PWM waveform parameters. */
} hal_pwm_init_config_t;

/**
 * @brief One ADC trigger debug IO configuration.
 */
typedef struct {
    hal_pwm_adc_trigger_t adc_trigger; /**< ADC trigger endpoint selector. */
    hal_pwm_adc_debug_io_t debug_io;   /**< Debug IO route selector. */
} hal_pwm_adc_debug_config_t;

/**
 * @brief PWM HAL handle.
 * @note The handle does not serialize register or callback access. The caller
 *       must synchronize concurrent use of the same PWM peripheral.
 */
struct hal_pwm_handle {
    /** PWM register block base pointer, normally PWM. */
    pwm_regs_t *instance;
    /** Current PWM HAL handle lifecycle state. */
    hal_pwm_state_t state;
    /** Main IRQ callbacks indexed by hal_pwm_irq_type_t. */
    hal_pwm_irq_callback_t irq_callbacks[HAL_PWM_IRQ_TYPE_COUNT];
    /** PWM update IRQ callback. */
    hal_pwm_update_irq_callback_t update_irq_callback;
    /** Caller-owned context available to callbacks through this handle. */
    void *user_data;
};

/**
 * @brief Initialize the PWM HAL and bind the PWM instance.
 * @param hpwm PWM HAL handle to initialize.
 * @param instance PWM register block base pointer, normally PWM.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note This function initializes software state only and does not access hardware.
 *       A successful call puts the handle in HAL_PWM_STATE_READY and clears
 *       its callback registrations and user_data.
 */
error_code_t hal_pwm_init(hal_pwm_handle_t *hpwm, pwm_regs_t *instance);

/**
 * @brief Read the PWM HAL handle lifecycle state.
 * @param hpwm PWM HAL handle.
 * @param state_out Pointer to store the current state.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_state_get(const hal_pwm_handle_t *hpwm,
                               hal_pwm_state_t *state_out);

/**
 * @brief Initialize one PWM group with a complete basic output configuration.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param config PWM initialization payload.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         IM_ERR_BUSY when the group is working, or IM_ERR_INVALID_PARAM if
 *         a parameter is invalid.
 * @note Stop the group before changing clock or mode fields. This function
 *       writes configuration registers only; update and enable are separate
 *       operations. In center-aligned complementary mode, zero dead-time
 *       values are replaced by HAL_PWM_CENTER_ALIGNED_DEAD_TIME.
 */
error_code_t hal_pwm_group_init(hal_pwm_handle_t *hpwm,
                                const hal_pwm_group_t group,
                                const hal_pwm_init_config_t *config);

/**
 * @brief Configure one PWM group's waveform parameter payload.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param config PWM waveform parameter payload.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note This function only writes parameter registers. Running waveform
 *       changes require a separate update. In center-aligned complementary
 *       mode, zero dead-time values are replaced by HAL_PWM_CENTER_ALIGNED_DEAD_TIME.
 *       Special period/threshold values can generate static high/low output.
 */
error_code_t hal_pwm_param_config(hal_pwm_handle_t *hpwm,
                                  const hal_pwm_group_t group,
                                  const hal_pwm_param_config_t *config);

/**
 * @brief Start waveform output on selected PWM groups.
 * @param hpwm PWM HAL handle.
 * @param groups PWM group selectors; HAL_PWM_GROUP_NONE is invalid.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note This function enables group clocks and triggers a clock-enable update.
 *       Hardware updates PWM_CNTEN automatically in the normal start flow.
 *       HAL does not check clock-update busy status.
 */
error_code_t hal_pwm_enable(hal_pwm_handle_t *hpwm, const uint32_t groups);

/**
 * @brief Stop waveform output on selected PWM groups.
 * @param hpwm PWM HAL handle.
 * @param groups PWM group selectors; HAL_PWM_GROUP_NONE is invalid.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note This function disables group clocks and triggers a clock-enable update.
 *       Hardware updates PWM_CNTEN automatically in the normal stop flow.
 *       HAL does not check clock-update busy status.
 */
error_code_t hal_pwm_disable(hal_pwm_handle_t *hpwm, const uint32_t groups);

/**
 * @brief Configure one PWM group's clock divider.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param div Clock divider selector.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         IM_ERR_BUSY when the group is working, or IM_ERR_INVALID_PARAM if
 *         a parameter is invalid.
 * @note The P and N outputs in the same PWM group share this divider and have
 *       the same base frequency. Stop the group before changing this field.
 */
error_code_t hal_pwm_set_clk_div(hal_pwm_handle_t *hpwm,
                                 const hal_pwm_group_t group,
                                 const hal_pwm_clk_div_t div);

/**
 * @brief Get one PWM group's clock divider.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param div_out Pointer to store the clock divider selector.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_clk_div(const hal_pwm_handle_t *hpwm,
                                 const hal_pwm_group_t group,
                                 hal_pwm_clk_div_t *div_out);

/**
 * @brief Write the complete PWM group clock-enable bitmap.
 * @param hpwm PWM HAL handle.
 * @param groups PWM group selectors. Bits not set are disabled.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note This function overwrites PWM_CLKEN only. Trigger a clock-enable update
 *       separately when the new bitmap must take effect.
 */
error_code_t hal_pwm_write_clk_enable_bits(hal_pwm_handle_t *hpwm, const uint32_t groups);

/**
 * @brief Check whether one PWM group's clock is enabled.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param enabled_out Pointer to store clock enable status.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_is_clk_enabled(const hal_pwm_handle_t *hpwm,
                                    const hal_pwm_group_t group,
                                    bool *enabled_out);

/**
 * @brief Trigger clock-enable update.
 * @param hpwm PWM HAL handle.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note HAL does not check busy status; hardware may ignore a new trigger
 *       while an affected group is busy.
 */
error_code_t hal_pwm_clk_update(hal_pwm_handle_t *hpwm);

/**
 * @brief Write the complete PWM group counter-enable bitmap.
 * @param hpwm PWM HAL handle.
 * @param groups PWM group selectors. Bits not set are disabled.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note This function overwrites PWM_CNTEN directly. Normal start/stop flows use
 *       CLKEN plus clock update.
 */
error_code_t hal_pwm_write_counter_enable_bits(hal_pwm_handle_t *hpwm, const uint32_t groups);

/**
 * @brief Resume selected PWM group waveform counters through PWM_CNTEN.
 * @param hpwm PWM HAL handle.
 * @param groups PWM group selectors; HAL_PWM_GROUP_NONE is invalid.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note Normal start uses CLKEN plus clock update; use this for direct counter
 *       resume cases such as fail recovery.
 */
error_code_t hal_pwm_resume_counter(hal_pwm_handle_t *hpwm, const uint32_t groups);

/**
 * @brief Pause selected PWM group waveform counters through PWM_CNTEN.
 * @param hpwm PWM HAL handle.
 * @param groups PWM group selectors; HAL_PWM_GROUP_NONE is invalid.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note Normal stop uses CLKEN plus clock update; use this for direct counter
 *       pause cases.
 */
error_code_t hal_pwm_pause_counter(hal_pwm_handle_t *hpwm, const uint32_t groups);

/**
 * @brief Check whether one PWM group's waveform counter is enabled.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param enabled_out Pointer to store counter enable status.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_is_counter_enabled(const hal_pwm_handle_t *hpwm,
                                        const hal_pwm_group_t group,
                                        bool *enabled_out);

/**
 * @brief Write the complete PWM group ADC event-counter enable bitmap.
 * @param hpwm PWM HAL handle.
 * @param groups PWM group selectors. Bits not set are disabled.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note This function overwrites PWM_EVTEN only.
 */
error_code_t hal_pwm_write_event_enable_bits(hal_pwm_handle_t *hpwm, const uint32_t groups);

/**
 * @brief Enable selected PWM group ADC event counters.
 * @param hpwm PWM HAL handle.
 * @param groups PWM group selectors; HAL_PWM_GROUP_NONE is invalid.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_event_enable(hal_pwm_handle_t *hpwm, const uint32_t groups);

/**
 * @brief Disable selected PWM group ADC event counters.
 * @param hpwm PWM HAL handle.
 * @param groups PWM group selectors; HAL_PWM_GROUP_NONE is invalid.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_event_disable(hal_pwm_handle_t *hpwm, const uint32_t groups);

/**
 * @brief Check whether one PWM group's ADC event counter is enabled.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param enabled_out Pointer to store event enable status.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_is_event_enabled(const hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      bool *enabled_out);

/**
 * @brief Trigger selected PWM compare parameter updates.
 * @param hpwm PWM HAL handle.
 * @param groups PWM group selectors; HAL_PWM_GROUP_NONE is invalid.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note HAL does not check busy status; hardware may ignore a new trigger
 *       while an affected group is busy.
 */
error_code_t hal_pwm_compare_param_update(hal_pwm_handle_t *hpwm, const uint32_t groups);

/**
 * @brief Trigger selected ADC event parameter updates.
 * @param hpwm PWM HAL handle.
 * @param groups PWM group selectors; HAL_PWM_GROUP_NONE is invalid.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note HAL does not check busy status; hardware may ignore a new trigger
 *       while an affected group is busy.
 */
error_code_t hal_pwm_event_param_update(hal_pwm_handle_t *hpwm, const uint32_t groups);

/**
 * @brief Configure one PWM group's waveform mode.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param mode Waveform mode selector.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         IM_ERR_BUSY when the group is working, or IM_ERR_INVALID_PARAM if
 *         a parameter is invalid.
 * @note Change waveform mode only while the group is stopped. Configure
 *       non-zero P/N dead-time before selecting center-aligned mode; this
 *       setter does not supply default dead-time values.
 */
error_code_t hal_pwm_set_wave_mode(hal_pwm_handle_t *hpwm,
                                   const hal_pwm_group_t group,
                                   const hal_pwm_wave_mode_t mode);

/**
 * @brief Get one PWM group's waveform mode.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param mode_out Pointer to store waveform mode.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_wave_mode(const hal_pwm_handle_t *hpwm,
                                   const hal_pwm_group_t group,
                                   hal_pwm_wave_mode_t *mode_out);

/**
 * @brief Configure one PWM group's initial P/N output level.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param level Encoded P/N initial level.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_set_init_level(hal_pwm_handle_t *hpwm,
                                    const hal_pwm_group_t group,
                                    const hal_pwm_pn_level_t level);

/**
 * @brief Get one PWM group's initial P/N output level.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param level_out Pointer to store encoded P/N initial level.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_init_level(const hal_pwm_handle_t *hpwm,
                                    const hal_pwm_group_t group,
                                    hal_pwm_pn_level_t *level_out);

/**
 * @brief Configure one PWM group's idle P/N output level.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param level Encoded P/N idle level.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note In center-aligned mode, N effective level follows P with inversion.
 */
error_code_t hal_pwm_set_idle_level(hal_pwm_handle_t *hpwm,
                                    const hal_pwm_group_t group,
                                    const hal_pwm_pn_level_t level);

/**
 * @brief Get one PWM group's idle P/N output level.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param level_out Pointer to store encoded P/N idle level.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_idle_level(const hal_pwm_handle_t *hpwm,
                                    const hal_pwm_group_t group,
                                    hal_pwm_pn_level_t *level_out);

/**
 * @brief Configure one PWM group's P output initial level.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param level P output level bit value, 0 or 1.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_set_p_init_level(hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      const hal_pwm_level_t level);

/**
 * @brief Get one PWM group's P output initial level.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param level_out Pointer to store the P output level bit value.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_p_init_level(const hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      hal_pwm_level_t *level_out);

/**
 * @brief Configure one PWM group's N output initial level.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param level N output level bit value, 0 or 1.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note In center-aligned mode, the N effective level follows P with inversion.
 */
error_code_t hal_pwm_set_n_init_level(hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      const hal_pwm_level_t level);

/**
 * @brief Get one PWM group's N output initial level.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param level_out Pointer to store the N output level bit value.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_n_init_level(const hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      hal_pwm_level_t *level_out);

/**
 * @brief Configure one PWM group's P output idle level.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param level P output level bit value, 0 or 1.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_set_p_idle_level(hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      const hal_pwm_level_t level);

/**
 * @brief Get one PWM group's P output idle level.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param level_out Pointer to store the P output level bit value.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_p_idle_level(const hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      hal_pwm_level_t *level_out);

/**
 * @brief Configure one PWM group's N output idle level.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param level N output level bit value, 0 or 1.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note In center-aligned mode, the N effective level follows P with inversion.
 */
error_code_t hal_pwm_set_n_idle_level(hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      const hal_pwm_level_t level);

/**
 * @brief Get one PWM group's N output idle level.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param level_out Pointer to store the N output level bit value.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_n_idle_level(const hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      hal_pwm_level_t *level_out);

/**
 * @brief Configure one PWM group's P output status-control mode.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param control P output software-control mode.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note In center-aligned mode, N effective level follows P with inversion.
 *       Apply the change with a compare parameter update.
 */
error_code_t hal_pwm_set_p_oscr(hal_pwm_handle_t *hpwm,
                                const hal_pwm_group_t group,
                                const hal_pwm_output_control_t control);

/**
 * @brief Get one PWM group's P output status-control mode.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param control_out Pointer to store P output software-control mode.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_p_oscr(const hal_pwm_handle_t *hpwm,
                                const hal_pwm_group_t group,
                                hal_pwm_output_control_t *control_out);

/**
 * @brief Configure one PWM group's N output status-control mode.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param control N output software-control mode.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note In center-aligned mode, N effective level follows P with inversion.
 *       Apply the change with a compare parameter update.
 */
error_code_t hal_pwm_set_n_oscr(hal_pwm_handle_t *hpwm,
                                const hal_pwm_group_t group,
                                const hal_pwm_output_control_t control);

/**
 * @brief Get one PWM group's N output status-control mode.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param control_out Pointer to store N output software-control mode.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_n_oscr(const hal_pwm_handle_t *hpwm,
                                const hal_pwm_group_t group,
                                hal_pwm_output_control_t *control_out);

/**
 * @brief Configure one PWM group's period count.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param count Period count value.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note The P and N outputs in the same PWM group share this period count
 *       and have the same output frequency.
 *       Special period/threshold combinations can generate static output.
 *       Running changes require a separate parameter update.
 */
error_code_t hal_pwm_set_period_count(hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      const uint16_t count);

/**
 * @brief Get one PWM group's period count.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param count_out Pointer to store period count.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_period_count(const hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      uint32_t *count_out);

/**
 * @brief Configure one PWM group's P output threshold.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param threshold P output threshold value.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note Special threshold values can generate static output according to the
 *       selected waveform mode and initial level.
 *       Running changes require a separate parameter update.
 */
error_code_t hal_pwm_set_p_threshold(hal_pwm_handle_t *hpwm,
                                     const hal_pwm_group_t group,
                                     const uint16_t threshold);

/**
 * @brief Configure one PWM group's N output threshold.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param threshold N output threshold value.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note Special threshold values can generate static output according to the
 *       selected waveform mode and initial level.
 *       Running changes require a separate parameter update.
 */
error_code_t hal_pwm_set_n_threshold(hal_pwm_handle_t *hpwm,
                                     const hal_pwm_group_t group,
                                     const uint16_t threshold);

/**
 * @brief Get one PWM group's P output threshold.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param threshold_out Pointer to store P output threshold.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_p_threshold(const hal_pwm_handle_t *hpwm,
                                     const hal_pwm_group_t group,
                                     uint32_t *threshold_out);

/**
 * @brief Get one PWM group's N output threshold.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param threshold_out Pointer to store N output threshold.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_n_threshold(const hal_pwm_handle_t *hpwm,
                                     const hal_pwm_group_t group,
                                     uint32_t *threshold_out);

/**
 * @brief Configure one PWM group's P/N output thresholds.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param p_threshold P output threshold value.
 * @param n_threshold N output threshold value.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note Special threshold values can generate static output according to the
 *       selected waveform mode and initial level.
 *       Running changes require a separate parameter update.
 */
error_code_t hal_pwm_set_pn_threshold(hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      const uint16_t p_threshold,
                                      const uint16_t n_threshold);

/**
 * @brief Get one PWM group's P/N output thresholds.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param p_threshold_out Pointer to store P output threshold.
 * @param n_threshold_out Pointer to store N output threshold.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_pn_threshold(const hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      uint32_t *p_threshold_out,
                                      uint32_t *n_threshold_out);

/**
 * @brief Configure one PWM group's P dead-time threshold.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param dead_time P dead-time threshold value.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note The value must be non-zero. Running changes require a separate
 *       parameter update.
 */
error_code_t hal_pwm_set_p_dead_time(hal_pwm_handle_t *hpwm,
                                     const hal_pwm_group_t group,
                                     const uint16_t dead_time);

/**
 * @brief Configure one PWM group's N dead-time threshold.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param dead_time N dead-time threshold value.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note The value must be non-zero. Running changes require a separate
 *       parameter update.
 */
error_code_t hal_pwm_set_n_dead_time(hal_pwm_handle_t *hpwm,
                                     const hal_pwm_group_t group,
                                     const uint16_t dead_time);

/**
 * @brief Get one PWM group's P dead-time threshold.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param dead_time_out Pointer to store P dead-time threshold.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_p_dead_time(const hal_pwm_handle_t *hpwm,
                                     const hal_pwm_group_t group,
                                     uint32_t *dead_time_out);

/**
 * @brief Get one PWM group's N dead-time threshold.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param dead_time_out Pointer to store N dead-time threshold.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_n_dead_time(const hal_pwm_handle_t *hpwm,
                                     const hal_pwm_group_t group,
                                     uint32_t *dead_time_out);

/**
 * @brief Configure one PWM group's P/N dead-time thresholds.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param p_dead_time P dead-time threshold value.
 * @param n_dead_time N dead-time threshold value.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note Both values must be non-zero. Running changes require a separate
 *       parameter update.
 */
error_code_t hal_pwm_set_pn_dead_time(hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      const uint16_t p_dead_time,
                                      const uint16_t n_dead_time);

/**
 * @brief Get one PWM group's P/N dead-time thresholds.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param p_dead_time_out Pointer to store P dead-time threshold.
 * @param n_dead_time_out Pointer to store N dead-time threshold.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_pn_dead_time(const hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      uint32_t *p_dead_time_out,
                                      uint32_t *n_dead_time_out);

/**
 * @brief Get one PWM group's ADC trigger timing thresholds.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param threshold0_out Pointer to store the first ADC trigger threshold.
 * @param threshold1_out Pointer to store the second ADC trigger threshold.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_adc_trigger_timing(const hal_pwm_handle_t *hpwm,
                                            const hal_pwm_group_t group,
                                            uint32_t *threshold0_out,
                                            uint32_t *threshold1_out);

/**
 * @brief Configure one PWM group's ADC trigger timing thresholds.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param threshold0 First ADC trigger threshold.
 * @param threshold1 Second ADC trigger threshold.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note When both thresholds are used to trigger two ADC samples, the
 *       time/count interval between them must be greater than the debug signal
 *       hold time configured by ADC_DEBUG[31:16]. Running changes require a
 *       separate event update.
 */
error_code_t hal_pwm_adc_trigger_timing_config(hal_pwm_handle_t *hpwm,
                                               const hal_pwm_group_t group,
                                               const uint16_t threshold0,
                                               const uint16_t threshold1);

/**
 * @brief Get the PWM group selected as one ADC trigger source.
 * @param hpwm PWM HAL handle.
 * @param adc_trigger ADC trigger endpoint selector.
 * @param group_out Pointer to store the PWM group selector.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready, or
 *         IM_ERR_INVALID_PARAM if a parameter or the configured PWM group
 *         source is invalid.
 */
error_code_t hal_pwm_get_adc_trigger_path(const hal_pwm_handle_t *hpwm,
                                          const hal_pwm_adc_trigger_t adc_trigger,
                                          hal_pwm_group_t *group_out);

/**
 * @brief Select one PWM group as an ADC trigger source.
 * @param hpwm PWM HAL handle.
 * @param adc_trigger ADC trigger endpoint selector.
 * @param group PWM group selector.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_adc_trigger_path_config(hal_pwm_handle_t *hpwm,
                                             const hal_pwm_adc_trigger_t adc_trigger,
                                             const hal_pwm_group_t group);

/**
 * @brief Configure one ADC trigger debug IO route.
 * @param hpwm PWM HAL handle.
 * @param config ADC trigger debug IO configuration.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note This API does not configure pin mux. Configure IO0 PA18, IO1 PA19,
 *       IO2 PA20, or IO3 PA21 with GPIO_FUNC_3 before observing the debug
 *       signal.
 */
error_code_t hal_pwm_adc_debug_config(hal_pwm_handle_t *hpwm,
                                      const hal_pwm_adc_debug_config_t *config);

/**
 * @brief Route one ADC trigger debug signal to a debug IO.
 * @param hpwm PWM HAL handle.
 * @param adc_trigger ADC trigger endpoint selector.
 * @param debug_io ADC trigger debug IO selector.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note This API does not configure pin mux. Configure IO0 PA18, IO1 PA19,
 *       IO2 PA20, or IO3 PA21 with GPIO_FUNC_3 separately.
 */
error_code_t hal_pwm_set_adc_debug_io(hal_pwm_handle_t *hpwm,
                                      const hal_pwm_adc_trigger_t adc_trigger,
                                      const hal_pwm_adc_debug_io_t debug_io);

/**
 * @brief Get the debug IO selected for one ADC trigger.
 * @param hpwm PWM HAL handle.
 * @param adc_trigger ADC trigger endpoint selector.
 * @param debug_io_out Pointer to store the ADC trigger debug IO selector.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_adc_debug_io(const hal_pwm_handle_t *hpwm,
                                      const hal_pwm_adc_trigger_t adc_trigger,
                                      hal_pwm_adc_debug_io_t *debug_io_out);

/**
 * @brief Configure the shared ADC debug signal hold count.
 * @param hpwm PWM HAL handle.
 * @param hold_count ADC debug signal hold count.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note This field applies to all four ADC trigger debug routes.
 * @note When two ADC trigger thresholds are used, their time/count interval
 *       must be greater than the debug signal hold time configured by this
 *       field.
 */
error_code_t hal_pwm_set_adc_debug_hold_count(hal_pwm_handle_t *hpwm, const uint16_t hold_count);

/**
 * @brief Get the shared ADC debug signal hold count.
 * @param hpwm PWM HAL handle.
 * @param hold_count_out Pointer to store the ADC debug signal hold count.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_adc_debug_hold_count(const hal_pwm_handle_t *hpwm,
                                              uint32_t *hold_count_out);

/**
 * @brief Check whether one PWM group's waveform counter is working.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param working_out Pointer to store working status.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_is_counter_working(const hal_pwm_handle_t *hpwm,
                                        const hal_pwm_group_t group,
                                        bool *working_out);

/**
 * @brief Clear ADC trigger interrupt status bits by writing one.
 * @param hpwm PWM HAL handle.
 * @param groups PWM group selectors to clear; HAL_PWM_GROUP_NONE is invalid.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_clear_adc_trigger_interrupt_status(hal_pwm_handle_t *hpwm,
                                                        const uint32_t groups);

/**
 * @brief Check whether one PWM group ADC trigger interrupt is pending.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param pending_out Pointer to store pending status.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_is_adc_trigger_interrupt_pending(const hal_pwm_handle_t *hpwm,
                                                      const hal_pwm_group_t group,
                                                      bool *pending_out);

/**
 * @brief Mask selected PWM group ADC trigger interrupts.
 * @param hpwm PWM HAL handle.
 * @param groups PWM group selectors to mask; HAL_PWM_GROUP_NONE is invalid.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_adc_trigger_interrupt_mask(hal_pwm_handle_t *hpwm, const uint32_t groups);

/**
 * @brief Unmask selected PWM group ADC trigger interrupts.
 * @param hpwm PWM HAL handle.
 * @param groups PWM group selectors to unmask; HAL_PWM_GROUP_NONE is invalid.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_adc_trigger_interrupt_unmask(hal_pwm_handle_t *hpwm, const uint32_t groups);

/**
 * @brief Check whether one PWM group ADC trigger interrupt is masked.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param masked_out Pointer to store mask status.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_is_adc_trigger_interrupt_masked(const hal_pwm_handle_t *hpwm,
                                                     const hal_pwm_group_t group,
                                                     bool *masked_out);

/**
 * @brief Write the complete PWM global-control bitmap.
 * @param hpwm PWM HAL handle.
 * @param groups PWM group selectors. Bits set to 1 enable global pause; bits
 *        not set resume/disable global pause.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note This function overwrites PWM_GLOBAL.
 */
error_code_t hal_pwm_write_global_bits(hal_pwm_handle_t *hpwm, const uint32_t groups);

/**
 * @brief Set selected PWM group global control bits.
 * @param hpwm PWM HAL handle.
 * @param groups PWM group selectors to pause; HAL_PWM_GROUP_NONE is invalid.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_set_global(hal_pwm_handle_t *hpwm, const uint32_t groups);

/**
 * @brief Clear selected PWM group global control bits.
 * @param hpwm PWM HAL handle.
 * @param groups PWM group selectors to resume; HAL_PWM_GROUP_NONE is invalid.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_clear_global(hal_pwm_handle_t *hpwm, const uint32_t groups);

/**
 * @brief Check whether one PWM group's global control bit is set.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param set_out Pointer to store global control bit status.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_is_global_set(const hal_pwm_handle_t *hpwm,
                                   const hal_pwm_group_t group,
                                   bool *set_out);

/**
 * @brief Clear global interrupt status bits by writing one.
 * @param hpwm PWM HAL handle.
 * @param groups PWM group selectors to clear; HAL_PWM_GROUP_NONE is invalid.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_clear_global_interrupt_status(hal_pwm_handle_t *hpwm, const uint32_t groups);

/**
 * @brief Check whether one PWM group global interrupt is pending.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param pending_out Pointer to store pending status.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_is_global_interrupt_pending(const hal_pwm_handle_t *hpwm,
                                                 const hal_pwm_group_t group,
                                                 bool *pending_out);

/**
 * @brief Mask selected PWM group global interrupts.
 * @param hpwm PWM HAL handle.
 * @param groups PWM group selectors to mask; HAL_PWM_GROUP_NONE is invalid.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_global_interrupt_mask(hal_pwm_handle_t *hpwm, const uint32_t groups);

/**
 * @brief Unmask selected PWM group global interrupts.
 * @param hpwm PWM HAL handle.
 * @param groups PWM group selectors to unmask; HAL_PWM_GROUP_NONE is invalid.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_global_interrupt_unmask(hal_pwm_handle_t *hpwm, const uint32_t groups);

/**
 * @brief Check whether one PWM group global interrupt is masked.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param masked_out Pointer to store mask status.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_is_global_interrupt_masked(const hal_pwm_handle_t *hpwm,
                                                const hal_pwm_group_t group,
                                                bool *masked_out);

/**
 * @brief Configure one PWM group's fail protection path.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param config Fail protection configuration.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note The enable mode is written after source, valid level, default output,
 *       and filter fields are configured.
 */
error_code_t hal_pwm_fail_config(hal_pwm_handle_t *hpwm,
                                 const hal_pwm_group_t group,
                                 const hal_pwm_fail_config_t *config);

/**
 * @brief Configure one PWM group's fail enable mode.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param mode Fail enable mode.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_set_fail_enable_mode(hal_pwm_handle_t *hpwm,
                                          const hal_pwm_group_t group,
                                          const hal_pwm_fail_enable_t mode);

/**
 * @brief Get one PWM group's fail enable mode.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param mode_out Pointer to store fail enable mode.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_fail_enable_mode(const hal_pwm_handle_t *hpwm,
                                          const hal_pwm_group_t group,
                                          hal_pwm_fail_enable_t *mode_out);

/**
 * @brief Configure one PWM group's fail source selection.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param source Bitwise OR of one IO and one ADC fail source selector.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_set_fail_source(hal_pwm_handle_t *hpwm,
                                     const hal_pwm_group_t group,
                                     const hal_pwm_fail_source_t source);

/**
 * @brief Get one PWM group's fail source selection.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param source_out Pointer to store the combined IO and ADC fail source selection.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_fail_source(const hal_pwm_handle_t *hpwm,
                                     const hal_pwm_group_t group,
                                     hal_pwm_fail_source_t *source_out);

/**
 * @brief Configure one PWM group's IO fail valid level.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param valid_level IO fail valid level selector.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_set_fail_io_valid_level(hal_pwm_handle_t *hpwm,
                                             const hal_pwm_group_t group,
                                             const hal_pwm_level_t valid_level);

/**
 * @brief Get one PWM group's IO fail valid level.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param valid_level_out Pointer to store IO fail valid level selector.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_fail_io_valid_level(const hal_pwm_handle_t *hpwm,
                                             const hal_pwm_group_t group,
                                             hal_pwm_level_t *valid_level_out);

/**
 * @brief Configure one PWM group's P fail default output level.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param level P fail default output level bit value, 0 or 1.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note In center-aligned mode, N effective level follows P with inversion.
 */
error_code_t hal_pwm_set_p_fail_default_output(hal_pwm_handle_t *hpwm,
                                               const hal_pwm_group_t group,
                                               const hal_pwm_level_t level);

/**
 * @brief Configure one PWM group's N fail default output level.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param level N fail default output level bit value, 0 or 1.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note In center-aligned mode, N effective level follows P with inversion.
 */
error_code_t hal_pwm_set_n_fail_default_output(hal_pwm_handle_t *hpwm,
                                               const hal_pwm_group_t group,
                                               const hal_pwm_level_t level);

/**
 * @brief Get one PWM group's P fail default output level.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param level_out Pointer to store P fail default output level bit value.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_p_fail_default_output(const hal_pwm_handle_t *hpwm,
                                               const hal_pwm_group_t group,
                                               hal_pwm_level_t *level_out);

/**
 * @brief Get one PWM group's N fail default output level.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param level_out Pointer to store N fail default output level bit value.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_n_fail_default_output(const hal_pwm_handle_t *hpwm,
                                               const hal_pwm_group_t group,
                                               hal_pwm_level_t *level_out);

/**
 * @brief Configure one PWM group's P/N fail default output levels.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param level Encoded P/N fail default level.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note In center-aligned mode, N effective level follows P with inversion.
 */
error_code_t hal_pwm_set_fail_default_output(hal_pwm_handle_t *hpwm,
                                             const hal_pwm_group_t group,
                                             const hal_pwm_pn_level_t level);

/**
 * @brief Get one PWM group's P/N fail default output levels.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param level_out Pointer to store encoded P/N fail default level.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_fail_default_output(const hal_pwm_handle_t *hpwm,
                                             const hal_pwm_group_t group,
                                             hal_pwm_pn_level_t *level_out);

/**
 * @brief Configure one PWM group's IO fail filter divider.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param div IO fail filter divider.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_set_fail_io_filter_div(hal_pwm_handle_t *hpwm,
                                            const hal_pwm_group_t group,
                                            const uint8_t div);

/**
 * @brief Get one PWM group's IO fail filter divider.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param div_out Pointer to store IO fail filter divider.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_fail_io_filter_div(const hal_pwm_handle_t *hpwm,
                                            const hal_pwm_group_t group,
                                            uint32_t *div_out);

/**
 * @brief Clear fail status bits by writing one.
 * @param hpwm PWM HAL handle.
 * @param status_bits Nonzero raw 16-bit fail status bitmap to clear.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_clear_fail_status_bits(hal_pwm_handle_t *hpwm, const uint16_t status_bits);

/**
 * @brief Clear one PWM group's fail status bits by writing one.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param fail_bits Fail bit selector inside one group's two-bit fail field;
 *        HAL_PWM_FAIL_BIT_NONE is invalid.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_clear_fail_status(hal_pwm_handle_t *hpwm,
                                       const hal_pwm_group_t group,
                                       const hal_pwm_fail_bits_t fail_bits);

/**
 * @brief Get one PWM group's fail status.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param fail_bits_out Pointer to store fail status bits.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_fail_status(const hal_pwm_handle_t *hpwm,
                                     const hal_pwm_group_t group,
                                     hal_pwm_fail_bits_t *fail_bits_out);

/**
 * @brief Mask one PWM group's fail interrupts.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param fail_bits Fail interrupt bits to mask; HAL_PWM_FAIL_BIT_NONE is invalid.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_fail_interrupt_mask(hal_pwm_handle_t *hpwm,
                                         const hal_pwm_group_t group,
                                         const hal_pwm_fail_bits_t fail_bits);

/**
 * @brief Unmask one PWM group's fail interrupts.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param fail_bits Fail interrupt bits to unmask; HAL_PWM_FAIL_BIT_NONE is invalid.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_fail_interrupt_unmask(hal_pwm_handle_t *hpwm,
                                           const hal_pwm_group_t group,
                                           const hal_pwm_fail_bits_t fail_bits);

/**
 * @brief Get one PWM group's fail interrupt mask.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param fail_bits_out Pointer to store fail interrupt mask bits. For each
 *        returned bit, 0 means unmasked and 1 means masked.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_fail_interrupt_mask(const hal_pwm_handle_t *hpwm,
                                             const hal_pwm_group_t group,
                                             hal_pwm_fail_bits_t *fail_bits_out);

/**
 * @brief Read one PWM group's current counter.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param counter_out Pointer to store the current counter value.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_counter(const hal_pwm_handle_t *hpwm,
                                 const hal_pwm_group_t group,
                                 uint32_t *counter_out);

/**
 * @brief Clear update interrupt status bits by writing one.
 * @param hpwm PWM HAL handle.
 * @param groups PWM group selectors to clear; HAL_PWM_GROUP_NONE is invalid.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_clear_update_interrupt_status(hal_pwm_handle_t *hpwm, const uint32_t groups);

/**
 * @brief Check whether one PWM group update interrupt is pending.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param pending_out Pointer to store pending status.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_is_update_interrupt_pending(const hal_pwm_handle_t *hpwm,
                                                 const hal_pwm_group_t group,
                                                 bool *pending_out);

/**
 * @brief Mask selected PWM group update interrupts.
 * @param hpwm PWM HAL handle.
 * @param groups PWM group selectors to mask; HAL_PWM_GROUP_NONE is invalid.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_update_interrupt_mask(hal_pwm_handle_t *hpwm, const uint32_t groups);

/**
 * @brief Unmask selected PWM group update interrupts.
 * @param hpwm PWM HAL handle.
 * @param groups PWM group selectors to unmask; HAL_PWM_GROUP_NONE is invalid.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_update_interrupt_unmask(hal_pwm_handle_t *hpwm, const uint32_t groups);

/**
 * @brief Check whether one PWM group update interrupt is masked.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param masked_out Pointer to store mask status.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_is_update_interrupt_masked(const hal_pwm_handle_t *hpwm,
                                                const hal_pwm_group_t group,
                                                bool *masked_out);

/**
 * @brief Configure one PWM group's update interrupt interval.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param count Number of completed PWM periods between update interrupts,
 *              HAL_PWM_UPDATE_IRQ_COUNT_MIN through HAL_PWM_UPDATE_IRQ_COUNT_MAX.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_set_update_irq_count(hal_pwm_handle_t *hpwm,
                                          const hal_pwm_group_t group,
                                          const uint32_t count);

/**
 * @brief Get one PWM group's update interrupt interval.
 * @param hpwm PWM HAL handle.
 * @param group PWM group selector.
 * @param count_out Pointer to store the number of completed PWM periods between update interrupts.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 */
error_code_t hal_pwm_get_update_irq_count(const hal_pwm_handle_t *hpwm,
                                          const hal_pwm_group_t group,
                                          uint32_t *count_out);

/**
 * @brief Trigger PWM software reset.
 * @param hpwm PWM HAL handle.
 * @return IM_OK on success, IM_ERR_NOT_READY if the handle is not ready,
 *         or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note The reset request immediately invalidates the current handle
 *       configuration and sets its state to HAL_PWM_STATE_RESET. Read
 *       SOFT_RESET until hardware restores it to 1, then clear the reset
 *       status before reinitializing the handle.
 */
error_code_t hal_pwm_soft_reset(hal_pwm_handle_t *hpwm);

/**
 * @brief Read PWM software reset control bit.
 * @param hpwm PWM HAL handle.
 * @param reset_out Pointer to store SOFT_RESET bit value.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note This status remains readable while the handle is in HAL_PWM_STATE_RESET.
 */
error_code_t hal_pwm_get_soft_reset(const hal_pwm_handle_t *hpwm, uint32_t *reset_out);

/**
 * @brief Read PWM software reset status.
 * @param hpwm PWM HAL handle.
 * @param status_out Pointer to store software reset status bit.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note This status remains readable while the handle is in HAL_PWM_STATE_RESET.
 */
error_code_t hal_pwm_get_soft_reset_status(const hal_pwm_handle_t *hpwm, uint32_t *status_out);

/**
 * @brief Clear PWM software reset status.
 * @param hpwm PWM HAL handle.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note The handle is already in HAL_PWM_STATE_RESET after
 *       hal_pwm_soft_reset(). Reinitialize it before configuring or enabling
 *       PWM again.
 */
error_code_t hal_pwm_clear_soft_reset_status(hal_pwm_handle_t *hpwm);

/**
 * @brief Register or unregister one PWM main interrupt type callback.
 * @param hpwm PWM HAL handle.
 * @param type PWM main interrupt callback selector.
 * @param callback Callback function pointer. Pass NULL to unregister it.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note This callback belongs to IRQ_PWM. Update events use a separate
 *       callback on IRQ_PWM_UPDATE.
 * @note Registration only updates the software handle and is allowed in
 *       HAL_PWM_STATE_RESET and HAL_PWM_STATE_READY.
 * @note Each type has one callback slot.
 */
error_code_t hal_pwm_register_irq_callback(hal_pwm_handle_t *hpwm,
                                           const hal_pwm_irq_type_t type,
                                           hal_pwm_irq_callback_t callback);

/**
 * @brief Register or unregister the PWM update interrupt callback.
 * @param hpwm PWM HAL handle.
 * @param callback Callback function pointer. Pass NULL to unregister it.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note This callback belongs to IRQ_PWM_UPDATE.
 * @note Registration only updates the software handle and is allowed in
 *       HAL_PWM_STATE_RESET and HAL_PWM_STATE_READY.
 */
error_code_t hal_pwm_register_update_irq_callback(hal_pwm_handle_t *hpwm,
                                                  hal_pwm_update_irq_callback_t callback);

/**
 * @brief Service the PWM main interrupt.
 * @param irq_id IRQ framework identifier; unused by this handler.
 * @param user_ctx PWM HAL handle pointer.
 * @note Dispatches IO fail, ADC fail, global, then ADC trigger. Each type is
 *       called at most once with all pending bits. Fail and ADC trigger status
 *       are cleared before their callbacks; global status is left for recovery code.
 */
void hal_pwm_irq_handler(uint32_t irq_id, void *user_ctx);

/**
 * @brief Service the PWM update interrupt.
 * @param irq_id IRQ framework identifier; unused by this handler.
 * @param user_ctx PWM HAL handle pointer.
 * @note Clears valid pending status, then calls the callback once with all
 *       pending groups.
 */
void hal_pwm_update_irq_handler(uint32_t irq_id, void *user_ctx);

/**
 * @brief Dump PWM configuration and status registers with INFO log level.
 * @param hpwm PWM HAL handle.
 * @return IM_ERR_UNSUPPORTED when debug helpers are disabled; otherwise
 *         IM_OK on success or IM_ERR_INVALID_PARAM if @p hpwm is invalid.
 * @note Write-only trigger registers are skipped by this diagnostic dump.
 */
error_code_t hal_pwm_regs_dump(const hal_pwm_handle_t *hpwm);

/**
 * @brief Dump PWM interrupt status and mask registers with INFO log level.
 * @param hpwm PWM HAL handle.
 * @return IM_ERR_UNSUPPORTED when debug helpers are disabled; otherwise
 *         IM_OK on success or IM_ERR_INVALID_PARAM if @p hpwm is invalid.
 */
error_code_t hal_pwm_irq_regs_dump(const hal_pwm_handle_t *hpwm);

#ifdef __cplusplus
}
#endif

#endif /* HAL_PWM_H */
