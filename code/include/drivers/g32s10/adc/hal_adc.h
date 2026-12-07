/**
 * @file hal_adc.h
 * @brief HAL APIs for ADC control.
 */
#ifndef HAL_ADC_H
#define HAL_ADC_H

#include "hal_dma.h"
#include "im_error.h"
#include "im_config.h"
#include "ll_adc.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether an ADC instance pointer is supported.
 * @param INSTANCE ADC register block pointer.
 */
#define IS_ADC_ALL_INSTANCE(INSTANCE)    ll_adc_is_instance(INSTANCE)

/** @brief Maximum channel entries accepted by one sequence config. */
#define HAL_ADC_MAX_SEQUENCE_LENGTH       ADC_MAX_SEQUENCE_LENGTH
/** @brief Maximum continuous-group entries accepted by SEQ1. */
#define HAL_ADC_MAX_GROUP_COUNT           ADC_MAX_GROUP_COUNT

/** @brief Number of ADC input channels exposed by this HAL. */
#define HAL_ADC_CHANNEL_COUNT             ADC_CHANNEL_COUNT
/** @brief Maximum ADC channel index accepted by this HAL. */
#define HAL_ADC_CHANNEL_MAX               ADC_CHANNEL_MAX
/** @brief Maximum number of channels sampled by SEQ0. */
#define HAL_ADC_SEQ0_MAX_LENGTH           ADC_SEQ0_MAX_LENGTH
/** @brief Maximum number of channels sampled by SEQ1. */
#define HAL_ADC_SEQ1_MAX_LENGTH           ADC_SEQ1_MAX_LENGTH
/** @brief Maximum number of channels sampled by SEQ2. */
#define HAL_ADC_SEQ2_MAX_LENGTH           ADC_SEQ2_MAX_LENGTH
/** @brief Maximum 12-bit ADC threshold or sample value. */
#define HAL_ADC_THRESHOLD_MAX             ADC_THRESHOLD_MAX
/** @brief Maximum ADC conversion clock divider value. */
#define HAL_ADC_CLK_DIV_MAX               ADC_CLK_DIV_MAX
/** @brief Maximum SEQ1/SEQ2 delay clock divider value. */
#define HAL_ADC_DELAY_CLK_DIV_MAX         ADC_DELAY_CLK_DIV_MAX
/** @brief Default ADC conversion clock divider. */
#define HAL_ADC_DEFAULT_CLK_DIV             (0U)
/** @brief Default SEQ1 continuous clock divider. */
#define HAL_ADC_DEFAULT_SEQ1_CONT_CLK_DIV   (0U)
/** @brief Default SEQ1 delay clock divider. */
#define HAL_ADC_DEFAULT_SEQ1_DELAY_CLK_DIV  (0U)
/** @brief Default SEQ2 delay clock divider. */
#define HAL_ADC_DEFAULT_SEQ2_DELAY_CLK_DIV  (0U)
/** @brief Default SOC extra-cycle count. */
#define HAL_ADC_DEFAULT_SOC_EXTRA_CYCLE     ((uint8_t)HAL_ADC_SOC_EXTRA_CYCLE_0)
/** @brief Default sequence priority break setting, 0 means disabled. */
#define HAL_ADC_DEFAULT_BREAK_ENABLE        (0U)
/** @brief Default SEQ0 priority. */
#define HAL_ADC_DEFAULT_SEQ0_PRIORITY       HAL_ADC_PRIORITY_HIGH
/** @brief Default SEQ1 priority. */
#define HAL_ADC_DEFAULT_SEQ1_PRIORITY       HAL_ADC_PRIORITY_LOW
/** @brief Default SEQ2 priority. */
#define HAL_ADC_DEFAULT_SEQ2_PRIORITY       HAL_ADC_PRIORITY_LOWEST
/** @brief Bitmask selecting all ADC sequences in multi-start APIs. */
#define HAL_ADC_SEQ_MASK_ALL              ADC_SEQ_MASK_ALL
/** @brief ADC sequence FSM busy-state mask. */
#define HAL_ADC_SEQ_BUSY_STATE_MASK       ADC_SEQ_BUSY_STATE_MASK
/** @brief CPU data storage rank mask for SEQ0. */
#define HAL_ADC_SEQ0_STORAGE_MASK         ADC_SEQ0_STORAGE_MASK
/** @brief CPU data storage rank mask for SEQ1 and SEQ2. */
#define HAL_ADC_SEQ_STORAGE_MASK          ADC_SEQ_STORAGE_MASK
/** @brief Maximum SEQ1 per-rank delay and group interval count. */
#define HAL_ADC_SEQ1_DELAY_MAX            ADC_SEQ1_DELAY_MAX
/** @brief Maximum SEQ2 per-rank delay count. */
#define HAL_ADC_SEQ2_DELAY_MAX            ADC_SEQ2_DELAY_MAX
/** @brief Maximum SEQ1/SEQ2 DMA read-counter value. */
#define HAL_ADC_RCNT_MAX_VALUE            ADC_RCNT_MAX_VALUE
/** @brief FIFO/DMA access granularity in bytes. */
#define HAL_ADC_DMA_UNIT_SIZE             (4U)

