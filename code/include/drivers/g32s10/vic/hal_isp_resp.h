/**
 * @file hal_isp_resp.h
 * @brief HAL APIs for the G32S10 ISP RESP block.
 */
#ifndef HAL_ISP_RESP_H
#define HAL_ISP_RESP_H

#include "im_debug.h"
#include "im_error.h"
#include "im_types.h"
#include "ll_isp_resp.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Number of RESP position counter entries exposed by this HAL. */
#define HAL_ISP_RESP_POS_COUNT 3U

/** @name RESP COMMON_0 event masks.
 *  @{
 */
#define HAL_ISP_RESP_COMMON0_AE_STATIC_DONE  ISP_RESP_C0_AE_STATIC_DONE_MASK
#define HAL_ISP_RESP_COMMON0_AE_HIST_DONE    ISP_RESP_C0_AE_HIST_DONE_MASK
#define HAL_ISP_RESP_COMMON0_STOP            ISP_RESP_C0_STOP_MASK
#define HAL_ISP_RESP_COMMON0_GPL_WDMA_DONE   ISP_RESP_C0_GPL_WDMA_DONE_MASK
#define HAL_ISP_RESP_COMMON0_IPC_FRAME_START ISP_RESP_C0_IPC_FRAME_START_MASK
#define HAL_ISP_RESP_COMMON0_IPC_FRAME_DONE  ISP_RESP_C0_IPC_FRAME_DONE_MASK
#define HAL_ISP_RESP_COMMON0_IPC_CH0_START   ISP_RESP_C0_IPC_CH0_START_MASK
#define HAL_ISP_RESP_COMMON0_IPC_CH0_END     ISP_RESP_C0_IPC_CH0_END_MASK
#define HAL_ISP_RESP_COMMON0_EVENT_ALL \
    (HAL_ISP_RESP_COMMON0_AE_STATIC_DONE | HAL_ISP_RESP_COMMON0_AE_HIST_DONE | \
     HAL_ISP_RESP_COMMON0_STOP | HAL_ISP_RESP_COMMON0_GPL_WDMA_DONE | \
     HAL_ISP_RESP_COMMON0_IPC_FRAME_START | HAL_ISP_RESP_COMMON0_IPC_FRAME_DONE | \
     HAL_ISP_RESP_COMMON0_IPC_CH0_START | HAL_ISP_RESP_COMMON0_IPC_CH0_END)
/** @} */

/** @name RESP UNUSUAL_0 event masks.
 *  @{
 */
#define HAL_ISP_RESP_UNUSUAL0_IPC_SIZE_ERROR ISP_RESP_U0_IPC_SIZE_ERR_MASK
#define HAL_ISP_RESP_UNUSUAL0_IPC_OVERFLOW   ISP_RESP_U0_IPC_OVERFLOW_MASK
#define HAL_ISP_RESP_UNUSUAL0_AE_ERROR       ISP_RESP_U0_AE_ERR_MASK
#define HAL_ISP_RESP_UNUSUAL0_AE_HIST_ERROR  ISP_RESP_U0_AE_HIST_ERR_MASK
#define HAL_ISP_RESP_UNUSUAL0_EVENT_ALL \
    (HAL_ISP_RESP_UNUSUAL0_IPC_SIZE_ERROR | HAL_ISP_RESP_UNUSUAL0_IPC_OVERFLOW | \
     HAL_ISP_RESP_UNUSUAL0_AE_ERROR | HAL_ISP_RESP_UNUSUAL0_AE_HIST_ERROR)
/** @} */

/** @name RESP BACKUP_0 event masks.
 *  @{
 */
#define HAL_ISP_RESP_BACKUP0_DMSC_FRAME_DONE ISP_RESP_B0_DMSC_FRAME_DONE_MASK
#define HAL_ISP_RESP_BACKUP0_AE_FRAME_DONE   ISP_RESP_B0_AE_FRAME_DONE_MASK
#define HAL_ISP_RESP_BACKUP0_EVENT_ALL \
    (HAL_ISP_RESP_BACKUP0_DMSC_FRAME_DONE | HAL_ISP_RESP_BACKUP0_AE_FRAME_DONE)
