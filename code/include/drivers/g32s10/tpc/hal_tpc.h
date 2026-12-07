/**
 * @file hal_tpc.h
 * @brief HAL APIs for G32S10 TPC print-head, heat, latch, motor, and sync flows.
 */
#ifndef HAL_TPC_H
#define HAL_TPC_H

#include "hal_dma.h"
#include "im_config.h"
#include "im_error.h"
#include "im_types.h"
#include "ll_tpc.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Check whether a TPC instance pointer is supported. */
#define IS_TPC_ALL_INSTANCE(INSTANCE)              ll_tpc_is_instance(INSTANCE)

/** @brief Maximum print-head shift channel count accepted by this HAL. */
#define HAL_TPC_SHIFT_CHANNEL_MAX                  TPC_SHIFT_CHANNEL_MAX
/** @brief Maximum heat channel count accepted by this HAL. */
#define HAL_TPC_HEAT_CHANNEL_MAX                   TPC_HEAT_CHANNEL_MAX
/** @brief Number of TPC motor controllers. */
#define HAL_TPC_MOTOR_COUNT                        TPC_MOTOR_COUNT
/** @brief Maximum motor output channel count accepted by this HAL. */
#define HAL_TPC_MOTOR_CHANNEL_COUNT                TPC_MOTOR_CHANNEL_COUNT
/** @brief Maximum motor output channel index accepted by this HAL. */
#define HAL_TPC_MOTOR_CHANNEL_MAX                  TPC_MOTOR_CHANNEL_MAX
/** @brief Maximum motor repeat-step count accepted by this HAL. */
#define HAL_TPC_MOTOR_REPEAT_STEP_MAX              TPC_MOTOR_REPEAT_STEP_MAX
/** @brief Maximum 24-bit cycle count accepted by shift/latch/heat cycle registers. */
#define HAL_TPC_CYCLE_24BIT_MAX                    TPC_COUNTER_24BIT_MAX
/** @brief Maximum valid WDT clock divider encoding; encodings 6 and 7 are reserved. */
#define HAL_TPC_WDT_CLOCK_DIV_MAX                  (5U)
/** @brief Maximum shift setup/hold cycle field value accepted by this HAL. */
#define HAL_TPC_SHIFT_SETUP_HOLD_CYCLE_MAX         (3U)
/** @brief FIFO/DMA access granularity in bytes. */
#define HAL_TPC_DMA_UNIT_SIZE                      (4U)
/** @brief Number of software modules tracked by this HAL. */
#define HAL_TPC_MODULE_COUNT                       (6U)
/** @brief Number of callback slots exposed by this HAL. */
#define HAL_TPC_CALLBACK_COUNT                     (7U)
/** @brief Bitmask selecting all supported TPC interrupt sources. */
#define HAL_TPC_INTERRUPT_MASK_ALL                 (TPC_INT_PRINT_HEAD_FINISH | \
                                                    TPC_INT_SHIFT_FINISH | \
                                                    TPC_INT_LATCH_FINISH | \
                                                    TPC_INT_HEAT_FINISH | \
                                                    TPC_INT_SHIFT_FIFO_UNDER_RUN | \
                                                    TPC_INT_HEAT_FIFO_UNDER_RUN | \
                                                    TPC_INT_HEAT_OVERTIME | \
                                                    TPC_INT_MOTOR0_FINISH | \
                                                    TPC_INT_MOTOR0_START_STEP | \
                                                    TPC_INT_MOTOR0_REPEAT_STEP | \
                                                    TPC_INT_MOTOR0_FIFO_UNDER_RUN | \
                                                    TPC_INT_MOTOR0_OVERTIME | \
                                                    TPC_INT_MOTOR1_FINISH | \
                                                    TPC_INT_MOTOR1_START_STEP | \
                                                    TPC_INT_MOTOR1_REPEAT_STEP | \
                                                    TPC_INT_MOTOR1_FIFO_UNDER_RUN | \
                                                    TPC_INT_MOTOR1_OVERTIME | \
                                                    TPC_INT_AUTO_ALIGN_FINISH | \
                                                    TPC_INT_AUTO_ALIGN_ERROR | \
                                                    TPC_INT_WDT_HALF | \
                                                    TPC_INT_WDT_FULL)

/** @brief Default switch for optional TPC debug helper APIs. */
#ifndef CONFIG_TPC_ENABLE_DEBUG_HELPERS
#define CONFIG_TPC_ENABLE_DEBUG_HELPERS            (0U)
#endif

/** @brief TPC HAL callback selector. */
typedef enum {
    HAL_TPC_CALLBACK_SHIFT = 0U,       /**< Shift finish or error callback. */
    HAL_TPC_CALLBACK_LATCH = 1U,       /**< Latch finish callback. */
    HAL_TPC_CALLBACK_HEAT = 2U,        /**< Heat finish or error callback. */
    HAL_TPC_CALLBACK_MOTOR0 = 3U,      /**< Motor0 finish/repeat-step/error callback. */
    HAL_TPC_CALLBACK_MOTOR1 = 4U,      /**< Motor1 finish/repeat-step/error callback. */
    HAL_TPC_CALLBACK_SYNC = 5U,        /**< Print-head/sync finish or auto-align error callback. */
    HAL_TPC_CALLBACK_WDT = 6U,         /**< WDT half/full callback. */
} hal_tpc_callback_id_t;

