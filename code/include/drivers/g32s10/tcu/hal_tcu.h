/**
 * @file hal_tcu.h
 * @brief HAL APIs for G32S10 TCU capture, quadrature, and ADC trigger control.
 */
#ifndef HAL_TCU_H
#define HAL_TCU_H

#include <stdbool.h>

#include "im_error.h"
#include "im_config.h"
#include "ll_tcu.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a TCU instance pointer is supported.
 * @param INSTANCE TCU register block pointer.
 */
#define IS_TCU_ALL_INSTANCE(INSTANCE)          ll_tcu_is_instance(INSTANCE)

/** @brief Number of TCU channels exposed by this HAL. */
#define HAL_TCU_CHANNEL_COUNT                  TCU_CHANNEL_COUNT
/** @brief Maximum TCU channel index accepted by this HAL. */
#define HAL_TCU_CHANNEL_MAX                    TCU_CHANNEL_MAX
/** @brief Bitmask selecting all TCU channels. */
#define HAL_TCU_CHANNEL_MASK_ALL               TCU_CHANNEL_FLAG_ALL
/** @brief Maximum effective 16-bit counter value. */
#define HAL_TCU_COUNTER_MAX                    TCU_COUNTER_MAX
/** @brief Maximum raw TPRE value accepted by TCU prescaler registers. */
#define HAL_TCU_PRESCALER_MAX                  TCU_PRESCALER_TPRE_MASK
/** @brief Convert an actual TCU divider to the raw TPRE prescaler value. */
#define HAL_TCU_PRESCALER_DIV_TO_TPRE(div)     ll_tcu_prescaler_div_to_tpre(div)
/** @brief Convert the raw TPRE prescaler value to the actual TCU divider. */
#define HAL_TCU_PRESCALER_TPRE_TO_DIV(tpre)    ll_tcu_prescaler_tpre_to_div(tpre)
/** @brief Minimum capture channel index accepted by this HAL. */
#define HAL_TCU_CAPTURE_CHANNEL_MIN            (0U)
/** @brief Maximum capture channel index accepted by this HAL. */
#define HAL_TCU_CAPTURE_CHANNEL_MAX            TCU_CHANNEL_MAX
/** @brief Minimum capture count field value that enables capture. */
#define HAL_TCU_CAPTURE_NUM_MIN                (1U)
/** @brief Maximum finite capture count field value. */
#define HAL_TCU_CAPTURE_NUM_FINITE_MAX         (0x80U)
/** @brief Maximum capture count field value. */
#define HAL_TCU_CAPTURE_NUM_MAX                TCU_CAPTURE_NUM_MASK
/** @brief Capture count field value recommended for continuous capture mode. */
#define HAL_TCU_CAPTURE_NUM_CONTINUOUS         (HAL_TCU_CAPTURE_NUM_FINITE_MAX + 1U)
/** @brief Default capture count field value. */
#define HAL_TCU_CAPTURE_NUM_DEFAULT            HAL_TCU_CAPTURE_NUM_CONTINUOUS
/** @brief Maximum GPIO input filter value. */
#define HAL_TCU_FILTER_VALUE_MAX               TCU_FILTER_GPIO0_MASK
/** @brief TCU channel used by the ADC trigger helper APIs. */
#define HAL_TCU_ADC_TRIGGER_CHANNEL            (0U)
/** @brief Compare value used by ADC trigger mode to disable one trigger output. */
#define HAL_TCU_ADC_TRIGGER_DISABLE_VALUE      HAL_TCU_COUNTER_MAX
/** @brief Minimum valid compare value when an ADC trigger output is enabled. */
#define HAL_TCU_ADC_TRIGGER_VALUE_MIN          (1U)
/** @brief Maximum valid compare value when an ADC trigger output is enabled. */
#define HAL_TCU_ADC_TRIGGER_VALUE_MAX          (HAL_TCU_ADC_TRIGGER_DISABLE_VALUE - 1U)