/** @brief Default switch for optional ADC debug helper APIs. */
#ifndef CONFIG_ADC_ENABLE_DEBUG_HELPERS
#define CONFIG_ADC_ENABLE_DEBUG_HELPERS   (0U)
#endif

/**
 * @brief Non-zero lets hal_adc_regs_dump() read FIFO registers.
 * @note Disabled by default because reading SEQ1_FIFO/SEQ2_FIFO during dump may
 *       pop FIFO data or otherwise change hardware state.
 */
#ifndef HAL_ADC_DUMP_READ_FIFO
#define HAL_ADC_DUMP_READ_FIFO            (0U)
#endif

/** @brief Bitmask selecting all supported analog-watchdog flags. */
#define HAL_ADC_AWD_FLAG_MASK             ADC_AWD_FLAG_MASK

/** @brief Build a HAL analog-watchdog channel flag for low_flags/high_flags arguments. */
#define HAL_ADC_AWD_CHANNEL_FLAG(channel) ADC_AWD_CHANNEL_FLAG(channel)
/** @brief Bitmask selecting all supported HAL analog-watchdog channel flags. */
#define HAL_ADC_AWD_CHANNEL_FLAG_ALL      ADC_AWD_CHANNEL_FLAG_ALL

/** @brief Analog-watchdog low-threshold detect selector. */
#define HAL_ADC_AWD_DETECT_LOW            ADC_AWD_DETECT_LOW
/** @brief Analog-watchdog high-threshold detect selector. */
#define HAL_ADC_AWD_DETECT_HIGH           ADC_AWD_DETECT_HIGH
/** @brief Analog-watchdog low and high threshold detect selector. */
#define HAL_ADC_AWD_DETECT_BOTH           ADC_AWD_DETECT_BOTH

/**
 * @brief ADC HAL normal callback selector.
 */
typedef enum {
    HAL_ADC_CALLBACK_SEQ0_COMPLETE = 0U,     /**< SEQ0 conversion complete callback. */
    HAL_ADC_CALLBACK_SEQ1_COMPLETE = 1U,     /**< SEQ1 conversion complete callback. */
    HAL_ADC_CALLBACK_SEQ2_COMPLETE = 2U,     /**< SEQ2 conversion complete callback. */
    HAL_ADC_CALLBACK_SEQ1_DMA_COMPLETE = 3U, /**< SEQ1 DMA complete callback. */
    HAL_ADC_CALLBACK_SEQ2_DMA_COMPLETE = 4U, /**< SEQ2 DMA complete callback. */
    HAL_ADC_CALLBACK_ERROR = 5U,             /**< ADC error callback. */
} hal_adc_callback_id_t;

/**
 * @brief ADC HAL error flag definitions.
 * @note Values are bit flags and may be ORed into hal_adc_handle_t::error_code.
 */
typedef enum {
    HAL_ADC_ERROR_NONE = 0U,                  /**< No ADC HAL error has been recorded. */
    HAL_ADC_ERROR_INVALID_PARAM = (1UL << 0U), /**< Invalid parameter error flag. */
    HAL_ADC_ERROR_EOC_TIMEOUT = (1UL << 1U),  /**< Polling timeout error flag. */
    HAL_ADC_ERROR_DATA_OVERRUN = (1UL << 2U), /**< Sequence data-overrun error flag. */
    HAL_ADC_ERROR_EVENT_OVERRUN = (1UL << 3U), /**< Sequence event-overrun error flag. */
    HAL_ADC_ERROR_PHY_EOC = (1UL << 4U),      /**< ADC PHY end-of-conversion error flag. */
    HAL_ADC_ERROR_DMA = (1UL << 5U),          /**< DMA controller setup or transfer error. */
} hal_adc_error_t;

/**
 * @brief HAL runtime state.
 */
typedef enum {
    HAL_ADC_STATE_RESET = 0, /**< ADC peripheral is not initialized. */
    HAL_ADC_STATE_READY,     /**< ADC peripheral is initialized and idle. */
    HAL_ADC_STATE_BUSY,      /**< ADC conversion or DMA transfer is running. */
    HAL_ADC_STATE_TIMEOUT,   /**< ADC polling operation timed out. */
    HAL_ADC_STATE_ERROR,     /**< ADC peripheral has recorded an error. */
} hal_adc_state_t;

/**
 * @brief ADC sequence selector.
 */
typedef enum {
    HAL_ADC_SEQUENCE_0 = 0, /**< Sequence 0 selector. */
    HAL_ADC_SEQUENCE_1 = 1, /**< Sequence 1 selector. */
    HAL_ADC_SEQUENCE_2 = 2, /**< Sequence 2 selector. */
} hal_adc_sequence_t;

/**
 * @brief ADC trigger source selector for SEQ1 and SEQ2.
 */
typedef enum {
    HAL_ADC_TRIGGER_SOFTWARE = 0, /**< Software/register trigger. */
    HAL_ADC_TRIGGER_TCU = 1,      /**< TCU trigger source. */
    HAL_ADC_TRIGGER_PWM0 = 2,     /**< PWM0 trigger source. */
    HAL_ADC_TRIGGER_PWM1 = 3,     /**< PWM1 trigger source. */
} hal_adc_trigger_t;

/**
 * @brief ADC sequence priority selector. Larger value means higher priority.
 */