/** @} */

/** @brief SDK default RESP COMMON_0 enabled events. */
#define HAL_ISP_RESP_DEFAULT_COMMON0_EVENTS HAL_ISP_RESP_COMMON0_GPL_WDMA_DONE
/** @brief SDK default RESP UNUSUAL_0 enabled events. */
#define HAL_ISP_RESP_DEFAULT_UNUSUAL0_EVENTS 0U
/** @brief SDK default RESP BACKUP_0 enabled events. */
#define HAL_ISP_RESP_DEFAULT_BACKUP0_EVENTS  0U
/** @brief SDK default RESP COMMON_0 CPU interrupt mask register value (GPL_WDMA_DONE). */
#define HAL_ISP_RESP_DEFAULT_COMMON0_CPU_EVENTS HAL_ISP_RESP_COMMON0_GPL_WDMA_DONE
/** @brief SDK default RESP UNUSUAL_0 CPU interrupt mask register value. */
#define HAL_ISP_RESP_DEFAULT_UNUSUAL0_CPU_EVENTS 0U
/** @brief SDK default RESP BACKUP_0 CPU interrupt mask register value. */
#define HAL_ISP_RESP_DEFAULT_BACKUP0_CPU_EVENTS 0U

/**
 * @brief RESP interrupt event masks grouped by hardware interrupt bank.
 */
typedef struct {
    /** COMMON_0 events. Use HAL_ISP_RESP_COMMON0_* masks. */
    uint32_t common0;
    /** UNUSUAL_0 events. Use HAL_ISP_RESP_UNUSUAL0_* masks. */
    uint32_t unusual0;
    /** BACKUP_0 events. Use HAL_ISP_RESP_BACKUP0_* masks. */
    uint32_t backup0;
} hal_isp_resp_event_masks_t;

/**
 * @brief HAL configuration for one RESP interrupt instance.
 */
typedef struct {
    /** ISP register block pointer, for example `ISP0` or `ISP1`. */
    isp_regs_t *ispx;
    /** RESP event sources to enable, grouped by hardware bank. */
    hal_isp_resp_event_masks_t enable_events;
    /** RESP events allowed to raise CPU interrupts, grouped by hardware bank. */
    hal_isp_resp_event_masks_t cpu_events;
    /** true to clear all RESP interrupt state before enabling configured sources. */
    bool clear_all_before_enable;
} hal_isp_resp_config_t;

/**
 * @brief SDK default RESP enabled-event mask initializer.
 * @note Users can edit the HAL_ISP_RESP_DEFAULT_*_EVENTS macros above to change
 *       the default event groups returned by hal_isp_resp_struct_init().
 */
#define HAL_ISP_RESP_DEFAULT_EVENT_MASKS_INIT                                      \
    {                                                                              \
        .common0  = HAL_ISP_RESP_DEFAULT_COMMON0_EVENTS, /* COMMON_0 events. */    \
        .unusual0 = HAL_ISP_RESP_DEFAULT_UNUSUAL0_EVENTS, /* UNUSUAL_0 events. */  \
        .backup0  = HAL_ISP_RESP_DEFAULT_BACKUP0_EVENTS, /* BACKUP_0 events. */    \
    }

/**
 * @brief SDK default RESP CPU interrupt mask initializer.
 * @note The old ISP driver programs the raw INT_MASK registers to 0 by default.
 */