/** @brief Number of quadrature encoder groups exposed by this HAL. */
#define HAL_TCU_QUADRATURE_GROUP_COUNT         (2U)
/** @brief Maximum quadrature encoder group index. */
#define HAL_TCU_QUADRATURE_GROUP_MAX           (1U)
/** @brief Bitmask selecting a quadrature encoder group. */
#define HAL_TCU_QUADRATURE_GROUP_FLAG(group)   (1UL << (uint32_t)(group))
/** @brief A phase channel used by quadrature group 0. */
#define HAL_TCU_QUADRATURE_GROUP0_A_CHANNEL    (1U)
/** @brief B phase channel used by quadrature group 0. */
#define HAL_TCU_QUADRATURE_GROUP0_B_CHANNEL    (2U)
/** @brief Z phase channel used by quadrature group 0. */
#define HAL_TCU_QUADRATURE_GROUP0_Z_CHANNEL    (3U)
/** @brief A phase channel used by quadrature group 1. */
#define HAL_TCU_QUADRATURE_GROUP1_A_CHANNEL    (4U)
/** @brief B phase channel used by quadrature group 1. */
#define HAL_TCU_QUADRATURE_GROUP1_B_CHANNEL    (5U)
/** @brief Z phase channel used by quadrature group 1. */
#define HAL_TCU_QUADRATURE_GROUP1_Z_CHANNEL    (6U)
/** @brief Channel mask used by quadrature group 0: A=1, B=2, Z=3. */
#define HAL_TCU_QUADRATURE_GROUP0_CHANNEL_MASK (TCU_CHANNEL_FLAG(HAL_TCU_QUADRATURE_GROUP0_A_CHANNEL) | \
                                                TCU_CHANNEL_FLAG(HAL_TCU_QUADRATURE_GROUP0_B_CHANNEL) | \
                                                TCU_CHANNEL_FLAG(HAL_TCU_QUADRATURE_GROUP0_Z_CHANNEL))
/** @brief Channel mask used by quadrature group 1: A=4, B=5, Z=6. */
#define HAL_TCU_QUADRATURE_GROUP1_CHANNEL_MASK (TCU_CHANNEL_FLAG(HAL_TCU_QUADRATURE_GROUP1_A_CHANNEL) | \
                                                TCU_CHANNEL_FLAG(HAL_TCU_QUADRATURE_GROUP1_B_CHANNEL) | \
                                                TCU_CHANNEL_FLAG(HAL_TCU_QUADRATURE_GROUP1_Z_CHANNEL))
/** @brief Default quadrature position counter preload value. */
#define HAL_TCU_QUADRATURE_POSITION_INIT       (0x8000U)

/** @brief Bitmask selecting all supported TCU channel interrupt sources. */
#define HAL_TCU_INTERRUPT_MASK_ALL             TCU_FLAG_CHANNEL_EVENT_MASK
/** @brief Bitmask selecting all FULL compare interrupt sources. */
#define HAL_TCU_INTERRUPT_FULL_MASK_ALL        TCU_FLAG_FULL_MASK_ALL
/** @brief Bitmask selecting all capture interrupt sources. */
#define HAL_TCU_INTERRUPT_CAPTURE_MASK_ALL     TCU_FLAG_CAPTURE_MASK_ALL
/** @brief Bitmask selecting all HALF compare interrupt sources. */
#define HAL_TCU_INTERRUPT_HALF_MASK_ALL        TCU_FLAG_HALF_MASK_ALL

/** @brief Default switch for optional TCU debug helper APIs. */
#ifndef CONFIG_TCU_ENABLE_DEBUG_HELPERS
#define CONFIG_TCU_ENABLE_DEBUG_HELPERS        (0U)
#endif

/**
 * @brief TCU HAL callback selector.
 */
typedef enum {
    HAL_TCU_CALLBACK_FULL = 0U,      /**< FULL compare event callback. */
    HAL_TCU_CALLBACK_HALF = 1U,      /**< HALF compare event callback. */
    HAL_TCU_CALLBACK_CAPTURE = 2U,   /**< Capture event callback. */
} hal_tcu_callback_id_t;

/**
 * @brief TCU HAL error flag definitions.
 * @note Values are bit flags and may be ORed into hal_tcu_handle_t::error_code.
 *       The handle keeps latched errors until hal_tcu_init(), hal_tcu_deinit(),
 *       or hal_tcu_handle_init() resets the runtime state.
 */
typedef enum {
    HAL_TCU_ERROR_NONE = 0U,                     /**< No TCU HAL error has been recorded. */
    HAL_TCU_ERROR_INVALID_PARAM = (1UL << 0U),   /**< Invalid parameter error flag. */
    HAL_TCU_ERROR_NOT_READY = (1UL << 1U),       /**< Peripheral or channel is not ready. */
    HAL_TCU_ERROR_BUSY = (1UL << 2U),            /**< Channel or group is currently active. */
} hal_tcu_error_t;

/**
 * @brief HAL runtime state.
 */
typedef enum {
    HAL_TCU_STATE_RESET = 0,   /**< TCU HAL handle is not initialized. */
    HAL_TCU_STATE_READY,       /**< TCU HAL handle is initialized and idle. */
    HAL_TCU_STATE_BUSY,        /**< One or more TCU channels are running. */
} hal_tcu_state_t;

/**
 * @brief TCU channel count mode selector.
 */
typedef enum {
    HAL_TCU_COUNT_MODE_FULL = TCU_COUNT_MODE_FULL,             /**< Reset/trigger on FULL. */
    HAL_TCU_COUNT_MODE_OVERFLOW = TCU_COUNT_MODE_OVERFLOW,     /**< Count until overflow. */
    HAL_TCU_COUNT_MODE_HALF = TCU_COUNT_MODE_HALF,             /**< Reset/trigger on HALF. */
    HAL_TCU_COUNT_MODE_HALF_OR_Z = TCU_COUNT_MODE_HALF_OR_Z,   /**< Reset/trigger on HALF/Z. */
} hal_tcu_count_mode_t;

