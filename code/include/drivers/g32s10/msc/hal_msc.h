/**
 * @file hal_msc.h
 * @brief HAL state and transfer controls for the G32S10 MSC controllers.
 */
#ifndef HAL_MSC_H
#define HAL_MSC_H

#include <stdbool.h>
#include <stdint.h>
#include "im_error.h"
#include "hal_cpm.h"
#include "msc_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief PIO/DMA execution modes for MSC controller requests.
 * @note The selection is per controller and can change only while idle.
 */
typedef enum {
    /** Default mode for zero-initialized MSC configurations. */
    HAL_MSC_DMA_SDMA_IRQ = 0U,
    HAL_MSC_DMA_PIO_POLL,
    HAL_MSC_DMA_ADMA2_IRQ,
    HAL_MSC_DMA_MODE_COUNT,
} hal_msc_dma_mode_t;

typedef enum {
    HAL_MSC_BUS_WIDTH_1 = 1,
    HAL_MSC_BUS_WIDTH_4 = 4,
    /** Reserved by the register interface; G32S10 does not support 8-bit transfer. */
    HAL_MSC_BUS_WIDTH_8 = 8,
} hal_msc_bus_width_t;

typedef enum {
    HAL_MSC_TIMING_LEGACY = 0,
    HAL_MSC_TIMING_HS_SDR,
    HAL_MSC_TIMING_HS_DDR,
    HAL_MSC_TIMING_HS200,
    HAL_MSC_TIMING_SDR12,
    HAL_MSC_TIMING_SDR25,
    HAL_MSC_TIMING_SDR50,
    HAL_MSC_TIMING_SDR104,
    HAL_MSC_TIMING_DDR50,
} hal_msc_timing_t;

typedef enum {
    HAL_MSC_UHS_MODE_SDR12 = 0,
    HAL_MSC_UHS_MODE_SDR25,
    HAL_MSC_UHS_MODE_SDR50,
    HAL_MSC_UHS_MODE_SDR104,
    HAL_MSC_UHS_MODE_DDR50,
    HAL_MSC_UHS_MODE_UNKNOWN,
} hal_msc_uhs_mode_t;

typedef struct hal_msc_drv hal_msc_drv_t;

typedef struct {
    uint32_t index;
    hal_msc_drv_t *drv;
    uint32_t irq;
    const char *irq_name;
    hal_cpm_id_t clk_id;
    hal_cpm_id_t clk_gate_id;
    const char *thread_irq_name;
    uint32_t max_freq_hz;
} hal_msc_ctrl_t;

typedef struct {
    uint16_t normal_status;
    uint16_t error_status;
    uint16_t normal_enable;
    uint16_t error_enable;
    uint16_t normal_signal_enable;
    uint16_t error_signal_enable;
} hal_msc_irq_state_t;

typedef struct {
    uint32_t max_block_size;
    uint8_t max_current_1v8;
    uint8_t max_current_3v0;
    uint8_t max_current_3v3;
    uint8_t host_spec_version;
} hal_msc_capabilities_t;

typedef struct {
    hal_msc_uhs_mode_t uhs_mode;
    bool tuned_sample_clock_selected;
    uint16_t host_ctrl2;
} hal_msc_timing_state_t;

typedef struct {
    bool has_data;
    uint16_t block_size;
    uint16_t block_count;
    /** Raw XFER_MODE_R bits except DMA_EN, which follows hal_msc_dma_mode_t. */
    uint16_t transfer_mode;
} hal_msc_data_config_t;

#define HAL_MSC_RESPONSE_PRESENT (1UL << 0)
#define HAL_MSC_RESPONSE_136     (1UL << 1)
#define HAL_MSC_RESPONSE_BUSY    (1UL << 2)
#define HAL_MSC_RESPONSE_CRC     (1UL << 3)
#define HAL_MSC_RESPONSE_INDEX   (1UL << 4)
#define HAL_MSC_REQUEST_DATA     (1UL << 5)
#define HAL_MSC_REQUEST_TUNING   (1UL << 6)

/**
 * @brief Hard-IRQ notification registered by the Controller layer.
 * @note The callback runs in hard interrupt context. It may only record
 * controller state, signal an ISR-safe notification, or continue an SDMA boundary.
 */
typedef void (*hal_msc_irq_cb_t)(hal_msc_drv_t *drv, int8_t event,
                                 uint16_t normal_status,
                                 uint16_t error_status);

uint32_t hal_msc_ctrl_count(void);
const hal_msc_ctrl_t *hal_msc_ctrl_get(uint32_t ctrl_id);

error_code_t hal_msc_set_cb(hal_msc_drv_t *drv, int8_t event, hal_msc_irq_cb_t cb);
/* The upper layer needs to ensure that context is available before passing it in. */
void hal_msc_irq_handler(uint32_t irq, void *context);

error_code_t hal_msc_card_clock_set(hal_msc_drv_t *drv, bool enable);
error_code_t hal_msc_card_low_power_configure(hal_msc_drv_t *drv,
                                              bool enable, uint8_t count,
                                              bool threshold_enable,
                                              uint8_t threshold);