#define HAL_ISP_RESP_DEFAULT_CPU_EVENT_MASKS_INIT                                          \
    {                                                                                      \
        .common0  = HAL_ISP_RESP_DEFAULT_COMMON0_CPU_EVENTS, /* COMMON_0 CPU mask. */      \
        .unusual0 = HAL_ISP_RESP_DEFAULT_UNUSUAL0_CPU_EVENTS, /* UNUSUAL_0 CPU mask. */    \
        .backup0  = HAL_ISP_RESP_DEFAULT_BACKUP0_CPU_EVENTS, /* BACKUP_0 CPU mask. */      \
    }

/**
 * @brief SDK default RESP configuration initializer.
 * @note Users can edit this initializer to change the default values returned
 *       by hal_isp_resp_struct_init().
 */
#define HAL_ISP_RESP_DEFAULT_CONFIG_INIT                            \
    {                                                               \
        .ispx = ISP0, /* Default ISP instance. */                   \
        .enable_events = HAL_ISP_RESP_DEFAULT_EVENT_MASKS_INIT,     \
        .cpu_events = HAL_ISP_RESP_DEFAULT_CPU_EVENT_MASKS_INIT,    \
        .clear_all_before_enable = true, /* Clear pending state. */ \
    }

/**
 * @brief RESP pixel position counter value.
 */
typedef struct {
    /** Horizontal counter value. */
    uint32_t hcount;
    /** Vertical counter value. */
    uint32_t vcount;
} hal_isp_resp_position_t;

/**
 * @brief Decoded RESP COMMON_0 pending interrupt state.
 */
typedef struct {
    /** Pending COMMON_0 events. Use HAL_ISP_RESP_COMMON0_* masks. */
    uint32_t events;
    /** true when any COMMON_0 pending bit is set. */
    bool has_pending;
    /** true when AE static-done is pending. */
    bool ae_static_done;
    /** true when AE histogram-done is pending. */
    bool ae_hist_done;
    /** true when ISP stop is pending. */
    bool stop;
    /** true when GPL_WDMA done is pending. */
    bool gpl_wdma_done;
    /** true when IPC frame-start is pending. */
    bool ipc_frame_start;
    /** true when IPC frame-done is pending. */
    bool ipc_frame_done;
    /** true when IPC channel-0 start is pending. */
    bool ipc_ch0_start;
    /** true when IPC channel-0 end is pending. */
    bool ipc_ch0_end;
} hal_isp_resp_common0_pending_t;

/**
 * @brief Decoded RESP UNUSUAL_0 pending interrupt state.
 */
typedef struct {
    /** Pending UNUSUAL_0 events. Use HAL_ISP_RESP_UNUSUAL0_* masks. */
    uint32_t events;
    /** true when any UNUSUAL_0 pending bit is set. */
    bool has_pending;
    /** true when IPC size-error is pending. */
    bool ipc_size_error;
    /** true when IPC overflow is pending. */
    bool ipc_overflow;
    /** true when AE error is pending. */
    bool ae_error;
    /** true when AE histogram error is pending. */
    bool ae_hist_error;
} hal_isp_resp_unusual0_pending_t;

/**
 * @brief Decoded RESP BACKUP_0 pending interrupt state.
 */
typedef struct {
    /** Pending BACKUP_0 events. Use HAL_ISP_RESP_BACKUP0_* masks. */
    uint32_t events;
    /** true when any BACKUP_0 pending bit is set. */
    bool has_pending;
    /** true when DMSC frame-done is pending. */
    bool dmsc_frame_done;
    /** true when AE frame-done is pending. */
    bool ae_frame_done;
} hal_isp_resp_backup0_pending_t;

/**
 * @brief Decoded RESP pending state across COMMON_0, UNUSUAL_0, and BACKUP_0.
 */
typedef struct {
    /** Decoded COMMON_0 pending state. */
    hal_isp_resp_common0_pending_t common0;
    /** Decoded UNUSUAL_0 pending state. */
    hal_isp_resp_unusual0_pending_t unusual0;
    /** Decoded BACKUP_0 pending state. */
    hal_isp_resp_backup0_pending_t backup0;
    /** true when any RESP pending bit is set. */
    bool has_pending;
} hal_isp_resp_pending_t;

