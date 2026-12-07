/**
 * @file hal_pwma.h
 * @brief HAL APIs for G32S10 PWMA control.
 */
#ifndef HAL_PWMA_H
#define HAL_PWMA_H

#include "im_error.h"
#include "im_config.h"
#include "im_types.h"
#include "ll_pwma.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Default switch for optional PWMA debug helper APIs. */
#ifndef CONFIG_PWMA_ENABLE_DEBUG_HELPERS
#define CONFIG_PWMA_ENABLE_DEBUG_HELPERS  (0U)
#endif

/** @brief Non-zero lets hal_pwma_regs_dump() read DMA_DATA register. */
#ifndef HAL_PWMA_DUMP_READ_DMA_DATA
#define HAL_PWMA_DUMP_READ_DMA_DATA       (0U)
#endif

/**
 * @brief PWMA output level selector.
 */
typedef enum {
    HAL_PWMA_LEVEL_LOW = 0U,  /**< Low output level. */
    HAL_PWMA_LEVEL_HIGH = 1U, /**< High output level. */
} hal_pwma_level_t;

/**
 * @brief PWMA input data signedness selector.
 */
typedef enum {
    HAL_PWMA_DATA_UNSIGNED = 0U, /**< Unsigned input data. */
    HAL_PWMA_DATA_SIGNED = 1U,   /**< Signed input data. */
} hal_pwma_data_type_t;

/**
 * @brief PWMA DMA transfer byte-order selector.
 */
typedef enum {
    HAL_PWMA_ENDIAN_LITTLE = 0U, /**< Little-endian DMA transfer data. */
    HAL_PWMA_ENDIAN_BIG = 1U,    /**< Big-endian DMA transfer data. */
} hal_pwma_endian_t;

/**
 * @brief PWMA input precision selector.
 */
typedef enum {
    HAL_PWMA_PRECISION_8BIT = 0U,  /**< 8-bit input data. */
    HAL_PWMA_PRECISION_16BIT = 1U, /**< 16-bit input data. */
} hal_pwma_precision_t;

/**
 * @brief PWMA hardware sample-rate format selector.
 * @note Values must be continuous in ascending sample-rate order, with
 *       HAL_PWMA_FORMAT_48K as the maximum valid value.
 */
typedef enum {
    HAL_PWMA_FORMAT_8K = 0U, /**< Hardware format 8 kHz. */
    HAL_PWMA_FORMAT_16K,     /**< Hardware format 16 kHz. */
    HAL_PWMA_FORMAT_32K,     /**< Hardware format 32 kHz. */
    HAL_PWMA_FORMAT_44_1K,   /**< Hardware format 44.1 kHz. */
    HAL_PWMA_FORMAT_48K,     /**< Hardware format 48 kHz. */
} hal_pwma_format_t;

/** @brief PWMA interrupt event flags reported by the IRQ handler. */
typedef enum {
    HAL_PWMA_EVENT_DMA_FIFO_EMPTY = (1UL << 0U),
    HAL_PWMA_EVENT_FIRST_WAVE = (1UL << 1U),
} hal_pwma_event_t;

/**
 * @brief PWMA HAL runtime state.
 * @note The state records the latest successful lifecycle operation. It does
 *       not prevent the existing fine-grained configuration APIs from being
 *       used after hal_pwma_handle_init().
 */
typedef enum {
    HAL_PWMA_STATE_RESET = 0U, /**< Handle is bound but global initialization has not completed. */
    HAL_PWMA_STATE_READY,      /**< PWMA is initialized and waveform output is disabled. */
    HAL_PWMA_STATE_ACTIVE,     /**< PWMA waveform output is enabled. */
} hal_pwma_state_t;

/** @brief PWMA global initialization payload. */
typedef struct {
    /** Input data signedness. */
    hal_pwma_data_type_t data_type;
    /** DMA transfer data endian mode. */
    hal_pwma_endian_t endian;
    /** Initial output level. */
    hal_pwma_level_t init_level;
    /** Idle output level. */
    hal_pwma_level_t idle_level;
    /** Input data precision. */
    hal_pwma_precision_t precision;
    /** Hardware sample-rate format selector. */
    hal_pwma_format_t format;
    /**
     * PWMA module clock (CPM CGU_PWMA) target in Hz.
     * @note 0 leaves the CGU rate unchanged and only enables the module gate.
     *       hal_pwma_init() reports the rate actually in effect through
     *       hal_pwma_get_module_clock_hz().
     */
    uint32_t module_clock_hz;
    /** Raw AUDIO_CON.PRESCALE field value, 0 through 0xFF. */
    uint32_t prescaler;
    /** Raw AUDIO_TH field value; it equals the carrier period in divided-clock
     *  cycles. Minimum 2. */
    uint32_t period_threshold;
    /** Raw AUDIO_HIGH field value. */
    uint32_t high_threshold;
    /** Raw AUDIO_VOL.GAIN field value, 0 through 0xFF. */
    uint32_t volume_gain;
    /** true to enable PWMA-side DMA request input. */
    bool dma_enable;
    /** true to select volume-down direction. */
    bool volume_down;
    /** true to mask the first-wave interrupt. */
    bool first_wave_interrupt_masked;
    /** true to mask the DMA FIFO empty interrupt. */
    bool dma_fifo_empty_interrupt_masked;
} hal_pwma_init_t;