/** @brief TPC HAL event flags delivered to callbacks. */
#define HAL_TPC_EVENT_NONE                         (0U)
#define HAL_TPC_EVENT_SHIFT_FINISH                 TPC_INT_SHIFT_FINISH
#define HAL_TPC_EVENT_LATCH_FINISH                 TPC_INT_LATCH_FINISH
#define HAL_TPC_EVENT_HEAT_FINISH                  TPC_INT_HEAT_FINISH
#define HAL_TPC_EVENT_PRINT_HEAD_FINISH            TPC_INT_PRINT_HEAD_FINISH
#define HAL_TPC_EVENT_MOTOR0_FINISH                TPC_INT_MOTOR0_FINISH
#define HAL_TPC_EVENT_MOTOR0_START_STEP            TPC_INT_MOTOR0_START_STEP
#define HAL_TPC_EVENT_MOTOR0_REPEAT_STEP           TPC_INT_MOTOR0_REPEAT_STEP
#define HAL_TPC_EVENT_MOTOR1_FINISH                TPC_INT_MOTOR1_FINISH
#define HAL_TPC_EVENT_MOTOR1_START_STEP            TPC_INT_MOTOR1_START_STEP
#define HAL_TPC_EVENT_MOTOR1_REPEAT_STEP           TPC_INT_MOTOR1_REPEAT_STEP
#define HAL_TPC_EVENT_AUTO_ALIGN_FINISH            TPC_INT_AUTO_ALIGN_FINISH
#define HAL_TPC_EVENT_WDT_HALF                     TPC_INT_WDT_HALF
#define HAL_TPC_EVENT_WDT_FULL                     TPC_INT_WDT_FULL
#define HAL_TPC_EVENT_SHIFT_FIFO_UNDERRUN           TPC_INT_SHIFT_FIFO_UNDER_RUN
#define HAL_TPC_EVENT_HEAT_FIFO_UNDERRUN            TPC_INT_HEAT_FIFO_UNDER_RUN
#define HAL_TPC_EVENT_HEAT_OVERTIME                 TPC_INT_HEAT_OVERTIME
#define HAL_TPC_EVENT_MOTOR0_FIFO_UNDERRUN          TPC_INT_MOTOR0_FIFO_UNDER_RUN
#define HAL_TPC_EVENT_MOTOR0_OVERTIME               TPC_INT_MOTOR0_OVERTIME
#define HAL_TPC_EVENT_MOTOR1_FIFO_UNDERRUN          TPC_INT_MOTOR1_FIFO_UNDER_RUN
#define HAL_TPC_EVENT_MOTOR1_OVERTIME               TPC_INT_MOTOR1_OVERTIME
#define HAL_TPC_EVENT_SHIFT_ERROR                  HAL_TPC_EVENT_SHIFT_FIFO_UNDERRUN
#define HAL_TPC_EVENT_HEAT_ERROR                   (HAL_TPC_EVENT_HEAT_FIFO_UNDERRUN | \
                                                    HAL_TPC_EVENT_HEAT_OVERTIME)
#define HAL_TPC_EVENT_MOTOR0_ERROR                 (HAL_TPC_EVENT_MOTOR0_FIFO_UNDERRUN | \
                                                    HAL_TPC_EVENT_MOTOR0_OVERTIME)
#define HAL_TPC_EVENT_MOTOR1_ERROR                 (HAL_TPC_EVENT_MOTOR1_FIFO_UNDERRUN | \
                                                    HAL_TPC_EVENT_MOTOR1_OVERTIME)
#define HAL_TPC_EVENT_SYNC_ERROR                   TPC_INT_AUTO_ALIGN_ERROR

/** @brief HAL module runtime state. */
typedef enum {
    HAL_TPC_STATE_RESET = 0,
    HAL_TPC_STATE_READY,
    HAL_TPC_STATE_BUSY,
} hal_tpc_state_t;

/** @brief TPC submodule selector used by status helpers. */
typedef enum {
    HAL_TPC_MODULE_SHIFT = 0U,
    HAL_TPC_MODULE_LATCH = 1U,
    HAL_TPC_MODULE_HEAT = 2U,
    HAL_TPC_MODULE_MOTOR0 = 3U,
    HAL_TPC_MODULE_MOTOR1 = 4U,
    HAL_TPC_MODULE_SYNC = 5U,
} hal_tpc_module_t;

/** @brief DMA transfer mode selector used by TPC start APIs. */
typedef enum {
    HAL_TPC_DMA_MODE_SINGLE = 0U,
    HAL_TPC_DMA_MODE_CYCLIC = 1U,
} hal_tpc_dma_mode_t;

/** @brief DMA stop policy selector used before TPC hardware cleanup. */
typedef enum {
    HAL_TPC_STOP_MODE_NORMAL = 0U,    /**< Stop DMA after the current transfer when supported. */
    HAL_TPC_STOP_MODE_QUICK = 1U,     /**< Stop DMA immediately. */
} hal_tpc_stop_mode_t;

/** @brief Shift endian selector. */
typedef enum {
    HAL_TPC_SHIFT_ENDIAN_BIG = TPC_SHIFT_ENDIAN_BIG,
    HAL_TPC_SHIFT_ENDIAN_LITTLE = TPC_SHIFT_ENDIAN_LITTLE,
} hal_tpc_shift_endian_t;