/**
 * @brief TCU edge selector used for channel clock edge fields.
 */
typedef enum {
    HAL_TCU_EDGE_NONE = TCU_EDGE_NONE,           /**< Disable edge counting. */
    HAL_TCU_EDGE_POSITIVE = TCU_EDGE_POSITIVE,   /**< Count positive clock edges. */
    HAL_TCU_EDGE_NEGATIVE = TCU_EDGE_NEGATIVE,   /**< Count negative clock edges. */
    HAL_TCU_EDGE_BOTH = TCU_EDGE_BOTH,           /**< Count both clock edges. */
} hal_tcu_edge_t;

/**
 * @brief TCU quadrature encoder group selector.
 */
typedef enum {
    HAL_TCU_QUADRATURE_GROUP_0 = 0U,   /**< Quadrature group 0, using channels 1/2/3 as A/B/Z. */
    HAL_TCU_QUADRATURE_GROUP_1 = 1U,   /**< Quadrature group 1, using channels 4/5/6 as A/B/Z. */
} hal_tcu_quadrature_group_t;

/**
 * @brief Basic TCU timer channel configuration payload.
 */
typedef struct {
    /** TCU channel index, 0 through HAL_TCU_CHANNEL_MAX. */
    uint8_t channel;
    /** FULL compare value, 0 through HAL_TCU_COUNTER_MAX. */
    uint32_t full_value;
    /** HALF compare value, 0 through HAL_TCU_COUNTER_MAX. */
    uint32_t half_value;
    /** Initial/current count value, 0 through HAL_TCU_COUNTER_MAX. */
    uint32_t count_value;
    /**
     * Raw TPRE prescaler value, 0 through HAL_TCU_PRESCALER_MAX.
     * TPRE 0 means no division; TPRE n > 0 divides by (n + 1) * 2.
     */
    uint32_t prescaler;
    /** Count mode selector, use hal_tcu_count_mode_t values. */
    uint8_t count_mode;
    /** Non-zero to enable EXTAL as a channel clock input. */
    uint8_t extal_enable;
    /** Channel clock edge selector, use hal_tcu_edge_t values. */
    uint8_t clock_edge;
    /** Optional interrupt mask for this channel; use TCU_FLAG_FULL/CAPTURE/HALF(channel). */
    uint32_t interrupt_mask;
} hal_tcu_timer_config_t;

/**
 * @brief TCU capture channel configuration payload.
 * @note Capture mode supports channels 0 through 7 and uses GPIO0 as the capture input.
 */
typedef struct {
    /** TCU capture channel index, 0 through HAL_TCU_CAPTURE_CHANNEL_MAX. */
    uint8_t channel;
    /** FULL compare value, 0 through HAL_TCU_COUNTER_MAX. */
    uint32_t full_value;
    /** HALF compare value, 0 through HAL_TCU_COUNTER_MAX. */
    uint32_t half_value;
    /** Initial/current count value, 0 through HAL_TCU_COUNTER_MAX. */
    uint32_t count_value;
    /**
     * Raw TPRE prescaler value, 0 through HAL_TCU_PRESCALER_MAX.
     * TPRE 0 means no division; TPRE n > 0 divides by (n + 1) * 2.
     */
    uint32_t prescaler;
    /** Count mode selector, use hal_tcu_count_mode_t values. */
    uint8_t count_mode;
    /** Non-zero to enable EXTAL as a channel clock input. */
    uint8_t extal_enable;
    /** Channel clock edge selector, use hal_tcu_edge_t values. */
    uint8_t clock_edge;
    /**
     * Capture count field value.
     * 1 through HAL_TCU_CAPTURE_NUM_FINITE_MAX selects finite capture.
     * Greater values keep capture enabled continuously.
     */
    uint8_t capture_num;
    /** GPIO0 digital filter value, 0 through HAL_TCU_FILTER_VALUE_MAX. */
    uint16_t gpio0_filter_value;
    /**
     * Optional interrupt mask for this channel.
     * Zero lets capture_start_it() use TCU_FLAG_CAPTURE(channel).
     */
    uint32_t interrupt_mask;
} hal_tcu_capture_config_t;

/**
 * @brief TCU quadrature encoder configuration payload.
 * @note Group 0 uses channels 1/2/3 as A/B/Z; group 1 uses channels 4/5/6 as A/B/Z.
 */