/**
 * @brief PWMA input-path configuration payload.
 */
typedef struct {
    /** Input data signedness. */
    hal_pwma_data_type_t data_type;
    /** DMA transfer data endian mode. */
    hal_pwma_endian_t endian;
    /** Input data precision. */
    hal_pwma_precision_t precision;
    /** Hardware sample-rate format selector. */
    hal_pwma_format_t format;
} hal_pwma_input_config_t;

/**
 * @brief PWMA timing configuration payload.
 */
typedef struct {
    /** Raw AUDIO_CON.PRESCALE field value, 0 through 0xFF. */
    uint32_t prescaler;
    /** Raw AUDIO_TH field value; it equals the carrier period in divided-clock
     *  cycles. Minimum 2. */
    uint32_t period_threshold;
    /** Raw AUDIO_HIGH field value. */
    uint32_t high_threshold;
} hal_pwma_timing_config_t;

/**
 * @brief PWMA output-level configuration payload.
 */
typedef struct {
    /** Initial output level. */
    hal_pwma_level_t init_level;
    /** Idle output level. */
    hal_pwma_level_t idle_level;
} hal_pwma_output_level_config_t;

/**
 * @brief PWMA volume configuration payload.
 */
typedef struct {
    /** true to select volume-down direction. */
    bool volume_down;
    /** Raw AUDIO_VOL.GAIN field value, 0 through 0xFF. */
    uint32_t volume_gain;
} hal_pwma_volume_config_t;

/**
 * @brief PWMA interrupt-mask configuration payload.
 */
typedef struct {
    /** true to mask the first-wave interrupt. */
    bool first_wave_interrupt_masked;
    /** true to mask the DMA FIFO empty interrupt. */
    bool dma_fifo_empty_interrupt_masked;
} hal_pwma_interrupt_config_t;

/**
 * @brief PWMA DMA request configuration payload.
 */
typedef struct {
    /** true to enable PWMA-side DMA request input. */
    bool dma_enable;
} hal_pwma_dma_config_t;

/**
 * @brief PWMA state snapshot.
 */
typedef struct {
    /** true when AUDIO_ST.BUSY is set. */
    bool is_busy;
    /** true when AUDIO_ST.AUDIO_WORK is set. */
    bool is_working;
    /** true when AUDIO_ST.DMA_FE is set. */
    bool is_dma_fifo_empty;
    /** true when AUDIO_ST.FST_WAVE is set. */
    bool is_first_wave;
    /** true when AUDIO_CON.DMA_EN is set. */
    bool is_dma_enabled;
    /** true when AUDIO_CON.CNT_EN is set. */
    bool is_output_enabled;
    /** true when SOFT_RESET_STATUS indicates a software reset occurred. */
    bool is_soft_reset_asserted;
} hal_pwma_status_t;

/**
 * @brief PWMA interrupt callback selector.
 */
typedef enum {
    /** DMA FIFO empty level interrupt callback. */
    HAL_PWMA_CALLBACK_DMA_FIFO_EMPTY = 0U,
    /** First-wave status interrupt callback. */
    HAL_PWMA_CALLBACK_FIRST_WAVE,
} hal_pwma_callback_id_t;

typedef struct hal_pwma_handle hal_pwma_handle_t;

/**
 * @brief PWMA interrupt callback type.
 * @param handle PWMA HAL handle passed by the IRQ handler.
 * @param event_mask Event mask for the selected interrupt source.
 * @param user_data Caller-provided context installed with
 *        hal_pwma_user_data_set().
 * @note Callbacks run in PWMA IRQ context and must not block or sleep. The
 *       source is already masked when the callback runs; a client that needs
 *       further events must unmask it again.
 */
typedef void (*hal_pwma_callback_t)(hal_pwma_handle_t *handle,
                                    uint32_t event_mask,
                                    void *user_data);

/**
 * @brief Caller-owned PWMA HAL handle.
 * @note The HAL stores no audio buffers, DMA channels, or DMA descriptors.
 */