/** @brief Shift SPI polarity selector. */
typedef enum {
    HAL_TPC_SHIFT_SPI_POLARITY_IDLE_LOW = TPC_SHIFT_SPI_POLARITY_IDLE_LOW,
    HAL_TPC_SHIFT_SPI_POLARITY_IDLE_HIGH = TPC_SHIFT_SPI_POLARITY_IDLE_HIGH,
} hal_tpc_shift_spi_polarity_t;

/** @brief Shift SPI phase selector. */
typedef enum {
    HAL_TPC_SHIFT_SPI_PHASE_FIRST_EDGE = TPC_SHIFT_SPI_PHASE_FIRST_EDGE,
    HAL_TPC_SHIFT_SPI_PHASE_SECOND_EDGE = TPC_SHIFT_SPI_PHASE_SECOND_EDGE,
} hal_tpc_shift_spi_phase_t;

/** @brief Generic output level selector. */
typedef enum {
    HAL_TPC_LEVEL_LOW = 0U,
    HAL_TPC_LEVEL_HIGH = 1U,
} hal_tpc_level_t;

/** @brief Trigger source selected after one heat data unit. */
typedef enum {
    HAL_TPC_HEAT_NEXT_TRIGGER_MOTOR = 0U,
    HAL_TPC_HEAT_NEXT_TRIGGER_LATCH = 1U,
} hal_tpc_heat_next_trigger_t;

/** @brief Heat-channel output state encoded in one heat data word. */
typedef enum {
    HAL_TPC_HEAT_OUTPUT_DISABLE = 0U,
    HAL_TPC_HEAT_OUTPUT_ENABLE = 1U,
} hal_tpc_heat_output_t;

/** @brief Forward declaration for the TPC HAL handle. */
typedef struct hal_tpc_handle hal_tpc_handle_t;

/**
 * @brief TPC generic callback type.
 * @param htpc TPC HAL handle passed by the IRQ/DMA path.
 * @param event_mask HAL_TPC_EVENT_* bitmask.
 * @note Callbacks may run in IRQ context. They must not block or perform slow work.
 *       Use hal_tpc_handle_t::user_data for application context.
 */
typedef void (*hal_tpc_callback_t)(hal_tpc_handle_t *htpc, uint32_t event_mask);

/** @brief Shift configuration payload. */
typedef struct {
    uint8_t idle_level;          /**< Idle data output level, use hal_tpc_level_t. */
    uint8_t endian;              /**< Shift endian selector, use hal_tpc_shift_endian_t. */
    uint8_t spi_polarity;        /**< SPI clock polarity selector. */
    uint8_t spi_phase;           /**< SPI clock phase selector. */
    uint8_t setup_cycle;         /**< Setup cycle field, 0 through 3. */
    uint8_t hold_cycle;          /**< Hold cycle field, 0 through 3. */
    uint8_t channel_count;       /**< Print-head shift channel count, 1 through 16. */
    uint8_t data_invert;         /**< Non-zero to invert shift data. */
    uint16_t line_bytes;         /**< Bytes in one shift line across all channels. */
    uint8_t clock_div;           /**< Raw shift clock divider field. */
    void *dma_desc;              /**< Optional descriptor buffer for shift descriptor DMA. */
    uint32_t dma_desc_count;     /**< Descriptor count in dma_desc, or 0 when dma_desc is NULL. */
} hal_tpc_shift_config_t;

/** @brief Latch configuration payload. */
typedef struct {
    uint8_t idle_level;          /**< Latch idle level, use hal_tpc_level_t. */
    uint32_t wait_cycle;         /**< Cycles to wait before latch output, 0 through 0xFFFFFF. */
    uint32_t active_cycle;       /**< Latch active cycles, 0 through 0xFFFFFF. */
    uint32_t shift_wait_cycle;   /**< Cycles from latch to shift in sync mode, 0 through 0xFFFFFF. */
} hal_tpc_latch_config_t;

/** @brief Heat configuration payload. */
typedef struct {
    uint8_t idle_level;          /**< Heat idle level, use hal_tpc_level_t. */
    uint8_t channel_count;       /**< Heat channel count, 1 through 4. */
    uint32_t wait_cycle;         /**< Cycles to wait before heat output, 0 through 0xFFFFFF. */
    uint32_t max_cycle;          /**< Maximum heat active cycles, 0 through 0xFFFFFF. */
    void *dma_desc;              /**< Optional descriptor buffer for heat descriptor DMA. */
    uint32_t dma_desc_count;     /**< Descriptor count in dma_desc, or 0 when dma_desc is NULL. */
} hal_tpc_heat_config_t;