typedef enum {
    HAL_ADC_PRIORITY_LOWEST = 0,  /**< Lowest sequence priority. */
    HAL_ADC_PRIORITY_LOW = 1,     /**< Low sequence priority. */
    HAL_ADC_PRIORITY_HIGH = 2,    /**< High sequence priority. */
    HAL_ADC_PRIORITY_HIGHEST = 3, /**< Highest sequence priority. */
} hal_adc_priority_t;

/**
 * @brief ADC SOC extra-cycle selector.
 * @note The hardware only supports these discrete SOC_EXT_CYCLE values.
 */
typedef enum {
    HAL_ADC_SOC_EXTRA_CYCLE_0 = ADC_SOC_EXTRA_CYCLE_0,   /**< Keep SOC high for 0 extra cycles. */
    HAL_ADC_SOC_EXTRA_CYCLE_5 = ADC_SOC_EXTRA_CYCLE_5,   /**< Keep SOC high for 5 extra cycles. */
    HAL_ADC_SOC_EXTRA_CYCLE_10 = ADC_SOC_EXTRA_CYCLE_10,  /**< Keep SOC high for 10 extra cycles. */
    HAL_ADC_SOC_EXTRA_CYCLE_15 = ADC_SOC_EXTRA_CYCLE_15,  /**< Keep SOC high for 15 extra cycles. */
    HAL_ADC_SOC_EXTRA_CYCLE_30 = ADC_SOC_EXTRA_CYCLE_30,  /**< Keep SOC high for 30 extra cycles. */
    HAL_ADC_SOC_EXTRA_CYCLE_45 = ADC_SOC_EXTRA_CYCLE_45,  /**< Keep SOC high for 45 extra cycles. */
    HAL_ADC_SOC_EXTRA_CYCLE_60 = ADC_SOC_EXTRA_CYCLE_60,  /**< Keep SOC high for 60 extra cycles. */
    HAL_ADC_SOC_EXTRA_CYCLE_210 = ADC_SOC_EXTRA_CYCLE_210, /**< Keep SOC high for 210 extra cycles. */
} hal_adc_soc_extra_cycle_t;

/**
 * @brief ADC data-ready condition selector.
 */
typedef enum {
    HAL_ADC_DRT_SEQUENCE_END = 0, /**< Data ready at sequence end. */
    HAL_ADC_DRT_GROUP_END = 1,    /**< Data ready at continuous-group end. */
    HAL_ADC_DRT_FIFO_GE_1 = 2,    /**< Data ready when FIFO count is at least 1. */
    HAL_ADC_DRT_FIFO_GE_4 = 3,    /**< Data ready when FIFO count is at least 4. */
    HAL_ADC_DRT_FIFO_GE_8 = 4,    /**< Data ready when FIFO count is at least 8. */
    HAL_ADC_DRT_FIFO_GE_16 = 5,   /**< Data ready when FIFO count is at least 16. */
    HAL_ADC_DRT_CUSTOM = 7,       /**< Data ready on custom channel mask. */
} hal_adc_drt_t;

/**
 * @brief DMA transfer mode selector used by ADC SEQ1 and SEQ2.
 */
typedef enum {
    HAL_ADC_DMA_MODE_SINGLE = 0U, /**< One finite DMA transfer. */
    HAL_ADC_DMA_MODE_CYCLIC = 1U, /**< Cyclic descriptor DMA transfer. */
} hal_adc_dma_mode_t;

/**
 * @brief Decoded ADC conversion data.
 */
typedef struct {
    /** 12-bit ADC sample value. */
    uint16_t value;
    /** Channel number embedded in the packed ADC data word. */
    uint8_t channel;
} hal_adc_data_t;

/**
 * @brief ADC global initialization payload.
 */
typedef struct {
    /** ADC conversion clock divider, 0 through HAL_ADC_CLK_DIV_MAX. */
    uint8_t adc_clk_div;
    /** SEQ1 continuous clock divider, 0 through HAL_ADC_DELAY_CLK_DIV_MAX. */
    uint32_t seq1_cont_clk_div;
    /** SEQ1 delay clock divider, 0 through HAL_ADC_DELAY_CLK_DIV_MAX. */
    uint32_t seq1_delay_clk_div;
    /** SEQ2 delay clock divider, 0 through HAL_ADC_DELAY_CLK_DIV_MAX. */
    uint32_t seq2_delay_clk_div;
    /** SOC extra cycle count; must be one of hal_adc_soc_extra_cycle_t values. */
    uint8_t soc_extra_cycle;
    /** Non-zero to enable sequence priority break mode. */
    uint8_t break_enable;
    /** SEQ0 priority. */
    hal_adc_priority_t seq0_priority;
    /** SEQ1 priority. */
    hal_adc_priority_t seq1_priority;
    /** SEQ2 priority. */
    hal_adc_priority_t seq2_priority;
} hal_adc_init_config_t;

/**
 * @brief ADC sequence configuration payload.
 */