error_code_t hal_msc_1v8_signaling_set(hal_msc_drv_t *drv, bool enable);
error_code_t hal_msc_1v8_signaling_get(const hal_msc_drv_t *drv, bool *enabled_out);

error_code_t hal_msc_present_state_get(const hal_msc_drv_t *drv, uint32_t *state_out);

/**
 * @brief Apply the G32S10 MSC bus width and timing.
 * @param drv Controller-owned static HAL context.
 * @param width Supported values are HAL_MSC_BUS_WIDTH_1 and
 *        HAL_MSC_BUS_WIDTH_4. HAL_MSC_BUS_WIDTH_8 returns IM_ERR_UNSUPPORTED.
 * @param timing Requested SD/eMMC timing mode.
 * @return IM_OK, IM_ERR_INVALID_PARAM, or IM_ERR_UNSUPPORTED.
 */
error_code_t hal_msc_bus_config_apply(hal_msc_drv_t *drv,
                                      hal_msc_bus_width_t width,
                                      hal_msc_timing_t timing);
/**
 * @brief Snapshot MSC timing state and optionally recover fixed sampling.
 * @param drv Controller-owned static HAL context.
 * @param restore_fixed_sample_clock Select the fixed sample clock when the
 *        controller is currently using the tuned sample clock.
 * @param state_out Optional snapshot captured before any recovery action.
 * @return IM_OK or IM_ERR_INVALID_PARAM.
 */
error_code_t hal_msc_timing_recover(hal_msc_drv_t *drv,
                                    bool restore_fixed_sample_clock,
                                    hal_msc_timing_state_t *state_out);
error_code_t hal_msc_irq_state_get(const hal_msc_drv_t *drv, hal_msc_irq_state_t *state_out);
error_code_t hal_msc_irq_status_ack(hal_msc_drv_t *drv,
                                    uint16_t normal_mask,
                                    uint16_t error_mask);
error_code_t hal_msc_irq_status_enable_set(hal_msc_drv_t *drv,
                                           uint16_t normal_mask,
                                           uint16_t error_mask);
error_code_t hal_msc_irq_signal_enable_set(hal_msc_drv_t *drv,
                                           uint16_t normal_mask,
                                           uint16_t error_mask);
error_code_t hal_msc_capabilities_get(const hal_msc_drv_t *drv,
                                      hal_msc_capabilities_t *capabilities_out);
error_code_t hal_msc_command_data_reset(hal_msc_drv_t *drv);
error_code_t hal_msc_command_data_reset_pending_get(const hal_msc_drv_t *drv, bool *pending_out);
error_code_t hal_msc_initial_clock_set(hal_msc_drv_t *drv, bool enable);
error_code_t hal_msc_initial_clock_stable_get(const hal_msc_drv_t *drv, bool *stable_out);
error_code_t hal_msc_power_control_set(hal_msc_drv_t *drv, uint8_t control);
error_code_t hal_msc_tuning_start(hal_msc_drv_t *drv, uint16_t block_size);
error_code_t hal_msc_tuning_active_get(const hal_msc_drv_t *drv, bool *active_out);
error_code_t hal_msc_response_get(const hal_msc_drv_t *drv, uint32_t response_out[4]);
error_code_t hal_msc_buffer_read(const hal_msc_drv_t *drv, uint32_t *word_out);
error_code_t hal_msc_buffer_write(hal_msc_drv_t *drv, uint32_t word);
error_code_t hal_msc_data_configure(hal_msc_drv_t *drv, const hal_msc_data_config_t *config);
error_code_t hal_msc_command_start(hal_msc_drv_t *drv, uint32_t opcode,
                                   uint32_t argument, uint32_t response_flags,
                                   bool has_data);
error_code_t hal_msc_sdma_address_set(hal_msc_drv_t *drv, uint32_t address);
error_code_t hal_msc_adma2_address_set(hal_msc_drv_t *drv, uint32_t address);

/**
 * @brief Select the request PIO/DMA mode for one idle controller.
 * @param drv Controller-owned static HAL context.
 * @param mode Supported request PIO/DMA mode.
 * @return IM_OK or IM_ERR_INVALID_PARAM.
 */
error_code_t hal_msc_dma_mode_set(hal_msc_drv_t *drv, hal_msc_dma_mode_t mode);

/**
 * @brief Read the selected request PIO/DMA mode for one controller.
 * @param drv Controller-owned static HAL context.
 * @param mode_out Receives the selected mode.
 * @return IM_OK or IM_ERR_INVALID_PARAM.
 */
error_code_t hal_msc_dma_mode_get(const hal_msc_drv_t *drv, hal_msc_dma_mode_t *mode_out);

error_code_t hal_msc_clock_configure(hal_cpm_id_t id, uint32_t rx_phase, uint32_t tx_phase,
                                     bool tuning_enable, bool exclk_enable);

#ifdef __cplusplus
}
#endif

#endif /* HAL_MSC_H */