/** @brief Motor configuration payload. */
typedef struct {
    uint8_t motor_id;            /**< Motor controller index, 0 or 1. */
    uint8_t channel_count;       /**< Motor channel count, 1 through 8. */
    uint8_t idle_level_mask;     /**< One bit per motor channel idle level. */
    uint8_t start_level_mask;    /**< One bit per motor channel start-step level. */
    uint8_t end_level_mask;      /**< One bit per motor channel end-step level. */
    uint32_t start_step_cycle;   /**< Start-step cycle count. */
    uint32_t end_step_cycle;     /**< End-step cycle count. */
    uint8_t repeat_step_count;   /**< Repeat-step count, 1 through 64. */
    uint8_t align_step_index;    /**< Align step index, 1 through repeat_step_count; HAL unmasks only this repeat-step IRQ by default. */
    uint64_t repeat_level[HAL_TPC_MOTOR_CHANNEL_COUNT]; /**< Repeat-step levels for channels 0 through 7. */
    uint32_t max_step_cycle;     /**< Maximum motor step cycle count. */
    void *dma_desc;              /**< Optional descriptor buffer for motor descriptor DMA. */
    uint32_t dma_desc_count;     /**< Descriptor count in dma_desc, or 0 when dma_desc is NULL. */
} hal_tpc_motor_config_t;

/** @brief TPC WDT configuration payload. */
typedef struct {
    uint16_t half_threshold;     /**< WDT half threshold field. */
    uint16_t full_threshold;     /**< WDT full threshold field. */
    uint8_t clock_div;           /**< WDT clock divider field, 0 through 5. */
    uint8_t rtc_clock_enable;    /**< Non-zero to enable RTC clock input. */
} hal_tpc_wdt_config_t;

/** @brief TPC per-module status snapshot. */
typedef struct {
    uint8_t configured;          /**< Non-zero when this module has been configured. */
    uint8_t active;              /**< Non-zero when this module is tracked as active by HAL. */
} hal_tpc_status_t;

/** @brief TPC HAL handle. */
struct hal_tpc_handle {
    tpc_regs_t *instance;                       /**< TPC register block base pointer, normally TPC. */
    hal_tpc_state_t state;                      /**< Module-level runtime state. */
    uint32_t configured_module_mask;            /**< Configured modules tracked by HAL. */
    uint32_t active_module_mask;                /**< Active modules tracked by HAL. */
    uint32_t configured_interrupt_mask;         /**< Interrupt sources enabled through HAL. */
    uint32_t unit_size[HAL_TPC_MODULE_COUNT];   /**< Per-module DMA logic unit size in bytes. */
    uint8_t motor_channel_count[HAL_TPC_MOTOR_COUNT]; /**< Configured motor channel counts. */
    uint8_t sync_motor_enable;                  /**< Non-zero when sync mode uses a motor. */
    uint8_t sync_motor_id;                      /**< Sync motor index when sync_motor_enable is non-zero. */
    void *user_data;                            /**< User context pointer reserved for application code. */
    hal_dma_handle_t shift_dma;                 /**< HAL-owned shift DMA handle. */
    hal_dma_handle_t heat_dma;                  /**< HAL-owned heat DMA handle. */
    hal_dma_handle_t motor_dma[HAL_TPC_MOTOR_COUNT]; /**< HAL-owned motor DMA handles. */
    hal_tpc_callback_t shift_callback;          /**< Shift finish/error callback. */
    hal_tpc_callback_t latch_callback;          /**< Latch finish callback. */
    hal_tpc_callback_t heat_callback;           /**< Heat finish/error callback. */
    hal_tpc_callback_t motor0_callback;         /**< Motor0 finish/repeat/error callback. */
    hal_tpc_callback_t motor1_callback;         /**< Motor1 finish/repeat/error callback. */
    hal_tpc_callback_t sync_callback;           /**< Sync finish/error callback. */
    hal_tpc_callback_t wdt_callback;            /**< TPC WDT half/full callback. */
};

/**
 * @brief Fill a shift configuration with default values.
 * @param config Shift configuration payload to initialize.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tpc_shift_config_default(hal_tpc_shift_config_t *config);

/**
 * @brief Fill a latch configuration with default values.
 * @param config Latch configuration payload to initialize.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tpc_latch_config_default(hal_tpc_latch_config_t *config);

/**
 * @brief Fill a heat configuration with default values.
 * @param config Heat configuration payload to initialize.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tpc_heat_config_default(hal_tpc_heat_config_t *config);

/**
 * @brief Fill a motor configuration with default values.
 * @param config Motor configuration payload to initialize.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tpc_motor_config_default(hal_tpc_motor_config_t *config);

/**
 * @brief Fill a TPC WDT configuration with default values.
 * @param config TPC WDT configuration payload to initialize.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tpc_wdt_config_default(hal_tpc_wdt_config_t *config);

/**
 * @brief Build the first word of one heat FIFO data unit.
 * @param wait_cycle Delay before the next heat data unit, in functional-clock cycles.
 * @param next_trigger Trigger source for the next heat data unit.
 * @return Encoded heat FIFO next-trigger word.
 */
uint32_t hal_tpc_heat_next_word_build(uint32_t wait_cycle,
                                      hal_tpc_heat_next_trigger_t next_trigger);

/**
 * @brief Build one heat-channel word in a heat FIFO data unit.
 * @param heat_cycle Heat output duration in functional-clock cycles.
 * @param output Heat-channel output state.
 * @return Encoded heat FIFO channel word.
 */
uint32_t hal_tpc_heat_channel_word_build(uint32_t heat_cycle,
                                         hal_tpc_heat_output_t output);

/**
 * @brief Initialize a TPC HAL handle with default values and bind the TPC instance.
 * @param htpc TPC HAL handle to initialize.
 * @param instance TPC register block base pointer, normally TPC.
 * @return IM_OK on success, otherwise an error code.
 * @note This API only prepares the software handle. Call hal_tpc_init() to
 *       program TPC hardware runtime state. DMA channels are opened by the
 *       corresponding shift/heat/motor configuration APIs.
 */