struct hal_pwma_handle {
    /** PWMA register block pointer, normally PWMA. */
    pwma_regs_t *instance;
    /** Current PWMA HAL lifecycle state. */
    volatile hal_pwma_state_t state;
    /** true once hal_pwma_init() has acquired the CPM CGU_PWMA/gate clocks. */
    bool clock_enabled;
    /** Module clock in effect, recorded by hal_pwma_init(); 0 once released. */
    uint32_t module_clock_hz;
    /** Caller-owned context passed to both interrupt callbacks. */
    void *user_data;
    /** DMA FIFO empty callback; the source is masked on entry. */
    hal_pwma_callback_t dma_fifo_empty_callback;
    /** First-wave callback; the source is masked on entry. */
    hal_pwma_callback_t first_wave_callback;
};

/**
 * @brief Fill PWMA initialization payload with SDK default values.
 * @param pwma_init Output structure.
 * @note Caller can override fields before hal_pwma_init().
 */
void hal_pwma_struct_init(hal_pwma_init_t *pwma_init);

/**
 * @brief Bind a caller-owned PWMA handle to one register instance.
 * @param handle Handle to initialize.
 * @param instance PWMA register block pointer, normally PWMA.
 * @return IM_OK on success, otherwise an error code.
 * @note This API initializes software state only and does not access hardware.
 */
error_code_t hal_pwma_handle_init(hal_pwma_handle_t *handle,
                                  pwma_regs_t *instance);

/**
 * @brief Initialize one PWMA peripheral from @p pwma_init.
 * @param handle PWMA HAL handle.
 * @param pwma_init Configuration payload.
 * @return IM_OK on success, otherwise an error code.
 * @note This API owns the PWMA module clock: it programs CPM CGU_PWMA to
 *       pwma_init->module_clock_hz (when non-zero) and enables the PWMA clock
 *       gate before the first register access, so early register writes are
 *       not lost. Re-initializing with a different rate reprograms the divider
 *       instead of keeping the previous one. It does not allocate memory or
 *       manage external DMA resources.
 * @note A failed initialization releases the module clock again and leaves the
 *       handle in HAL_PWMA_STATE_RESET, so the caller can retry with a fresh
 *       hal_pwma_init() call.
 */
error_code_t hal_pwma_init(hal_pwma_handle_t *handle,
                           const hal_pwma_init_t *pwma_init);

/**
 * @brief Deinitialize one PWMA peripheral and restore disabled defaults.
 * @param handle PWMA HAL handle.
 * @return IM_OK on success, otherwise an error code.
 * @note This API also releases the PWMA clock gate acquired by
 *       hal_pwma_init(); the CGU_PWMA divider itself is left configured.
 */
error_code_t hal_pwma_deinit(hal_pwma_handle_t *handle);

/**
 * @brief Configure PWMA input-format registers.
 * @param handle PWMA HAL handle.
 * @param input_config Configuration payload.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_pwma_configure_input(hal_pwma_handle_t *handle,
                                      const hal_pwma_input_config_t *input_config);

/**
 * @brief Configure PWMA timing registers.
 * @param handle PWMA HAL handle.
 * @param timing_config Configuration payload.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_pwma_configure_timing(hal_pwma_handle_t *handle,
                                       const hal_pwma_timing_config_t *timing_config);

/**
 * @brief Configure PWMA output-level registers.
 * @param handle PWMA HAL handle.
 * @param output_level_config Configuration payload.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_pwma_configure_output_level(
    hal_pwma_handle_t *handle,
    const hal_pwma_output_level_config_t *output_level_config);

/**
 * @brief Configure PWMA volume registers.
 * @param handle PWMA HAL handle.
 * @param volume_config Configuration payload.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_pwma_configure_volume(hal_pwma_handle_t *handle,
                                       const hal_pwma_volume_config_t *volume_config);

/**
 * @brief Configure PWMA interrupt-mask registers.
 * @param handle PWMA HAL handle.
 * @param interrupt_config Configuration payload.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_pwma_configure_interrupt(
    hal_pwma_handle_t *handle,
    const hal_pwma_interrupt_config_t *interrupt_config);

/**
 * @brief Configure the PWMA-side DMA request enable bit.
 * @param handle PWMA HAL handle.
 * @param dma_config Configuration payload.
 * @return IM_OK on success, otherwise an error code.
 * @note This API only configures the PWMA local DMA request enable bit. It
 *       does not allocate, start, stop, or release external DMA resources.
 */
error_code_t hal_pwma_configure_dma(hal_pwma_handle_t *handle,
                                    const hal_pwma_dma_config_t *dma_config);