typedef struct {
    /** Sequence to configure. */
    hal_adc_sequence_t sequence;
    /** Trigger source. SEQ0 only supports HAL_ADC_TRIGGER_SOFTWARE. */
    hal_adc_trigger_t trigger;
    /** Data-ready condition. */
    hal_adc_drt_t data_ready_type;
    /** Custom data-ready rank mask. SEQ0 uses bits 3:0, SEQ1 and SEQ2 use bits 7:0. */
    uint8_t data_ready_custom_mask;
    /** Non-zero to store channel number in conversion data. */
    uint8_t channel_number_enable;
    /** Number of channels in `channel`. Range depends on selected sequence. */
    uint8_t channel_count;
    /** Channel list. Each entry must be 0 through HAL_ADC_CHANNEL_MAX. */
    uint8_t channel[HAL_ADC_MAX_SEQUENCE_LENGTH];
    /** Per-rank delay count. Used by SEQ1 and SEQ2; ignored by SEQ0. */
    uint16_t delay_count[HAL_ADC_MAX_SEQUENCE_LENGTH];
    /** CPU data storage rank mask. Zero means store all configured ranks. */
    uint32_t storage_mask;
    /** Non-zero to include DMA configuration in this sequence config. Supported by SEQ1 and SEQ2 only. */
    uint8_t dma_enable;
    /** DMA destination buffer. Required when dma_enable is non-zero; keep it
     * valid and 4-byte aligned, and do not write it while a transfer is active. */
    void *dma_buffer;
    /** DMA destination buffer length in bytes. Must be a non-zero multiple of HAL_ADC_DMA_UNIT_SIZE. */
    uint32_t dma_len;
    /** DMA transfer mode. Used only when dma_enable is non-zero. */
    hal_adc_dma_mode_t dma_mode;
    /** Caller-owned descriptor buffer for cyclic DMA. Required for cyclic mode. */
    void *dma_desc;
    /** Descriptor capacity in dma_desc, or 0 when dma_desc is NULL. */
    uint32_t dma_desc_count;
    /** Non-zero to enable continuous group mode. Supported by SEQ1 only. */
    uint8_t continuous_enable;
    /** Number of continuous groups configured for SEQ1. */
    uint8_t group_count;
    /** SEQ1 continuous group lengths. Each configured entry must be non-zero. */
    uint8_t group_length[HAL_ADC_MAX_GROUP_COUNT];
    /** SEQ1 continuous group interval counts. */
    uint16_t group_interval[HAL_ADC_MAX_GROUP_COUNT];
} hal_adc_sequence_config_t;

/**
 * @brief ADC analog-watchdog configuration payload.
 */
typedef struct {
    /** ADC channel index, 0 through HAL_ADC_CHANNEL_MAX. */
    uint8_t channel;
    /** Low threshold, 0 through HAL_ADC_THRESHOLD_MAX. */
    uint16_t low_threshold;
    /** High threshold, 0 through HAL_ADC_THRESHOLD_MAX. */
    uint16_t high_threshold;
    /** Non-zero to enable low-threshold comparison. */
    uint8_t low_threshold_enable;
    /** Non-zero to enable high-threshold comparison. */
    uint8_t high_threshold_enable;
    /** Non-zero to enable analog-watchdog interrupt delivery. */
    uint8_t interrupt_enable;
    /** Non-zero to enable analog-watchdog fail detection. */
    uint8_t fail_enable;
} hal_adc_awd_config_t;

/** @brief Forward declaration for the ADC HAL handle. */
typedef struct hal_adc_handle hal_adc_handle_t;

/**
 * @brief ADC generic callback type.
 * @param hadc ADC HAL handle passed by the IRQ handler or caller.
 * @note Callback functions may run in ADC IRQ context. They must not block,
 *       sleep, wait on locks, or perform heavy logging.
 */
typedef void (*hal_adc_callback_t)(hal_adc_handle_t *hadc);

/**
 * @brief ADC analog-watchdog callback type.
 * @param hadc ADC HAL handle passed by the IRQ handler.
 * @param low_flags Low-threshold channel flags, bits 7:0.
 * @param high_flags High-threshold channel flags, bits 7:0 after decoding.
 * @note Callback functions may run in ADC IRQ context. They must not block,
 *       sleep, wait on locks, or perform heavy logging.
 */
typedef void (*hal_adc_awd_callback_t)(hal_adc_handle_t *hadc,
                                       uint32_t low_flags,
                                       uint32_t high_flags);

/**
 * @brief ADC HAL handle.
 */
struct hal_adc_handle {
    /** ADC register block base pointer, for example `ADC0` or `ADC1`. */
    adc_regs_t *instance;
    /** Global initialization payload used by hal_adc_init(). */
    hal_adc_init_config_t init;
    /** Current module-level HAL runtime state. */
    hal_adc_state_t state;
    /** Active sequence bitmask tracked by HAL. Bit 0, bit 1, and bit 2 map to SEQ0, SEQ1, and SEQ2. */
    uint32_t active_sequence_mask;
    /**
     * Latched ADC HAL error bitmask. Each bit is defined by hal_adc_error_t,
     * for example HAL_ADC_ERROR_EOC_TIMEOUT or HAL_ADC_ERROR_DATA_OVERRUN.
     */
    uint32_t error_code;