error_code_t hal_tpc_handle_init(hal_tpc_handle_t *htpc,
                                 tpc_regs_t *instance);

/**
 * @brief Initialize the TPC peripheral and HAL runtime state.
 * @param htpc TPC HAL handle.
 * @return IM_OK on success, otherwise an error code.
 * @note This API does not open DMA channels. DMA resources are opened on demand
 *       by hal_tpc_shift_config(), hal_tpc_heat_config(), and
 *       hal_tpc_motor_config().
 */
error_code_t hal_tpc_init(hal_tpc_handle_t *htpc);

/**
 * @brief Deinitialize the TPC HAL handle and release HAL-managed DMA resources.
 * @param htpc TPC HAL handle.
 * @return IM_OK on success, IM_ERR_BUSY when a TPC module is active, otherwise an error code.
 */
error_code_t hal_tpc_deinit(hal_tpc_handle_t *htpc);

/**
 * @brief Configure the print-head shift engine.
 * @param htpc TPC HAL handle.
 * @param config Shift configuration payload.
 * @return IM_OK on success, IM_ERR_BUSY when shift is active, otherwise an error code.
 * @note line_bytes is the total bytes per print line across all shift channels.
 *       This API opens the shift DMA channel the first time shift is configured.
 *       Descriptor storage is bound at that first open and is not changed by
 *       later reconfiguration. If HAL_TPC_DMA_MODE_CYCLIC may be used,
 *       config->dma_desc must point to caller-owned descriptor storage before
 *       the first successful call to this API.
 */
error_code_t hal_tpc_shift_config(hal_tpc_handle_t *htpc,
                                  const hal_tpc_shift_config_t *config);

/**
 * @brief Configure the print-head latch engine.
 * @param htpc TPC HAL handle.
 * @param config Latch configuration payload.
 * @return IM_OK on success, IM_ERR_BUSY when latch is active, otherwise an error code.
 */
error_code_t hal_tpc_latch_config(hal_tpc_handle_t *htpc,
                                  const hal_tpc_latch_config_t *config);

/**
 * @brief Configure the print-head heat engine.
 * @param htpc TPC HAL handle.
 * @param config Heat configuration payload.
 * @return IM_OK on success, IM_ERR_BUSY when heat is active, otherwise an error code.
 * @note This API opens the heat DMA channel the first time heat is configured.
 *       Descriptor storage is bound at that first open and is not changed by
 *       later reconfiguration. If HAL_TPC_DMA_MODE_CYCLIC may be used,
 *       config->dma_desc must point to caller-owned descriptor storage before
 *       the first successful call to this API.
 */
error_code_t hal_tpc_heat_config(hal_tpc_handle_t *htpc,
                                 const hal_tpc_heat_config_t *config);

/**
 * @brief Configure one TPC step-motor engine.
 * @param htpc TPC HAL handle.
 * @param config Motor configuration payload.
 * @return IM_OK on success, IM_ERR_BUSY when the motor is active or conflicts
 *         with the other motor mode, otherwise an error code.
 * @note Motor0 supports up to 8 channels when motor1 is not configured. Motor1
 *       supports up to 4 channels. This API opens the selected motor DMA
 *       channel the first time that motor is configured. Descriptor storage is
 *       bound at that first open and is not changed by later reconfiguration.
 *       If HAL_TPC_DMA_MODE_CYCLIC may be used, config->dma_desc must point to
 *       caller-owned descriptor storage before the first successful call to
 *       this API.
 * @note This API programs PMnRIM0/1 for the common align-step callback path:
 *       all repeat-step interrupts are masked except config->align_step_index.
 *       Applications that need a custom repeat-step interrupt mask can call
 *       ll_tpc_motor_repeat_irq_mask_set() after this API and before starting
 *       the motor. PMnRIM0/1 use mask semantics: 1 masks, 0 unmasks.
 */
error_code_t hal_tpc_motor_config(hal_tpc_handle_t *htpc,
                                  const hal_tpc_motor_config_t *config);

/**
 * @brief Configure automatic print-head sync mode.
 * @param htpc TPC HAL handle.
 * @param motor_enable Non-zero when sync mode uses a motor for auto-align.
 * @param motor_id Motor controller index when motor_enable is non-zero.
 * @return IM_OK on success, IM_ERR_NOT_READY when required modules are not
 *         configured, otherwise an error code.
 * @note Shift, latch, and heat must be configured first. If motor sync is
 *       enabled, the selected motor must also be configured first.
 */
error_code_t hal_tpc_sync_config(hal_tpc_handle_t *htpc,
                                 uint8_t motor_enable,
                                 uint8_t motor_id);

/**
 * @brief Start a standalone shift DMA transfer.
 * @param htpc TPC HAL handle.
 * @param buffer Source buffer containing shift data.
 * @param len Source buffer length in bytes.
 * @param mode DMA transfer mode.
 * @param descriptor_count Descriptor count for cyclic DMA mode, or 0 for default.
 * @return IM_OK on success, IM_ERR_NOT_READY when shift is not configured,
 *         otherwise an error code.
 * @note buffer and len must be 4-byte aligned and len must be a multiple of
 *       the configured shift line size. This API waits for FIFO state through
 *       the SDK time base, so systick must be initialized first.
 */