typedef struct {
    /** Quadrature group selector, use hal_tcu_quadrature_group_t values. */
    uint8_t group;
    /** Initial position counter value written to the A channel. */
    uint32_t position_count_value;
    /** A-channel FULL compare value, 0 through HAL_TCU_COUNTER_MAX. */
    uint32_t position_full_value;
    /** A-channel HALF compare value, 0 through HAL_TCU_COUNTER_MAX. */
    uint32_t position_half_value;
    /** B-channel HALF compare value, 0 through HAL_TCU_COUNTER_MAX. */
    uint32_t phase_half_value;
    /** Z-channel HALF compare value, 0 through HAL_TCU_COUNTER_MAX. */
    uint32_t index_half_value;
    /**
     * B-channel raw TPRE prescaler value, 0 through HAL_TCU_PRESCALER_MAX.
     * TPRE 0 means no division; TPRE n > 0 divides by (n + 1) * 2.
     */
    uint32_t phase_prescaler;
    /** GPIO0 digital filter value for quadrature inputs, 0 through HAL_TCU_FILTER_VALUE_MAX. */
    uint16_t gpio0_filter_value;
    /** GPIO1 digital filter value for quadrature inputs, 0 through HAL_TCU_FILTER_VALUE_MAX. */
    uint16_t gpio1_filter_value;
    /**
     * Optional interrupt mask for the group.
     * Zero lets quadrature_start_it() use B/Z HALF interrupts.
     */
    uint32_t interrupt_mask;
} hal_tcu_quadrature_config_t;

/**
 * @brief TCU channel-0 ADC trigger configuration payload.
 */
typedef struct {
    /**
     * FULL compare value for ADC1 trigger.
     * Valid range is HAL_TCU_ADC_TRIGGER_VALUE_MIN through HAL_TCU_ADC_TRIGGER_VALUE_MAX.
     */
    uint32_t full_value;
    /**
     * HALF compare value for ADC0 trigger.
     * Valid range is HAL_TCU_ADC_TRIGGER_VALUE_MIN through HAL_TCU_ADC_TRIGGER_VALUE_MAX.
     */
    uint32_t half_value;
    /** Initial/current count value, 0 through HAL_TCU_COUNTER_MAX. */
    uint32_t count_value;
    /**
     * Raw TPRE prescaler value, 0 through HAL_TCU_PRESCALER_MAX.
     * TPRE 0 means no division; TPRE n > 0 divides by (n + 1) * 2.
     */
    uint32_t prescaler;
    /** Non-zero to enable ADC0 trigger from channel 0 HALF output. */
    uint8_t adc0_trigger_enable;
    /** Non-zero to enable ADC1 trigger from channel 0 FULL output. */
    uint8_t adc1_trigger_enable;
    /** Non-zero to enable EXTAL as a channel clock input. */
    uint8_t extal_enable;
    /** Channel clock edge selector, use hal_tcu_edge_t values. */
    uint8_t clock_edge;
} hal_tcu_adc_trigger_config_t;

/**
 * @brief Decoded TCU capture value.
 */
typedef struct {
    /** Captured high-level duration field, bits 15:0 of CAP_VALUE. */
    uint16_t high;
    /** Captured period field, bits 31:16 of CAP_VALUE. */
    uint16_t period;
} hal_tcu_capture_value_t;

/**
 * @brief Decoded quadrature sampled data.
 */
typedef struct {
    /** Current sampled value, bits 15:0 of the selected STORE_VALUE register. */
    uint16_t current;
    /** Previous sampled value, bits 31:16 of the selected STORE_VALUE register. */
    uint16_t previous;
} hal_tcu_quadrature_value_t;

/** @brief Forward declaration for the TCU HAL handle. */
typedef struct hal_tcu_handle hal_tcu_handle_t;

/**
 * @brief TCU generic callback type.
 * @param htcu TCU HAL handle passed by the IRQ handler.
 * @param event_mask Pending event bitmask for the callback group.
 * @note Callback functions may run in TCU IRQ context. They must not block,
 *       sleep, wait on locks, or perform heavy logging.
 */
typedef void (*hal_tcu_callback_t)(hal_tcu_handle_t *htcu, uint32_t event_mask);

/**
 * @brief TCU HAL handle.
 */
struct hal_tcu_handle {
    /** TCU register block base pointer, normally TCU. */
    tcu_regs_t *instance;
    /** Current module-level HAL runtime state. */
    hal_tcu_state_t state;
    /** Channels that have been configured by timer, capture, quadrature, or ADC-trigger APIs. */
    uint32_t configured_channel_mask;
    /** Active channel bitmask tracked by HAL. */
    uint32_t active_channel_mask;
    /** Channels currently configured for timer mode. */
    uint32_t timer_channel_mask;
    /** Channels currently configured for capture mode. */
    uint32_t capture_channel_mask;
    /** Quadrature groups currently configured by HAL. */
    uint32_t quadrature_group_mask;
    /** True when channel 0 is configured by ADC-trigger APIs. */
    bool adc_trigger_configured;
    /** Interrupt sources configured by mode-specific config APIs or hal_tcu_interrupt_enable(). */
    uint32_t configured_interrupt_mask;
    /**
     * Latched TCU HAL error bitmask, values defined by hal_tcu_error_t.
     * Successful API calls do not clear historical error flags.
     */
    uint32_t error_code;
    /** User context pointer reserved for application code. */
    void *user_data;
    /** FULL compare event callback. */
    hal_tcu_callback_t full_callback;
    /** HALF compare event callback. */
    hal_tcu_callback_t half_callback;
    /** Capture event callback. */
    hal_tcu_callback_t capture_callback;
};