    /** SEQ0 conversion complete callback. */
    hal_adc_callback_t seq0_complete_callback;
    /** SEQ1 conversion complete callback. */
    hal_adc_callback_t seq1_complete_callback;
    /** SEQ2 conversion complete callback. */
    hal_adc_callback_t seq2_complete_callback;
    /** SEQ1 DMA complete callback. */
    hal_adc_callback_t seq1_dma_complete_callback;
    /** SEQ2 DMA complete callback. */
    hal_adc_callback_t seq2_dma_complete_callback;
    /** Analog-watchdog callback. */
    hal_adc_awd_callback_t awd_callback;
    /** Error callback. */
    hal_adc_callback_t error_callback;
    /** Caller-owned context pointer. The HAL stores but does not interpret it. */
    void *user_data;

    /** HAL-owned SEQ1 DMA handle. Descriptor storage remains caller-owned. */
    hal_dma_handle_t seq1_dma;
    /** HAL-owned SEQ2 DMA handle. Descriptor storage remains caller-owned. */
    hal_dma_handle_t seq2_dma;
    /** SEQ1 DMA destination buffer from the current sequence configuration. */
    void *seq1_dma_buffer;
    /** SEQ1 DMA destination buffer length in bytes. */
    uint32_t seq1_dma_len;
    /** Non-zero when SEQ1 DMA transfer is running through this HAL. */
    uint8_t seq1_dma_active;
    /** SEQ1 DMA transfer mode from the current sequence configuration. */
    hal_adc_dma_mode_t seq1_dma_mode;
    /** SEQ2 DMA destination buffer from the current sequence configuration. */
    void *seq2_dma_buffer;
    /** SEQ2 DMA destination buffer length in bytes. */
    uint32_t seq2_dma_len;
    /** Non-zero when SEQ2 DMA transfer is running through this HAL. */
    uint8_t seq2_dma_active;
    /** SEQ2 DMA transfer mode from the current sequence configuration. */
    hal_adc_dma_mode_t seq2_dma_mode;
};

/**
 * @brief Fill ADC global initialization payload with SDK default values.
 * @param init ADC initialization payload to fill.
 * @return IM_OK on success, otherwise an error code.
 * @note The caller can override fields in `init` before calling hal_adc_init().
 */
error_code_t hal_adc_init_config_default(hal_adc_init_config_t *init);

/**
 * @brief Initialize an ADC HAL handle with default values and bind an ADC instance.
 * @param hadc ADC HAL handle to initialize.
 * @param instance ADC register block base pointer, for example `ADC0` or `ADC1`.
 * @return IM_OK on success, otherwise an error code.
 * @note This API only prepares the software handle. Call hal_adc_init() to program hardware registers.
 */
error_code_t hal_adc_handle_init(hal_adc_handle_t *hadc,
                                 adc_regs_t *instance);

/**
 * @brief Initialize one ADC peripheral from `hadc->init`.
 * @param hadc ADC HAL handle. `instance` must be `ADC0` or `ADC1`.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_adc_init(hal_adc_handle_t *hadc);

/**
 * @brief Deinitialize one ADC peripheral and disable its PHY path.
 * @param hadc ADC HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_adc_deinit(hal_adc_handle_t *hadc);

/**
 * @brief Configure ADC clock dividers.
 * @param hadc ADC HAL handle.
 * @param adc_clk_div ADC conversion clock divider, 0 through HAL_ADC_CLK_DIV_MAX.
 * @param seq1_cont_clk_div SEQ1 continuous clock divider.
 * @param seq1_delay_clk_div SEQ1 delay clock divider.
 * @param seq2_delay_clk_div SEQ2 delay clock divider.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_adc_clock_config(hal_adc_handle_t *hadc,
                                  uint8_t adc_clk_div,
                                  uint32_t seq1_cont_clk_div,
                                  uint32_t seq1_delay_clk_div,
                                  uint32_t seq2_delay_clk_div);

/**
 * @brief Configure sequence priorities and break mode.
 * @param hadc ADC HAL handle.
 * @param seq0_priority SEQ0 priority.
 * @param seq1_priority SEQ1 priority.
 * @param seq2_priority SEQ2 priority.
 * @param break_enable Non-zero to enable priority break mode.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_adc_priority_config(hal_adc_handle_t *hadc,
                                     hal_adc_priority_t seq0_priority,
                                     hal_adc_priority_t seq1_priority,
                                     hal_adc_priority_t seq2_priority,
                                     uint8_t break_enable);

/**
 * @brief Configure the ADC SOC extra-cycle field.
 * @param hadc ADC HAL handle.
 * @param cycle Extra cycle count; must be one of hal_adc_soc_extra_cycle_t values.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_adc_soc_extra_cycle_config(hal_adc_handle_t *hadc,
                                            uint8_t cycle);

/**
 * @brief Configure one ADC conversion sequence.
 * @param hadc ADC HAL handle.
 * @param config Sequence configuration payload.
 * @return IM_OK on success, IM_ERR_BUSY when the sequence is active, otherwise an error code.
 * @note SEQ0 supports software trigger only and does not support DMA or continuous mode.
 * @note SEQ2 does not support continuous mode. Continuous group mode is SEQ1-only.
 * @note When config->dma_enable is non-zero, this API stores the DMA transfer
 *       configuration and binds the DMA channel/descriptor storage. The
 *       transfer is started automatically by hal_adc_start() or
 *       hal_adc_start_multi() before the ADC trigger is issued.
 */
error_code_t hal_adc_sequence_config(hal_adc_handle_t *hadc,
                                     const hal_adc_sequence_config_t *config);