error_code_t hal_tpc_shift_start(hal_tpc_handle_t *htpc,
                                 void *buffer,
                                 uint32_t len,
                                 hal_tpc_dma_mode_t mode,
                                 uint32_t descriptor_count);

/**
 * @brief Start a standalone heat DMA transfer.
 * @param htpc TPC HAL handle.
 * @param buffer Source buffer containing heat FIFO words.
 * @param len Source buffer length in bytes.
 * @param mode DMA transfer mode.
 * @param descriptor_count Descriptor count for cyclic DMA mode, or 0 for default.
 * @return IM_OK on success, IM_ERR_NOT_READY when heat is not configured,
 *         otherwise an error code.
 * @note Heat data is a PDDTF word stream. One heat data unit contains the
 *       next-trigger word first, followed by one channel word per heat channel:
 *       word[0] = hal_tpc_heat_next_word_build(wait_cycle, next_trigger),
 *       word[1..channel_count] =
 *       hal_tpc_heat_channel_word_build(heat_cycle, output).
 *       channel_count must match hal_tpc_heat_config_t::channel_count. buffer
 *       and len must be 4-byte aligned, and len must be a multiple of
 *       ((channel_count + 1U) * sizeof(uint32_t)).
 *       This API waits for FIFO state through the SDK time base, so systick
 *       must be initialized first.
 */
error_code_t hal_tpc_heat_start(hal_tpc_handle_t *htpc,
                                void *buffer,
                                uint32_t len,
                                hal_tpc_dma_mode_t mode,
                                uint32_t descriptor_count);

/**
 * @brief Start a standalone latch operation.
 * @param htpc TPC HAL handle.
 * @return IM_OK on success, IM_ERR_NOT_READY when latch is not configured,
 *         otherwise an error code.
 */
error_code_t hal_tpc_latch_start(hal_tpc_handle_t *htpc);

/**
 * @brief Start a standalone motor DMA transfer.
 * @param htpc TPC HAL handle.
 * @param motor_id Motor index, 0 or 1.
 * @param buffer Source buffer containing motor FIFO words.
 * @param len Source buffer length in bytes.
 * @param mode DMA transfer mode.
 * @param descriptor_count Descriptor count for cyclic DMA mode, or 0 for default.
 * @return IM_OK on success, IM_ERR_NOT_READY when the motor is not configured,
 *         otherwise an error code.
 * @note buffer and len must be 4-byte aligned and len must be a multiple of
 *       the configured motor data unit size. This API waits for FIFO state
 *       through the SDK time base, so systick must be initialized first.
 */
error_code_t hal_tpc_motor_start(hal_tpc_handle_t *htpc,
                                 uint8_t motor_id,
                                 void *buffer,
                                 uint32_t len,
                                 hal_tpc_dma_mode_t mode,
                                 uint32_t descriptor_count);

/**
 * @brief Start the synchronized cyclic DMA windows.
 * @param htpc TPC HAL handle.
 * @param shift_buffer Source buffer containing the shift DMA window.
 * @param shift_len Shift DMA window length in bytes.
 * @param heat_buffer Source buffer containing the heat DMA window.
 * @param heat_len Heat DMA window length in bytes.
 * @param motor_buffer Source buffer containing the motor DMA window, or NULL when sync has no motor.
 * @param motor_len Motor DMA window length in bytes.
 * @return IM_OK on success, IM_ERR_NOT_READY when sync mode is not configured,
 *         IM_ERR_INVALID_PARAM when an active window cannot be represented by
 *         2 through 128 equal descriptors, otherwise an error code.
 * @note This API only starts DMA for the caller-provided cyclic windows and
 *       waits until the related FIFOs have data. heat_buffer uses the same
 *       PDDTF heat data unit layout as hal_tpc_heat_start(): one word from
 *       hal_tpc_heat_next_word_build() followed by one word from
 *       hal_tpc_heat_channel_word_build() per heat channel.
 *       This API does not manage the remaining print stream. If the caller
 *       updates a running cyclic window, it must handle write position tracking
 *       and data-cache clean itself. shift_buffer and heat_buffer are required.
 *       motor_buffer is required only when sync mode was configured with
 *       motor_enable set. Each active window must contain at least two logical
 *       DMA units and its unit count must have a divisor in the range 2 through
 *       128. No DMA channel is started when this check fails.
 */
error_code_t hal_tpc_sync_write(hal_tpc_handle_t *htpc,
                                void *shift_buffer,
                                uint32_t shift_len,
                                void *heat_buffer,
                                uint32_t heat_len,
                                void *motor_buffer,
                                uint32_t motor_len);

/**
 * @brief Start the synchronized print-head hardware flow.
 * @param htpc TPC HAL handle.
 * @return IM_OK on success, IM_ERR_NOT_READY when sync mode or DMA windows are
 *         not ready, otherwise an error code.
 * @note Call hal_tpc_sync_write() first so shift/heat, and motor when enabled,
 *       have data in their FIFOs before the hardware flow starts.
 */
error_code_t hal_tpc_sync_start(hal_tpc_handle_t *htpc);