/**
 * @brief Fill a timer configuration with default values.
 * @param config Timer configuration payload to initialize.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tcu_timer_config_default(hal_tcu_timer_config_t *config);

/**
 * @brief Fill a capture configuration with default values.
 * @param config Capture configuration payload to initialize.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tcu_capture_config_default(hal_tcu_capture_config_t *config);

/**
 * @brief Fill a quadrature encoder configuration with default values.
 * @param config Quadrature configuration payload to initialize.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tcu_quadrature_config_default(hal_tcu_quadrature_config_t *config);

/**
 * @brief Fill an ADC trigger configuration with default values.
 * @param config ADC trigger configuration payload to initialize.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tcu_adc_trigger_config_default(hal_tcu_adc_trigger_config_t *config);

/**
 * @brief Initialize a TCU HAL handle with default values and bind the TCU instance.
 * @param htcu TCU HAL handle to initialize.
 * @param instance TCU register block base pointer, normally TCU.
 * @return IM_OK on success, otherwise an error code.
 * @note This API only prepares the software handle. Call hal_tcu_init() to
 *       program hardware registers.
 */
error_code_t hal_tcu_handle_init(hal_tcu_handle_t *htcu, tcu_regs_t *instance);

/**
 * @brief Initialize the TCU peripheral and reset HAL runtime state.
 * @param htcu TCU HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tcu_init(hal_tcu_handle_t *htcu);

/**
 * @brief Deinitialize the TCU HAL handle and disable all HAL-managed channels and interrupts.
 * @param htcu TCU HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tcu_deinit(hal_tcu_handle_t *htcu);

/**
 * @brief Configure one TCU channel as a basic timer/counter.
 * @param htcu TCU HAL handle.
 * @param config Timer configuration payload.
 * @return IM_OK on success, IM_ERR_BUSY when the channel is active, otherwise an error code.
 */
error_code_t hal_tcu_timer_config(hal_tcu_handle_t *htcu,
                                  const hal_tcu_timer_config_t *config);

/**
 * @brief Configure one TCU channel for capture mode.
 * @param htcu TCU HAL handle.
 * @param config Capture configuration payload.
 * @return IM_OK on success, IM_ERR_BUSY when the channel is active, otherwise an error code.
 * @note Capture mode supports channels 0 through 7 and uses GPIO0 as the capture input.
 */
error_code_t hal_tcu_capture_config(hal_tcu_handle_t *htcu,
                                    const hal_tcu_capture_config_t *config);

/**
 * @brief Configure one TCU quadrature encoder group.
 * @param htcu TCU HAL handle.
 * @param config Quadrature configuration payload.
 * @return IM_OK on success, IM_ERR_BUSY when any group channel is active, otherwise an error code.
 */
error_code_t hal_tcu_quadrature_config(hal_tcu_handle_t *htcu,
                                       const hal_tcu_quadrature_config_t *config);

/**
 * @brief Configure TCU channel 0 as an ADC trigger source.
 * @param htcu TCU HAL handle.
 * @param config ADC trigger configuration payload.
 * @return IM_OK on success, IM_ERR_BUSY when channel 0 is active, otherwise an error code.
 * @note Channel 0 FULL output triggers ADC1 and HALF output triggers ADC0. When
 *       both outputs are enabled with the same compare value, ADC0 and ADC1 are
 *       triggered at the same counter value.
 */
error_code_t hal_tcu_adc_trigger_config(hal_tcu_handle_t *htcu,
                                        const hal_tcu_adc_trigger_config_t *config);

/**
 * @brief Update FULL and HALF compare values for one TCU channel.
 * @param htcu TCU HAL handle.
 * @param channel TCU channel index, 0 through HAL_TCU_CHANNEL_MAX.
 * @param full_value FULL compare value, 0 through HAL_TCU_COUNTER_MAX.
 * @param half_value HALF compare value, 0 through HAL_TCU_COUNTER_MAX.
 * @return IM_OK on success, otherwise an error code.
 * @note This API can update the compare values while the channel is running.
 */
error_code_t hal_tcu_period_set(hal_tcu_handle_t *htcu,
                                uint8_t channel,
                                uint32_t full_value,
                                uint32_t half_value);