/**
 * @brief Disable CPU data storage for selected SEQ1/SEQ2 ranks.
 * @param hadc ADC HAL handle.
 * @param adc_sequence Sequence selector. Only HAL_ADC_SEQUENCE_1 and HAL_ADC_SEQUENCE_2 are valid.
 * @param unstorage_mask Rank bitmask to exclude from CPU data storage, valid bits 7:0.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_adc_sequence_unstorage_config(const hal_adc_handle_t *hadc,
                                               uint32_t adc_sequence,
                                               uint8_t unstorage_mask);

/**
 * @brief Start one ADC sequence by software trigger.
 * @param hadc ADC HAL handle.
 * @param adc_sequence Sequence selector.
 * @return IM_OK on success, IM_ERR_BUSY when the sequence is active,
 *         IM_ERR_UNSUPPORTED when the sequence trigger is not software,
 *         otherwise an error code.
 * @note This API writes the ADC start bit and is only valid for
 *       HAL_ADC_TRIGGER_SOFTWARE sequences.
 * @note If the selected sequence has DMA enabled by hal_adc_sequence_config(),
 *       this API starts the DMA transfer before issuing the ADC trigger.
 */
error_code_t hal_adc_start(hal_adc_handle_t *hadc,
                           uint32_t adc_sequence);

/**
 * @brief Start multiple software-trigger ADC sequences at the same time.
 * @param hadc ADC HAL handle.
 * @param sequence_mask Bitmask where bit 0 selects SEQ0, bit 1 selects SEQ1, and bit 2 selects SEQ2.
 * @return IM_OK on success, IM_ERR_BUSY when any selected sequence is active,
 *         IM_ERR_UNSUPPORTED when any selected sequence trigger is not software,
 *         otherwise an error code.
 * @note This API writes ADC start bits and is only valid for
 *       HAL_ADC_TRIGGER_SOFTWARE sequences.
 * @note For selected sequences that have DMA enabled by hal_adc_sequence_config(),
 *       this API starts their DMA transfers before issuing the ADC trigger.
 */
error_code_t hal_adc_start_multi(hal_adc_handle_t *hadc,
                                 uint32_t sequence_mask);

/**
 * @brief Stop one ADC sequence by issuing a sequence reset.
 * @param hadc ADC HAL handle.
 * @param adc_sequence Sequence selector.
 * @return IM_OK on success, otherwise an error code.
 * @note This API stops the current sequence/DMA transfer but keeps the
 *       sequence and DMA configuration for a later hal_adc_start().
 * @note Once this returns, the DMA destination buffer has been refreshed by
 *       the HAL cache maintenance and can be read by the caller.
 */
error_code_t hal_adc_stop(hal_adc_handle_t *hadc,
                          uint32_t adc_sequence);

/**
 * @brief Stop multiple ADC sequences by issuing sequence resets.
 * @param hadc ADC HAL handle.
 * @param sequence_mask Bitmask where bit 0 selects SEQ0, bit 1 selects SEQ1, and bit 2 selects SEQ2.
 * @return IM_OK on success, otherwise an error code.
 * @note This API stops current sequence/DMA transfers but keeps the selected
 *       sequence and DMA configuration for a later hal_adc_start_multi().
 * @note Once this returns, each stopped sequence's DMA destination buffer has
 *       been refreshed by the HAL cache maintenance and can be read.
 */
error_code_t hal_adc_stop_multi(hal_adc_handle_t *hadc,
                                uint32_t sequence_mask);

/**
 * @brief Poll until one ADC sequence reports data ready or an error.
 * @param hadc ADC HAL handle.
 * @param adc_sequence Sequence selector.
 * @param timeout_us Timeout in microseconds. Zero returns timeout immediately.
 * @return IM_OK on data ready, IM_ERR_TIMEOUT on timeout, otherwise an error code.
 * @note `timeout_us` requires the SDK systick time base to be initialized.
 */
error_code_t hal_adc_poll_for_conversion(hal_adc_handle_t *hadc,
                                         uint32_t adc_sequence,
                                         uint32_t timeout_us);

/**
 * @brief Read decoded conversion data from one sequence CPU data registers.
 * @param hadc ADC HAL handle.
 * @param adc_sequence Sequence selector.
 * @param data_out Output decoded data buffer.
 * @param length Number of entries available in `data_out`.
 * @return IM_OK on success, otherwise an error code.
 * @note This function does not check the data-ready status flag before reading data.
 * @note The caller must first confirm conversion completion through
 *       hal_adc_poll_for_conversion(), an ADC interrupt status, or a DMA completion event.
 * @note Calling this function before the selected sequence is ready may return stale or invalid data.
 * @note This function clears the data-ready status flag for the selected sequence after reading data.
 */
error_code_t hal_adc_data_get(const hal_adc_handle_t *hadc,
                              uint32_t adc_sequence,
                              hal_adc_data_t *data_out,
                              uint32_t length);