/**
 * @brief Fill a RESP configuration payload with SDK default values.
 * @param config RESP configuration payload to fill.
 * @note The default enables GPL_WDMA done and leaves CPU interrupt masks at 0,
 *       matching the old ISP driver's resp_init().
 */
void hal_isp_resp_struct_init(hal_isp_resp_config_t *config);

/**
 * @brief Configure RESP event enables and CPU interrupt masks.
 * @param config RESP configuration payload.
 * @return IM_OK on success, otherwise an error code.
 * @note Event masks are grouped the same way as RESP hardware interrupt banks.
 */
error_code_t hal_isp_resp_configure(const hal_isp_resp_config_t *config);

/**
 * @brief Clear all RESP interrupt state groups.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_resp_clear_all(isp_regs_t *ispx);

/**
 * @brief Read RESP COMMON_0 pending events.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @param events_out Output pending events. Uses HAL_ISP_RESP_COMMON0_* masks.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_resp_read_common0_events(const isp_regs_t *ispx, uint32_t *events_out);

/**
 * @brief Read RESP UNUSUAL_0 pending events.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @param events_out Output pending events. Uses HAL_ISP_RESP_UNUSUAL0_* masks.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_resp_read_unusual0_events(const isp_regs_t *ispx, uint32_t *events_out);

/**
 * @brief Read RESP BACKUP_0 pending events.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @param events_out Output pending events. Uses HAL_ISP_RESP_BACKUP0_* masks.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_resp_read_backup0_events(const isp_regs_t *ispx, uint32_t *events_out);

/**
 * @brief Clear selected RESP COMMON_0 pending events.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @param events COMMON_0 events to clear. Uses HAL_ISP_RESP_COMMON0_* masks.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_resp_clear_common0_events(isp_regs_t *ispx, uint32_t events);

/**
 * @brief Clear selected RESP UNUSUAL_0 pending events.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @param events UNUSUAL_0 events to clear. Uses HAL_ISP_RESP_UNUSUAL0_* masks.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_resp_clear_unusual0_events(isp_regs_t *ispx, uint32_t events);

/**
 * @brief Clear selected RESP BACKUP_0 pending events.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @param events BACKUP_0 events to clear. Uses HAL_ISP_RESP_BACKUP0_* masks.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_resp_clear_backup0_events(isp_regs_t *ispx, uint32_t events);

/**
 * @brief Read one RESP position counter.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @param index Position counter index, 0 through HAL_ISP_RESP_POS_COUNT - 1.
 * @param position_out Output decoded position counter value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_resp_read_position(const isp_regs_t *ispx, uint8_t index,
                                        hal_isp_resp_position_t *position_out);

/**
 * @brief Read and decode RESP pending interrupt state.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @param pending_out Output decoded pending state.
 * @return IM_OK on success, otherwise an error code.
 * @note This API reads state registers only. It does not clear pending bits unless
 *       read-clear mode has been enabled at the LL level.
 */
error_code_t hal_isp_resp_read_pending(const isp_regs_t *ispx, hal_isp_resp_pending_t *pending_out);

/**
 * @brief Clear pending RESP interrupts described by a decoded pending snapshot.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @param pending Pending snapshot previously returned by hal_isp_resp_read_pending().
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_resp_clear_pending(isp_regs_t *ispx, const hal_isp_resp_pending_t *pending);

/**
 * @brief Dump all named RESP registers with INFO log level.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @return IM_OK on success, otherwise an error code.
 * @note This API returns IM_ERR_UNSUPPORTED unless CONFIG_SDK_ENABLE_DEBUG_HELPERS
 *       and CONFIG_VIC_ENABLE_DEBUG_HELPERS are both enabled.
 */
error_code_t hal_isp_resp_regs_dump(const isp_regs_t *ispx);

#ifdef __cplusplus
}
#endif

#endif /* HAL_ISP_RESP_H */