/**
 * @brief Mark synchronized cyclic DMA windows as complete.
 * @param htpc TPC HAL handle.
 * @param shift_last_mem Last shift DMA unit in the active cyclic window.
 * @param heat_last_mem Last heat DMA unit in the active cyclic window.
 * @param motor_last_mem Last motor DMA unit in the active cyclic window, or NULL when sync has no motor.
 * @return IM_OK on success, otherwise an error code.
 * @note The caller owns stream/ring-buffer tracking and should pass the last
 *       unit address after writing the final data unit into each active DMA
 *       window. This API only breaks the cyclic DMA link after those units.
 */
error_code_t hal_tpc_sync_stream_end(hal_tpc_handle_t *htpc,
                                     void *shift_last_mem,
                                     void *heat_last_mem,
                                     void *motor_last_mem);

/**
 * @brief Stop a standalone shift transfer.
 * @param htpc TPC HAL handle.
 * @param stop_mode Normal or quick stop mode.
 * @param current_mem Source buffer address of the DMA unit where descriptor-mode
 *        normal stop should break the link, or NULL to stop DMA directly.
 * @return IM_OK after stop operations have been issued, otherwise an error
 *         code only for parameter validation failures.
 * @note This API performs best-effort stop. DMA stop and FIFO flush errors are
 *       not propagated because stop must continue through related hardware
 *       paths. This API waits for FIFO flush completion through the SDK time
 *       base, so systick must be initialized first. stop_mode selects the DMA
 *       stop policy only; TPC hardware cleanup always issues quick-stop and
 *       flushes the related FIFO, matching the legacy tpc_nto_test flow.
 */
error_code_t hal_tpc_shift_stop(hal_tpc_handle_t *htpc,
                                hal_tpc_stop_mode_t stop_mode,
                                void *current_mem);

/**
 * @brief Stop a standalone heat transfer.
 * @param htpc TPC HAL handle.
 * @param stop_mode Normal or quick stop mode.
 * @param current_mem Source buffer address of the DMA unit where descriptor-mode
 *        normal stop should break the link, or NULL to stop DMA directly.
 * @return IM_OK after stop operations have been issued, otherwise an error
 *         code only for parameter validation failures.
 * @note This API performs best-effort stop. DMA stop and FIFO flush errors are
 *       not propagated because stop must continue through related hardware
 *       paths. This API waits for FIFO flush completion through the SDK time
 *       base, so systick must be initialized first. stop_mode selects the DMA
 *       stop policy only; TPC hardware cleanup always issues quick-stop and
 *       flushes the related FIFO, matching the legacy tpc_nto_test flow.
 */
error_code_t hal_tpc_heat_stop(hal_tpc_handle_t *htpc,
                               hal_tpc_stop_mode_t stop_mode,
                               void *current_mem);

/**
 * @brief Stop a standalone latch operation.
 * @param htpc TPC HAL handle.
 * @return IM_OK after stop operation has been issued, otherwise an error code
 *         only for parameter validation failures.
 * @note Latch stop has no DMA/FIFO payload; it always issues hardware
 *       quick-stop as a cleanup operation.
 */
error_code_t hal_tpc_latch_stop(hal_tpc_handle_t *htpc);

/**
 * @brief Stop a standalone motor transfer.
 * @param htpc TPC HAL handle.
 * @param motor_id Motor index, 0 or 1.
 * @param stop_mode Normal or quick stop mode.
 * @param current_mem Source buffer address of the DMA unit where descriptor-mode
 *        normal stop should break the link, or NULL to stop DMA directly.
 * @return IM_OK after stop operations have been issued, otherwise an error
 *         code only for parameter validation failures.
 * @note This API performs best-effort stop. DMA stop and FIFO flush errors are
 *       not propagated because stop must continue through related hardware
 *       paths. This API waits for FIFO flush completion through the SDK time
 *       base, so systick must be initialized first. stop_mode selects the DMA
 *       stop policy only; TPC hardware cleanup always issues quick-stop and
 *       flushes the related FIFO, matching the legacy tpc_nto_test flow.
 */
error_code_t hal_tpc_motor_stop(hal_tpc_handle_t *htpc,
                                uint8_t motor_id,
                                hal_tpc_stop_mode_t stop_mode,
                                void *current_mem);

/**
 * @brief Stop a synchronized print-head flow.
 * @param htpc TPC HAL handle.
 * @param stop_mode Normal or quick stop mode.
 * @param shift_current_mem Source buffer address of the shift DMA unit where
 *        descriptor-mode normal stop should break the link, or NULL to stop DMA directly.
 * @param heat_current_mem Source buffer address of the heat DMA unit where
 *        descriptor-mode normal stop should break the link, or NULL to stop DMA directly.
 * @param motor_current_mem Source buffer address of the motor DMA unit where
 *        descriptor-mode normal stop should break the link, or NULL to stop DMA directly.
 * @return IM_OK after stop operations have been issued, otherwise an error
 *         code only for parameter validation failures.
 * @note This API performs best-effort stop. DMA stop and FIFO flush errors are
 *       not propagated because stop must continue through related hardware
 *       paths. This API waits for FIFO flush completion through the SDK time
 *       base, so systick must be initialized first. stop_mode selects the DMA
 *       stop policy only; TPC hardware cleanup always issues quick-stop and
 *       flushes the related FIFOs, matching the legacy tpc_nto_test flow.
 */