/**
 * @brief Read one ADC sample value by sequence rank.
 * @param hadc ADC HAL handle.
 * @param adc_sequence Sequence selector.
 * @param rank Rank index in the selected sequence.
 * @param value_out Output 12-bit sample value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_adc_value_get(const hal_adc_handle_t *hadc,
                               uint32_t adc_sequence,
                               uint8_t rank,
                               uint32_t *value_out);

/**
 * @brief Sample one channel with SEQ0 in polling mode and return its value.
 * @param hadc ADC HAL handle.
 * @param channel ADC channel index, 0 through HAL_ADC_CHANNEL_MAX.
 * @param value_out Output 12-bit sample value.
 * @param timeout_us Timeout in microseconds while waiting for conversion completion.
 * @return IM_OK on success, otherwise an error code.
 * @note `timeout_us` requires the SDK systick time base to be initialized.
 */
error_code_t hal_adc_channel_value_get(hal_adc_handle_t *hadc,
                                       uint8_t channel,
                                       uint32_t *value_out,
                                       uint32_t timeout_us);

/**
 * @brief Start one software-trigger sequence and enable its completion interrupts.
 * @param hadc ADC HAL handle.
 * @param adc_sequence Sequence selector.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when the sequence trigger is
 *         not software, otherwise an error code.
 * @note This API is the single-sequence front-end of hal_adc_start_multi_it(),
 *       so the sequence trigger must be HAL_ADC_TRIGGER_SOFTWARE.
 * @note If the sequence has DMA enabled by hal_adc_sequence_config(), this API
 *       enables DMA-complete and ADC error interrupts. Otherwise it enables the
 *       normal sequence data-ready/end/error interrupts.
 */
error_code_t hal_adc_start_it(hal_adc_handle_t *hadc,
                              uint32_t adc_sequence);

/**
 * @brief Start multiple software-trigger sequences and enable their completion interrupts.
 * @param hadc ADC HAL handle.
 * @param sequence_mask Bitmask where bit 0 selects SEQ0, bit 1 selects SEQ1, and bit 2 selects SEQ2.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when any selected sequence
 *         trigger is not software, otherwise an error code.
 * @note For selected DMA-enabled sequences, this API enables DMA-complete and
 *       ADC error interrupts. For selected non-DMA sequences, it enables normal
 *       sequence data-ready/end/error interrupts.
 */
error_code_t hal_adc_start_multi_it(hal_adc_handle_t *hadc,
                                    uint32_t sequence_mask);

/**
 * @brief Stop multiple sequences and disable the interrupts selected by hal_adc_start_multi_it().
 * @param hadc ADC HAL handle.
 * @param sequence_mask Bitmask where bit 0 selects SEQ0, bit 1 selects SEQ1, and bit 2 selects SEQ2.
 * @return IM_OK on success, otherwise an error code.
 * @note If any active sequence remains after this call, the shared ADC error interrupt stays enabled.
 * @note This API keeps the selected sequence and DMA configuration.
 */
error_code_t hal_adc_stop_multi_it(hal_adc_handle_t *hadc,
                                   uint32_t sequence_mask);

/**
 * @brief Stop one sequence and disable the interrupts selected by hal_adc_start_it().
 * @param hadc ADC HAL handle.
 * @param adc_sequence Sequence selector.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_adc_stop_it(hal_adc_handle_t *hadc,
                             uint32_t adc_sequence);

/**
 * @brief Service one ADC interrupt source group.
 * @param hadc ADC HAL handle.
 * @note This entry is intended for use by the SoC interrupt domain.
 */
void hal_adc_irq_handler(hal_adc_handle_t *hadc);

/**
 * @brief Register or unregister one ADC HAL normal callback.
 * @param hadc ADC HAL handle.
 * @param callback_id Callback selector defined by hal_adc_callback_id_t.
 * @param callback Normal callback function pointer. Pass NULL to restore the default callback.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_adc_callback_register(hal_adc_handle_t *hadc,
                                       hal_adc_callback_id_t callback_id,
                                       hal_adc_callback_t callback);

/**
 * @brief Register or unregister the ADC analog-watchdog callback.
 * @param hadc ADC HAL handle.
 * @param callback Analog-watchdog callback function pointer. Pass NULL to restore the default callback.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_adc_awd_callback_register(hal_adc_handle_t *hadc,
                                           hal_adc_awd_callback_t callback);

/**
 * @brief Read the DMA read counter for one DMA-capable sequence.
 * @param hadc ADC HAL handle.
 * @param adc_sequence Sequence selector. Only HAL_ADC_SEQUENCE_1 and HAL_ADC_SEQUENCE_2 are valid.
 * @param counter_out Output DMA read counter value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_adc_dma_read_counter_get(const hal_adc_handle_t *hadc,
                                          uint32_t adc_sequence,
                                          uint32_t *counter_out);

/**
 * @brief Configure analog-watchdog thresholds and optional interrupt/fail detection.
 * @param hadc ADC HAL handle.
 * @param config Analog-watchdog configuration payload.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_adc_awd_config(const hal_adc_handle_t *hadc,
                                const hal_adc_awd_config_t *config);

/**
 * @brief Set analog-watchdog low and high thresholds for one channel.
 * @param hadc ADC HAL handle.
 * @param channel ADC channel index, 0 through HAL_ADC_CHANNEL_MAX.
 * @param low_threshold Low threshold, 0 through HAL_ADC_THRESHOLD_MAX.
 * @param high_threshold High threshold, 0 through HAL_ADC_THRESHOLD_MAX.
 * @return IM_OK on success, otherwise an error code.
 * @note This API only updates threshold values. It does not change low/high
 *       threshold enable, interrupt enable, or fail enable state.
 */