/**
 * @brief Update the count register for one TCU channel.
 * @param htcu TCU HAL handle.
 * @param channel TCU channel index, 0 through HAL_TCU_CHANNEL_MAX.
 * @param count_value Count value, 0 through HAL_TCU_COUNTER_MAX.
 * @return IM_OK on success, otherwise an error code.
 * @note This API can update the count value while the channel is running.
 */
error_code_t hal_tcu_count_set(hal_tcu_handle_t *htcu,
                               uint8_t channel,
                               uint32_t count_value);

/**
 * @brief Read the current count value for one TCU channel.
 * @param htcu TCU HAL handle.
 * @param channel TCU channel index, 0 through HAL_TCU_CHANNEL_MAX.
 * @param count_out Output count value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tcu_count_get(const hal_tcu_handle_t *htcu,
                               uint8_t channel,
                               uint32_t *count_out);

/**
 * @brief Update the raw TPRE prescaler register value for one idle TCU channel.
 * @param htcu TCU HAL handle.
 * @param channel TCU channel index, 0 through HAL_TCU_CHANNEL_MAX.
 * @param prescaler Raw TPRE prescaler register value, 0 through HAL_TCU_PRESCALER_MAX.
 * @return IM_OK on success, IM_ERR_BUSY when the channel is active, otherwise an error code.
 * @note This parameter is not the actual divider. TPRE 0 means no division.
 *       TPRE n > 0 divides by (n + 1) * 2, and divide-by-2 is not supported by
 *       hardware. Use HAL_TCU_PRESCALER_DIV_TO_TPRE() when converting from an
 *       actual divider.
 */
error_code_t hal_tcu_prescaler_set(hal_tcu_handle_t *htcu,
                                   uint8_t channel,
                                   uint32_t prescaler);

/**
 * @brief Read the raw TPRE prescaler register value for one TCU channel.
 * @param htcu TCU HAL handle.
 * @param channel TCU channel index, 0 through HAL_TCU_CHANNEL_MAX.
 * @param prescaler_out Output raw TPRE prescaler register value.
 * @return IM_OK on success, otherwise an error code.
 * @note Use HAL_TCU_PRESCALER_TPRE_TO_DIV() to convert the returned TPRE value
 *       to the actual divider.
 */
error_code_t hal_tcu_prescaler_get(const hal_tcu_handle_t *htcu,
                                   uint8_t channel,
                                   uint32_t *prescaler_out);

/**
 * @brief Start one timer-configured TCU channel without enabling interrupts.
 * @param htcu TCU HAL handle.
 * @param channel TCU channel index, 0 through HAL_TCU_CHANNEL_MAX.
 * @return IM_OK on success, IM_ERR_NOT_READY when the channel is not in
 *         timer mode, otherwise an error code.
 * @note Use hal_tcu_timer_stop() to stop a channel started by this API.
 */
error_code_t hal_tcu_timer_start(hal_tcu_handle_t *htcu, uint8_t channel);

/**
 * @brief Start one timer-configured TCU channel and enable its configured interrupt sources.
 * @param htcu TCU HAL handle.
 * @param channel TCU channel index, 0 through HAL_TCU_CHANNEL_MAX.
 * @return IM_OK on success, IM_ERR_NOT_READY when no interrupt source is
 *         configured or the channel is not in timer mode, otherwise an error code.
 * @note Use hal_tcu_timer_stop_it() to stop a channel started by this API.
 */
error_code_t hal_tcu_timer_start_it(hal_tcu_handle_t *htcu, uint8_t channel);

/**
 * @brief Stop one timer channel without changing interrupt configuration.
 * @param htcu TCU HAL handle.
 * @param channel TCU channel index, 0 through HAL_TCU_CHANNEL_MAX.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tcu_timer_stop(hal_tcu_handle_t *htcu, uint8_t channel);

/**
 * @brief Stop one timer channel and disable its configured interrupt sources.
 * @param htcu TCU HAL handle.
 * @param channel TCU channel index, 0 through HAL_TCU_CHANNEL_MAX.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tcu_timer_stop_it(hal_tcu_handle_t *htcu, uint8_t channel);

/**
 * @brief Start one capture-configured TCU channel without enabling interrupts.
 * @param htcu TCU HAL handle.
 * @param channel TCU capture channel index, 0 through HAL_TCU_CAPTURE_CHANNEL_MAX.
 * @return IM_OK on success, IM_ERR_NOT_READY when the channel is not in
 *         capture mode, otherwise an error code.
 * @note Use hal_tcu_capture_stop() to stop a capture channel started by this API.
 */
error_code_t hal_tcu_capture_start(hal_tcu_handle_t *htcu, uint8_t channel);