/**
 * @brief Trigger PWMA shadow-register update.
 * @param handle PWMA HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_pwma_apply_update(hal_pwma_handle_t *handle);

/**
 * @brief Start PWMA waveform output.
 * @param handle PWMA HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_pwma_start(hal_pwma_handle_t *handle);

/**
 * @brief Stop PWMA waveform output.
 * @param handle PWMA HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_pwma_stop(hal_pwma_handle_t *handle);

/**
 * @brief Clear PWMA internal FIFO data and terminate current waveform output.
 * @param handle PWMA HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_pwma_clear_fifo(hal_pwma_handle_t *handle);

/**
 * @brief Clear PWMA first-wave status flag.
 * @param handle PWMA HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_pwma_clear_first_wave_flag(hal_pwma_handle_t *handle);

/**
 * @brief Trigger PWMA low-active software reset.
 * @param handle PWMA HAL handle.
 * @return IM_OK on success, otherwise an error code.
 * @note This writes SOFT_RESET bit 0 low, then restores it to the inactive
 *       high value. The reset restores PWMA configuration registers to their
 *       reset values, including AUDIO_CON; call hal_pwma_init() again before
 *       configuring or starting PWMA.
 */
error_code_t hal_pwma_soft_reset(hal_pwma_handle_t *handle);

/**
 * @brief Clear PWMA software reset status flag.
 * @param handle PWMA HAL handle.
 * @return IM_OK on success, otherwise an error code.
 * @note SOFT_RESET_STATUS bit 0 is cleared by writing 1.
 */
error_code_t hal_pwma_clear_soft_reset_status(hal_pwma_handle_t *handle);

/**
 * @brief Read current PWMA state bits.
 * @param handle PWMA HAL handle.
 * @param status_out Output state snapshot.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_pwma_get_status(const hal_pwma_handle_t *handle,
                                 hal_pwma_status_t *status_out);

/**
 * @brief Read the module clock rate in effect for this handle.
 * @param handle PWMA HAL handle after hal_pwma_init().
 * @param rate_hz_out Output module clock in Hz; 0 when no clock is held.
 * @return IM_OK on success, otherwise an error code.
 * @note hal_pwma_init() programs CPM CGU_PWMA and then reads the applied rate
 *       back, so the value reflects the divider actually in effect rather than
 *       the requested one. With a stub CPM there is no hardware to read and the
 *       requested rate is reported instead, which boards use to declare the
 *       fixed clock they run at.
 */
error_code_t hal_pwma_get_module_clock_hz(const hal_pwma_handle_t *handle,
                                          uint32_t *rate_hz_out);

/**
 * @brief Convert a PWMA hardware sample-rate format to sample rate in Hz.
 * @param format Hardware sample-rate format selector.
 * @param sample_rate_hz_out Output sample rate in Hz.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_pwma_format_to_sample_rate(hal_pwma_format_t format,
                                            uint32_t *sample_rate_hz_out);

/**
 * @brief Dump all named PWMA registers with INFO log level.
 * @param handle PWMA HAL handle.
 * @return IM_OK on success, otherwise an error code.
 * @note The target PWMA bus/clock must be accessible before this function reads it.
 * @note DMA_DATA is skipped by default because it is a sample input register.
 *       Define HAL_PWMA_DUMP_READ_DMA_DATA to 1U only when reading it is expected.
 */
error_code_t hal_pwma_regs_dump(const hal_pwma_handle_t *handle);

/**
 * @brief Get PWMA DMA data target address.
 * @param handle PWMA HAL handle.
 * @param addr_out Output DMA target address.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_pwma_get_dma_data_addr(const hal_pwma_handle_t *handle,
                                        void **addr_out);

/**
 * @brief Register or reset one PWMA interrupt callback.
 * @param handle PWMA HAL handle.
 * @param callback_id Interrupt callback selector.
 * @param callback Callback function. Pass NULL to restore the no-op callback.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_pwma_callback_register(hal_pwma_handle_t *handle,
                                        hal_pwma_callback_id_t callback_id,
                                        hal_pwma_callback_t callback);

/**
 * @brief Set the caller-owned context passed to PWMA interrupt callbacks.
 * @param handle PWMA HAL handle.
 * @param user_data Caller-owned context pointer; NULL clears the context.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_pwma_user_data_set(hal_pwma_handle_t *handle,
                                    void *user_data);

/**
 * @brief Dispatch enabled PWMA interrupts.
 * @param handle PWMA HAL handle.
 * @note The handler masks the asserting source before invoking its callback, so
 *       it runs at most once per unmask; the level-sensitive DMA FIFO empty
 *       condition can only be silenced by masking. The first-wave status is
 *       also cleared (W1C). Clients that need further events must unmask again.
 */
void hal_pwma_irq_handler(hal_pwma_handle_t *handle);

#ifdef __cplusplus
}
#endif

#endif /* HAL_PWMA_H */