error_code_t hal_tpc_sync_stop(hal_tpc_handle_t *htpc,
                               hal_tpc_stop_mode_t stop_mode,
                               void *shift_current_mem,
                               void *heat_current_mem,
                               void *motor_current_mem);

/**
 * @brief Configure the TPC internal watchdog timer.
 * @param htpc TPC HAL handle.
 * @param config TPC WDT configuration payload.
 * @return IM_OK on success, IM_ERR_BUSY when WDT is already enabled, otherwise
 *         an error code.
 */
error_code_t hal_tpc_wdt_config(hal_tpc_handle_t *htpc,
                                const hal_tpc_wdt_config_t *config);

/**
 * @brief Enable the TPC internal watchdog timer.
 * @param htpc TPC HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tpc_wdt_enable(hal_tpc_handle_t *htpc);

/**
 * @brief Disable the TPC internal watchdog timer.
 * @param htpc TPC HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tpc_wdt_disable(hal_tpc_handle_t *htpc);

/**
 * @brief Clear the TPC internal watchdog counter.
 * @param htpc TPC HAL handle.
 * @return IM_OK on success, otherwise an error code.
 * @note This API triggers the self-clearing hardware clear bit and does not wait
 *       for the bit to return to 0.
 */
error_code_t hal_tpc_wdt_counter_clear(hal_tpc_handle_t *htpc);

/**
 * @brief Read the TPC internal watchdog counter.
 * @param htpc TPC HAL handle.
 * @param counter_out Output watchdog counter value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tpc_wdt_counter_get(const hal_tpc_handle_t *htpc,
                                     uint32_t *counter_out);

/**
 * @brief Enable selected TPC interrupt sources.
 * @param htpc TPC HAL handle.
 * @param interrupt_mask Interrupt bitmask, use HAL_TPC_EVENT_* or TPC_INT_* bits.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tpc_interrupt_enable(hal_tpc_handle_t *htpc,
                                      uint32_t interrupt_mask);

/**
 * @brief Disable selected TPC interrupt sources.
 * @param htpc TPC HAL handle.
 * @param interrupt_mask Interrupt bitmask, use HAL_TPC_EVENT_* or TPC_INT_* bits.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tpc_interrupt_disable(hal_tpc_handle_t *htpc,
                                       uint32_t interrupt_mask);

/**
 * @brief Read the raw TPC interrupt status register.
 * @param htpc TPC HAL handle.
 * @param status_out Output raw interrupt status bitmask.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tpc_interrupt_status_get(const hal_tpc_handle_t *htpc,
                                          uint32_t *status_out);

/**
 * @brief Clear selected TPC interrupt status bits.
 * @param htpc TPC HAL handle.
 * @param interrupt_mask Interrupt status bitmask to clear.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tpc_interrupt_status_clear(hal_tpc_handle_t *htpc,
                                            uint32_t interrupt_mask);

/**
 * @brief Service pending TPC interrupt sources and dispatch registered callbacks.
 * @param htpc TPC HAL handle.
 * @note This entry is intended for use by the SoC interrupt domain.
 * @note Error events are reported through callbacks only. The HAL does not
 *       automatically stop DMA, quick-stop hardware, or clear active module
 *       state for error events; application code should choose the recovery
 *       policy and call the appropriate stop API when needed. Stop APIs may
 *       wait for hardware, so defer them out of IRQ context when required.
 */
void hal_tpc_irq_handler(hal_tpc_handle_t *htpc);

/**
 * @brief Register a TPC event callback.
 * @param htpc TPC HAL handle.
 * @param callback_id Callback slot selector.
 * @param callback Callback function, or NULL to restore the default no-op callback.
 * @return IM_OK on success, otherwise an error code.
 * @note Callbacks may run in IRQ context. Use hal_tpc_handle_t::user_data for
 *       application context.
 */
error_code_t hal_tpc_callback_register(hal_tpc_handle_t *htpc,
                                       hal_tpc_callback_id_t callback_id,
                                       hal_tpc_callback_t callback);

/**
 * @brief Read one TPC module status snapshot.
 * @param htpc TPC HAL handle.
 * @param module TPC module selector.
 * @param status_out Output status snapshot.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tpc_status_get(const hal_tpc_handle_t *htpc,
                                hal_tpc_module_t module,
                                hal_tpc_status_t *status_out);

/**
 * @brief Read the bitmask of TPC modules currently tracked as active by HAL.
 * @param htpc TPC HAL handle.
 * @param active_module_mask_out Output active module bitmask. Bit positions
 *        match hal_tpc_module_t values.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tpc_active_module_mask_get(const hal_tpc_handle_t *htpc,
                                            uint32_t *active_module_mask_out);

/**
 * @brief Read the TPC HAL runtime state.
 * @param htpc TPC HAL handle.
 * @param state_out Output HAL state.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_tpc_state_get(const hal_tpc_handle_t *htpc,
                               hal_tpc_state_t *state_out);

/**
 * @brief Dump TPC registers through the SDK log backend.
 * @param htpc TPC HAL handle.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when debug helpers are disabled,
 *         otherwise an error code.
 */
error_code_t hal_tpc_regs_dump(const hal_tpc_handle_t *htpc);

#ifdef __cplusplus
}
#endif

#endif /* HAL_TPC_H */