/**
 * @brief Start one capture-configured TCU channel and enable capture interrupts.
 * @param htcu TCU HAL handle.
 * @param channel TCU capture channel index, 0 through HAL_TCU_CAPTURE_CHANNEL_MAX.
 * @return IM_OK on success, otherwise an error code.
 * @note If no interrupt mask was configured, this API enables TCU_FLAG_CAPTURE(channel).
 *       Use hal_tcu_capture_stop_it() to stop a capture channel started by this API.
 */
error_code_t hal_tcu_capture_start_it(hal_tcu_handle_t *htcu, uint8_t channel);

/**
 * @brief Stop one capture channel without changing interrupt configuration.
 * @param htcu TCU HAL handle.
 * @param channel TCU capture channel index, 0 through HAL_TCU_CAPTURE_CHANNEL_MAX.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tcu_capture_stop(hal_tcu_handle_t *htcu, uint8_t channel);

/**
 * @brief Stop one capture channel and disable capture interrupt sources.
 * @param htcu TCU HAL handle.
 * @param channel TCU capture channel index, 0 through HAL_TCU_CAPTURE_CHANNEL_MAX.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tcu_capture_stop_it(hal_tcu_handle_t *htcu, uint8_t channel);

/**
 * @brief Read decoded capture high-level and period values for one channel.
 * @param htcu TCU HAL handle.
 * @param channel TCU capture channel index, 0 through HAL_TCU_CAPTURE_CHANNEL_MAX.
 * @param value_out Output decoded capture value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tcu_capture_value_get(const hal_tcu_handle_t *htcu,
                                       uint8_t channel,
                                       hal_tcu_capture_value_t *value_out);

/**
 * @brief Read all capture input level bits.
 * @param htcu TCU HAL handle.
 * @param level_out Output level bitmask, bits 7:0 map to channels 0 through 7.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tcu_capture_level_get(const hal_tcu_handle_t *htcu,
                                       uint8_t *level_out);

/**
 * @brief Read one capture channel input level.
 * @param htcu TCU HAL handle.
 * @param channel TCU capture channel index, 0 through HAL_TCU_CAPTURE_CHANNEL_MAX.
 * @param level_out Output level value, 0 for low or 1 for high.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tcu_capture_channel_level_get(const hal_tcu_handle_t *htcu,
                                               uint8_t channel,
                                               uint8_t *level_out);

/**
 * @brief Start one configured quadrature group without enabling interrupts.
 * @param htcu TCU HAL handle.
 * @param group Quadrature group selector, use hal_tcu_quadrature_group_t values.
 * @return IM_OK on success, IM_ERR_NOT_READY when the group is not configured,
 *         otherwise an error code.
 * @note Use hal_tcu_quadrature_stop() to stop a quadrature group started by this API.
 */
error_code_t hal_tcu_quadrature_start(hal_tcu_handle_t *htcu, uint8_t group);

/**
 * @brief Start one configured quadrature group and enable group interrupt sources.
 * @param htcu TCU HAL handle.
 * @param group Quadrature group selector, use hal_tcu_quadrature_group_t values.
 * @return IM_OK on success, otherwise an error code.
 * @note If no interrupt mask was configured, this API enables B/Z channel HALF interrupts.
 *       Use hal_tcu_quadrature_stop_it() to stop a quadrature group started by this API.
 */
error_code_t hal_tcu_quadrature_start_it(hal_tcu_handle_t *htcu, uint8_t group);

/**
 * @brief Stop one quadrature group without changing interrupt configuration.
 * @param htcu TCU HAL handle.
 * @param group Quadrature group selector, use hal_tcu_quadrature_group_t values.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tcu_quadrature_stop(hal_tcu_handle_t *htcu, uint8_t group);

/**
 * @brief Stop one quadrature group and disable group interrupt sources.
 * @param htcu TCU HAL handle.
 * @param group Quadrature group selector, use hal_tcu_quadrature_group_t values.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tcu_quadrature_stop_it(hal_tcu_handle_t *htcu, uint8_t group);

/**
 * @brief Read the current quadrature position counter.
 * @param htcu TCU HAL handle.
 * @param group Quadrature group selector, use hal_tcu_quadrature_group_t values.
 * @param position_out Output position counter value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tcu_quadrature_position_get(const hal_tcu_handle_t *htcu,
                                             uint8_t group,
                                             uint32_t *position_out);

/**
 * @brief Read decoded quadrature AB phase position sampled value.
 * @param htcu TCU HAL handle.
 * @param group Quadrature group selector, use hal_tcu_quadrature_group_t values.
 * @param value_out Output decoded quadrature AB phase position sampled value.
 * @return IM_OK on success, otherwise an error code.
 * @note This API reads the group's A-channel STORE_VALUE register. It is
 *       intended for the group's B-channel HALF event that samples the AB
 *       phase position periodically.
 */
error_code_t hal_tcu_quadrature_position_value_get(const hal_tcu_handle_t *htcu,
                                                   uint8_t group,
                                                   hal_tcu_quadrature_value_t *value_out);