error_code_t hal_adc_awd_threshold_set(const hal_adc_handle_t *hadc,
                                       uint8_t channel,
                                       uint16_t low_threshold,
                                       uint16_t high_threshold);

/**
 * @brief Enable analog-watchdog low and/or high threshold comparison for one channel.
 * @param hadc ADC HAL handle.
 * @param channel ADC channel index, 0 through HAL_ADC_CHANNEL_MAX.
 * @param detect_mask HAL_ADC_AWD_DETECT_* selector mask.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_adc_awd_enable(const hal_adc_handle_t *hadc,
                                uint8_t channel,
                                uint32_t detect_mask);

/**
 * @brief Disable analog-watchdog low and/or high threshold comparison for one channel.
 * @param hadc ADC HAL handle.
 * @param channel ADC channel index, 0 through HAL_ADC_CHANNEL_MAX.
 * @param detect_mask HAL_ADC_AWD_DETECT_* selector mask.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_adc_awd_disable(const hal_adc_handle_t *hadc,
                                 uint8_t channel,
                                 uint32_t detect_mask);

/**
 * @brief Read analog-watchdog status flags.
 * @param hadc ADC HAL handle.
 * @param low_flags_out Output low-threshold channel flags; use HAL_ADC_AWD_CHANNEL_FLAG() or HAL_ADC_AWD_CHANNEL_FLAG_ALL.
 * @param high_flags_out Output high-threshold channel flags after decoding; use HAL_ADC_AWD_CHANNEL_FLAG() or HAL_ADC_AWD_CHANNEL_FLAG_ALL.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_adc_awd_status_get(const hal_adc_handle_t *hadc,
                                    uint32_t *low_flags_out,
                                    uint32_t *high_flags_out);

/**
 * @brief Clear analog-watchdog status flags.
 * @param hadc ADC HAL handle.
 * @param low_flags Low-threshold channel flags to clear; use HAL_ADC_AWD_CHANNEL_FLAG() or HAL_ADC_AWD_CHANNEL_FLAG_ALL.
 * @param high_flags High-threshold channel flags to clear before encoding; use HAL_ADC_AWD_CHANNEL_FLAG() or HAL_ADC_AWD_CHANNEL_FLAG_ALL.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_adc_awd_status_clear(const hal_adc_handle_t *hadc,
                                      uint32_t low_flags,
                                      uint32_t high_flags);

/**
 * @brief Enable analog-watchdog fail detection for one channel.
 * @param hadc ADC HAL handle.
 * @param channel ADC channel index, 0 through HAL_ADC_CHANNEL_MAX.
 * @param detect_mask HAL_ADC_AWD_DETECT_* selector mask.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_adc_awd_fail_enable(const hal_adc_handle_t *hadc,
                                     uint8_t channel,
                                     uint32_t detect_mask);

/**
 * @brief Disable analog-watchdog fail detection for one channel.
 * @param hadc ADC HAL handle.
 * @param channel ADC channel index, 0 through HAL_ADC_CHANNEL_MAX.
 * @param detect_mask HAL_ADC_AWD_DETECT_* selector mask.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_adc_awd_fail_disable(const hal_adc_handle_t *hadc,
                                      uint8_t channel,
                                      uint32_t detect_mask);

/**
 * @brief Dump all named ADC registers with INFO log level.
 * @param hadc ADC HAL handle.
 * @return IM_OK on success, otherwise an error code.
 * @note The log name is selected from `hadc->instance` as ADC0 or ADC1.
 * @note The target ADC bus/clock must be accessible before this function reads it.
 * @note SEQ1_FIFO/SEQ2_FIFO are skipped by default because reading FIFO registers
 *       may pop data or otherwise change hardware state. Define
 *       HAL_ADC_DUMP_READ_FIFO to 1U only when destructive FIFO reads are expected.
 */
error_code_t hal_adc_regs_dump(const hal_adc_handle_t *hadc);

/**
 * @brief Read the current ADC HAL module-level runtime state.
 * @param hadc ADC HAL handle.
 * @param state_out Output current module-level state.
 * @return IM_OK on success, otherwise an error code.
 * @note Sequence busy/idle state is tracked separately by hal_adc_active_sequence_mask_get().
 */
error_code_t hal_adc_state_get(const hal_adc_handle_t *hadc,
                               hal_adc_state_t *state_out);

/**
 * @brief Read the active ADC sequence mask tracked by HAL.
 * @param hadc ADC HAL handle.
 * @return Active sequence bitmask. Bit 0, bit 1, and bit 2 map to SEQ0, SEQ1, and SEQ2.
 */
uint32_t hal_adc_active_sequence_mask_get(const hal_adc_handle_t *hadc);

/**
 * @brief Read latched ADC HAL error flags.
 * @param hadc ADC HAL handle.
 * @return HAL_ADC_ERROR_* bitmask, or HAL_ADC_ERROR_INVALID_PARAM when `hadc` is invalid.
 */
uint32_t hal_adc_error_get(const hal_adc_handle_t *hadc);

#ifdef __cplusplus
}
#endif

#endif /* HAL_ADC_H */