/**
 * @brief Read decoded quadrature Z phase index sampled value.
 * @param htcu TCU HAL handle.
 * @param group Quadrature group selector, use hal_tcu_quadrature_group_t values.
 * @param value_out Output decoded quadrature Z phase index sampled value.
 * @return IM_OK on success, otherwise an error code.
 * @note This API reads the group's Z-channel STORE_VALUE register. It is
 *       intended for the group's Z-channel HALF event.
 */
error_code_t hal_tcu_quadrature_index_value_get(const hal_tcu_handle_t *htcu,
                                                uint8_t group,
                                                hal_tcu_quadrature_value_t *value_out);

/**
 * @brief Start the configured ADC trigger channel.
 * @param htcu TCU HAL handle.
 * @return IM_OK on success, IM_ERR_NOT_READY when ADC trigger mode is not
 *         configured, otherwise an error code.
 * @note Use hal_tcu_adc_trigger_stop() to stop the ADC trigger channel started by this API.
 */
error_code_t hal_tcu_adc_trigger_start(hal_tcu_handle_t *htcu);

/**
 * @brief Stop the ADC trigger channel.
 * @param htcu TCU HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tcu_adc_trigger_stop(hal_tcu_handle_t *htcu);

/**
 * @brief Enable selected TCU interrupt sources.
 * @param htcu TCU HAL handle.
 * @param interrupt_mask Interrupt source bitmask; use TCU_FLAG_* helpers.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tcu_interrupt_enable(hal_tcu_handle_t *htcu, uint32_t interrupt_mask);

/**
 * @brief Disable selected TCU interrupt sources.
 * @param htcu TCU HAL handle.
 * @param interrupt_mask Interrupt source bitmask; use TCU_FLAG_* helpers.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tcu_interrupt_disable(hal_tcu_handle_t *htcu, uint32_t interrupt_mask);

/**
 * @brief Read TCU interrupt status flags.
 * @param htcu TCU HAL handle.
 * @param status_out Output interrupt status bitmask.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tcu_interrupt_status_get(const hal_tcu_handle_t *htcu,
                                          uint32_t *status_out);

/**
 * @brief Clear selected TCU interrupt status flags.
 * @param htcu TCU HAL handle.
 * @param interrupt_mask Interrupt status flags to clear; use TCU_FLAG_* helpers.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tcu_interrupt_status_clear(hal_tcu_handle_t *htcu,
                                            uint32_t interrupt_mask);

/**
 * @brief Service pending TCU interrupt sources and dispatch registered callbacks.
 * @param htcu TCU HAL handle.
 * @note This entry is intended for use by the SoC interrupt domain.
 */
void hal_tcu_irq_handler(hal_tcu_handle_t *htcu);

/**
 * @brief Register or unregister one TCU HAL callback.
 * @param htcu TCU HAL handle.
 * @param callback_id Callback selector defined by hal_tcu_callback_id_t.
 * @param callback Callback function pointer. Pass NULL to restore the default callback.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tcu_callback_register(hal_tcu_handle_t *htcu,
                                       hal_tcu_callback_id_t callback_id,
                                       hal_tcu_callback_t callback);

/**
 * @brief Dump named TCU registers with INFO log level.
 * @param htcu TCU HAL handle.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when debug helpers are
 *         disabled, otherwise an error code.
 * @note This API is compiled only when CONFIG_SDK_ENABLE_DEBUG_HELPERS and
 *       CONFIG_TCU_ENABLE_DEBUG_HELPERS are both enabled.
 */
error_code_t hal_tcu_regs_dump(const hal_tcu_handle_t *htcu);

/**
 * @brief Read the current TCU HAL module-level runtime state.
 * @param htcu TCU HAL handle.
 * @param state_out Output current module-level state.
 * @return IM_OK on success, otherwise an error code.
 * @note Channel busy/idle state is tracked separately by hal_tcu_active_channel_mask_get().
 */
error_code_t hal_tcu_state_get(const hal_tcu_handle_t *htcu,
                               hal_tcu_state_t *state_out);

/**
 * @brief Read the active TCU channel mask tracked by HAL.
 * @param htcu TCU HAL handle.
 * @return Active channel bitmask. Bits 7:0 map to channels 0 through 7.
 */
uint32_t hal_tcu_active_channel_mask_get(const hal_tcu_handle_t *htcu);

/**
 * @brief Read latched TCU HAL error flags.
 * @param htcu TCU HAL handle.
 * @return HAL_TCU_ERROR_* bitmask, or HAL_TCU_ERROR_INVALID_PARAM when htcu is invalid.
 * @note This is a latched diagnostic bitmask. Use each API return value to
 *       check the result of the current operation.
 */
uint32_t hal_tcu_error_get(const hal_tcu_handle_t *htcu);

#ifdef __cplusplus
}
#endif

#endif /* HAL_TCU_H */
