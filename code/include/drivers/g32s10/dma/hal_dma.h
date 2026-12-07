/**
 * @file hal_dma.h
 * @brief HAL APIs for the G32S10 DMA controllers.
 *
 * This is the hardware-facing interface for custom middleware and advanced
 * users. Normal SDK code should use im_dma.h. HAL DMA never registers SoC
 * IRQs and its controller initialization is process-lifetime; there is no
 * global HAL DMA deinitialization API.
 */
#ifndef HAL_DMA_H
#define HAL_DMA_H

#include <stdbool.h>
#include <stdint.h>

#include "im_cache.h"
#include "dma_regs.h"
#include "im_config.h"
#include "im_error.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Number of channels exposed by each DMA controller. */
#define HAL_DMA_CHANNEL_COUNT DMA_CHANNEL_COUNT
/** @brief Descriptor count used by a normal single-descriptor transfer. */
#define HAL_DMA_DESCRIPTOR_COUNT 1U
/** @brief Maximum descriptor count accepted by linked and cyclic transfers. */
#define HAL_DMA_MAX_DESCRIPTOR_COUNT 128U
/**
 * @brief Select PDMA autonomous transfer sizing (DCM.TSZ=7, DCM.RDIL=5).
 *
 * This hardware mode requires HAL_DMA_BUS_WIDTH_32BIT and an 8-byte-aligned
 * transfer length. Transfer lengths remain expressed in bytes.
 */
#define HAL_DMA_UNIT_SIZE_AUTO 0U
/** @brief Public byte size of one DMA descriptor buffer slot. */
#define HAL_DMA_DESCRIPTOR_SIZE 32U
/** @brief Required alignment for caller-provided descriptor buffers. */
#define HAL_DMA_DESCRIPTOR_ALIGN IM_CACHE_MAX_LINE_SIZE_BYTES
/** @brief Calculate descriptor buffer bytes for @p count descriptors. */
#define HAL_DMA_DESCRIPTOR_BUFFER_SIZE(count) \
    ((((count) * HAL_DMA_DESCRIPTOR_SIZE) + (HAL_DMA_DESCRIPTOR_ALIGN - 1U)) & \
     ~(HAL_DMA_DESCRIPTOR_ALIGN - 1U))

/** @brief Default switch for optional DMA debug helper APIs. */
#ifndef CONFIG_DMA_ENABLE_DEBUG_HELPERS
#define CONFIG_DMA_ENABLE_DEBUG_HELPERS  (0U)
#endif

/**
 * @brief DMA request source identifiers.
 */
typedef enum {
    HAL_DMA_REQUEST_TPC_SHIFT_TX = 0x00U,      /* 0b000000: TPC shift mode TX-fifo-empty transfer request. */
    HAL_DMA_REQUEST_TPC_DEST_TX = 0x01U,       /* 0b000001: TPC dest mode TX-fifo-empty transfer request. */
    HAL_DMA_REQUEST_TPC_STEP_MOTO0_TX = 0x02U, /* 0b000010: TPC Step Moto0 mode TX-fifo-empty transfer request. */
    HAL_DMA_REQUEST_TPC_STEP_MOTO1_TX = 0x03U, /* 0b000011: TPC Step Moto1 mode TX-fifo-empty transfer request. */
    HAL_DMA_REQUEST_AES0_TX = 0x04U,           /* 0b000100: AES0 transmit-fifo-empty transfer request. */
    HAL_DMA_REQUEST_AES1_TX = 0x05U,           /* 0b000101: AES1 transmit-fifo-empty transfer request. */
    HAL_DMA_REQUEST_HASH_TX = 0x06U,           /* 0b000110: HASH transmit-fifo-empty transfer request. */
    HAL_DMA_REQUEST_MEM = 0x08U,               /* 0b001000: Auto-request. (external address external address) */
    HAL_DMA_REQUEST_UART2_TX = 0x09U,          /* 0b001001: UART2 transmit-fifo-empty transfer request. (external address -> UTHR) */
    HAL_DMA_REQUEST_UART2_RX = 0x0AU,          /* 0b001010: UART2 receive-fifo-full transfer request. (URBR -> external address) */
    HAL_DMA_REQUEST_UART3_TX = 0x0BU,          /* 0b001011: UART3 transmit-fifo-empty transfer request. (external address -> UTHR) */
    HAL_DMA_REQUEST_UART3_RX = 0x0CU,          /* 0b001100: UART3 receive-fifo-full transfer request. (URBR -> external address) */
    HAL_DMA_REQUEST_UART4_TX = 0x0DU,          /* 0b001101: UART4 transmit-fifo-empty transfer request. (external address -> UTHR) */
    HAL_DMA_REQUEST_UART4_RX = 0x0EU,          /* 0b001110: UART4 receive-fifo-full transfer request. (URBR -> external address) */
    HAL_DMA_REQUEST_UART5_TX = 0x0FU,          /* 0b001111: UART5 transmit-fifo-empty transfer request. (external address -> UTHR) */
    HAL_DMA_REQUEST_UART5_RX = 0x10U,          /* 0b010000: UART5 receive-fifo-full transfer request. (URBR -> external address) */
    HAL_DMA_REQUEST_UART6_TX = 0x11U,          /* 0b010001: UART6 transmit-fifo-empty transfer request. (external address -> UTHR) */
    HAL_DMA_REQUEST_UART6_RX = 0x12U,          /* 0b010010: UART6 receive-fifo-full transfer request. (URBR -> external address) */
    HAL_DMA_REQUEST_UART7_TX = 0x13U,          /* 0b010011: UART7 transmit-fifo-empty transfer request. (external address -> UTHR) */
    HAL_DMA_REQUEST_UART7_RX = 0x14U,          /* 0b010100: UART7 receive-fifo-full transfer request. (URBR -> external address) */
    HAL_DMA_REQUEST_SSI1_TX = 0x15U,           /* 0b010101: SSI1 (SPI1) transmit-fifo-empty transfer request. */
    HAL_DMA_REQUEST_SSI1_RX = 0x16U,           /* 0b010110: SSI1 (SPI1) receive-fifo-full transfer request. */
    HAL_DMA_REQUEST_SSI_SLV1_TX = 0x17U,       /* 0b010111: SSI SLV1 (SPI SLV1) transmit-fifo-empty transfer request. */
    HAL_DMA_REQUEST_SSI_SLV1_RX = 0x18U,       /* 0b011000: SSI SLV1 (SPI SLV1) receive-fifo-full transfer request. */
    HAL_DMA_REQUEST_CAN0_TX = 0x19U,           /* 0b011001: CAN0 transmit-fifo-empty transfer request. */
    HAL_DMA_REQUEST_CAN0_RX = 0x1AU,           /* 0b011010: CAN0 receive-fifo-full transfer request, 4 or 1 word according to rx_single input port. */
    HAL_DMA_REQUEST_CAN1_TX = 0x1BU,           /* 0b011011: CAN1 transmit-fifo-empty transfer request. */
    HAL_DMA_REQUEST_CAN1_RX = 0x1CU,           /* 0b011100: CAN1 receive-fifo-full transfer request, 4 or 1 word according to rx_single input port. */
    HAL_DMA_REQUEST_I2C1_TX = 0x1DU,           /* 0b011101: I2C1 transmit-fifo-empty transfer request. */
    HAL_DMA_REQUEST_I2C1_RX = 0x1EU,           /* 0b011110: I2C1 receive-fifo-full transfer request. */
    HAL_DMA_REQUEST_I2C2_TX = 0x1FU,           /* 0b011111: I2C2 transmit-fifo-empty transfer request. */
    HAL_DMA_REQUEST_I2C2_RX = 0x20U,           /* 0b100000: I2C2 receive-fifo-full transfer request. */
    HAL_DMA_REQUEST_PWMA_TX = 0x21U,           /* 0b100001: PWMA transmit-fifo-empty transfer request. */
    HAL_DMA_REQUEST_UART0_TX = 0x22U,          /* 0b100010: UART0 transmit-fifo-empty transfer request. (external address -> UTHR) */
    HAL_DMA_REQUEST_UART0_RX = 0x23U,          /* 0b100011: UART0 receive-fifo-full transfer request. (URBR -> external address) */
    HAL_DMA_REQUEST_UART1_TX = 0x24U,          /* 0b100100: UART1 transmit-fifo-empty transfer request. (external address -> UTHR) */
    HAL_DMA_REQUEST_UART1_RX = 0x25U,          /* 0b100101: UART1 receive-fifo-full transfer request. (URBR -> external address) */
    HAL_DMA_REQUEST_SSI0_TX = 0x26U,           /* 0b100110: SSI0 (SPI0) transmit-fifo-empty transfer request. */
    HAL_DMA_REQUEST_SSI0_RX = 0x27U,           /* 0b100111: SSI0 (SPI0) receive-fifo-full transfer request. */
    HAL_DMA_REQUEST_SSI_SLV0_TX = 0x28U,       /* 0b101000: SSI SLV0 (SPI SLV0) transmit-fifo-empty transfer request. */
    HAL_DMA_REQUEST_SSI_SLV0_RX = 0x29U,       /* 0b101001: SSI SLV0 (SPI SLV0) rx-fifo-full transfer request. */
    HAL_DMA_REQUEST_ADC0_SEQ1_RX = 0x2AU,      /* 0b101010: ADC0 SEQ1 rx-fifo-full transfer request. */
    HAL_DMA_REQUEST_ADC0_SEQ2_RX = 0x2BU,      /* 0b101011: ADC0 SEQ2 rx-fifo-full transfer request. */
    HAL_DMA_REQUEST_ADC1_SEQ1_RX = 0x2CU,      /* 0b101100: ADC1 SEQ1 rx-fifo-full transfer request. */
    HAL_DMA_REQUEST_ADC1_SEQ2_RX = 0x2DU,      /* 0b101101: ADC1 SEQ2 rx-fifo-full transfer request. */
    HAL_DMA_REQUEST_I2C0_TX = 0x2EU,           /* 0b101110: I2C0 transmit-fifo-empty transfer request. */
    HAL_DMA_REQUEST_I2C0_RX = 0x2FU,           /* 0b101111: I2C0 receive-fifo-full transfer request. */
    HAL_DMA_REQUEST_AIC_TX = 0x44U,            /* 0b1000100: AIC TX-fifo-empty transfer request. */
    HAL_DMA_REQUEST_AIC_RX = 0x45U,            /* 0b1000101: AIC RX-fifo-full transfer request in normal mode. */
    HAL_DMA_REQUEST_RESERVE = 0x46U,           /* 0b1000110: reserved. */
    HAL_DMA_REQUEST_AIC_RX_LOOPBACK = 0x47U,   /* 0b1000111: AIC RX-fifo-full transfer request in loopback mode. */
} hal_dma_request_t;

/**
 * @brief DMA controller identifiers used when servicing controller IRQs.
 */
typedef enum {
    HAL_DMA_CONTROLLER_PDMA0 = 0U,
    HAL_DMA_CONTROLLER_PDMA1 = 1U,
    HAL_DMA_CONTROLLER_COUNT = DMA_CONTROLLER_COUNT,
} hal_dma_controller_t;


/**
 * @brief DMA bus width selection.
 */
typedef enum {
    HAL_DMA_BUS_WIDTH_32BIT = 0,
    HAL_DMA_BUS_WIDTH_8BIT = 1,
    HAL_DMA_BUS_WIDTH_16BIT = 2,
} hal_dma_bus_width_t;

/**
 * @brief DMA controller state seen by the HAL.
 */
typedef enum {
    HAL_DMA_STATE_UNUSED = 0,
    HAL_DMA_STATE_READY,
    HAL_DMA_STATE_BUSY,
} hal_dma_state_t;

/**
 * @brief Most recent DMA event recorded before the optional DMA callback runs.
 */
typedef enum {
    HAL_DMA_EVENT_NONE = 0,
    HAL_DMA_EVENT_DESCRIPTOR_COMPLETE,
    HAL_DMA_EVENT_TRANSFER_COMPLETE,
    HAL_DMA_EVENT_ERROR,
} hal_dma_event_t;

/** @brief DMA callback slots selected by the hardware event type. */
typedef enum {
    HAL_DMA_CALLBACK_DESCRIPTOR_COMPLETE = 0,
    HAL_DMA_CALLBACK_TRANSFER_COMPLETE,
    HAL_DMA_CALLBACK_ERROR,
    HAL_DMA_CALLBACK_COUNT,
} hal_dma_callback_id_t;

/**
 * @brief Snapshot of the most recent DMA event.
 *
 * @note DIP is one pending bit per channel, not a descriptor event counter. A
 *       false @p descriptor_events_coalesced does not prove that no event was
 *       merged before the interrupt handler observed DIP.
 */
typedef struct {
    hal_dma_event_t type;                 /**< Event classification. */
    uint32_t descriptor_index;            /**< Last completed descriptor, or UINT32_MAX when unavailable. */
    uint32_t descriptor_advance;          /**< Minimum descriptor progress since the preceding observed descriptor event. */
    bool descriptor_index_valid;          /**< true when @p descriptor_index was decoded and validated. */
    bool descriptor_events_coalesced;     /**< true only when the observed index proves one or more events were skipped. */
    bool normal_irq_pending;              /**< true when DIRQP was pending for this event. */
    bool descriptor_irq_pending;          /**< true when DIP was pending for this event. */
} hal_dma_event_info_t;

typedef struct hal_dma_handle hal_dma_handle_t;

/**
 * @brief DMA event callback.
 * @param handle DMA handle associated with the event.
 * @param user_ctx User context set by hal_dma_user_data_set().
 * @note This callback runs in PDMA interrupt context and must not block.
 */
typedef void (*hal_dma_callback_t)(hal_dma_handle_t *handle, void *user_ctx);

/**
 * @brief DMA channel open-time configuration.
 */
typedef struct {
    hal_dma_request_t request;       /**< DMA request source, such as UART TX/RX, I2C TX/RX, CAN RX, AIC, or memory auto-request. */
    hal_dma_bus_width_t bus_width;   /**< Shared DMA access width for both source and destination, such as 8-bit, 16-bit, or 32-bit. */
    uint32_t unit_size;              /**< Bytes per transfer unit, or HAL_DMA_UNIT_SIZE_AUTO. */
    void *descriptor;                /**< Caller-provided descriptor buffer for descriptor-mode APIs; NULL for non-descriptor-only use. */
    uint32_t descriptor_capacity;    /**< Descriptor count available in @p descriptor; must be 0 when @p descriptor is NULL. */
} hal_dma_config_t;

/**
 * @brief DMA channel handle.
 */
struct hal_dma_handle {
    hal_dma_request_t request;
    hal_dma_bus_width_t bus_width;
    uint32_t unit_size;
    hal_dma_callback_t callbacks[HAL_DMA_CALLBACK_COUNT];
    void *user_ctx;
    /* Fields below are managed by the HAL; descriptor buffer storage remains caller-owned. */
    uint32_t controller_id;
    uint32_t channel_id;
    hal_dma_state_t state;
    void *descriptor;                /**< Caller-owned descriptor buffer currently used by the HAL. */
    uint32_t descriptor_count;       /**< Descriptor count used by the current transfer. */
    uint32_t descriptor_capacity;    /**< Descriptor capacity provided at open time. */
    uintptr_t src_start;
    uintptr_t dst_start;
    uintptr_t src_end;
    uintptr_t dst_end;
    /* Compact event state managed by the HAL; descriptor storage remains caller-owned. */
    uint8_t last_event;
    uint8_t last_completed_descriptor;
    uint8_t descriptor_event_advance;
    uint8_t descriptor_event_flags;
};

/**
 * @brief Initialize DMA controllers and HAL software state.
 * @return IM_OK on success, otherwise an error code.
 * @note This operation is idempotent and is also performed by hal_dma_open().
 *       It enables the two controller clocks and remains active until system
 *       reset. Individual handles must be closed with hal_dma_close(); there
 *       is deliberately no global deinitialization API for this shared DMA
 *       resource.
 */
error_code_t hal_dma_init(void);

/**
 * @brief Service normal and descriptor pending DMA interrupts for one controller.
 * @param controller DMA controller whose SoC IRQ has fired.
 * @note The platform IRQ entry, middleware, or application ISR must call this
 *       function after wiring both normal and descriptor SoC IRQ lines. HAL
 *       does not register, enable, or release SoC IRQs.
 */
void hal_dma_irq_handler(hal_dma_controller_t controller);

/**
 * @brief Open one DMA channel handle.
 * @param handle DMA handle storage.
 * @param config DMA configuration.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dma_open(hal_dma_handle_t *handle,
                          const hal_dma_config_t *config);

/**
 * @brief Register one DMA hardware-event callback.
 * @param handle Open idle DMA handle.
 * @param callback_id Event slot to update.
 * @param callback Callback to invoke, or NULL to disable this event slot.
 * @return IM_OK on success, otherwise an error code.
 * @note Register callbacks before starting a transfer. Callback execution is
 *       in PDMA interrupt context.
 */
error_code_t hal_dma_callback_register(hal_dma_handle_t *handle,
                                       hal_dma_callback_id_t callback_id,
                                       hal_dma_callback_t callback);

/**
 * @brief Set caller context shared by the registered DMA callbacks.
 * @param handle Open idle DMA handle.
 * @param user_ctx Context passed to each registered callback.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dma_user_data_set(hal_dma_handle_t *handle, void *user_ctx);

/**
 * @brief Close one DMA channel handle.
 * @param handle DMA handle to close.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dma_close(hal_dma_handle_t *handle);

/**
 * @brief Start one descriptor-mode DMA transfer.
 * @param handle DMA handle.
 * @param src Source address.
 * @param dst Destination address.
 * @param len Transfer length in bytes.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dma_start(hal_dma_handle_t *handle,
                           void *src,
                           void *dst,
                           uint32_t len);

/**
 * @brief Start one non-descriptor DMA transfer.
 * @param handle DMA handle.
 * @param src Source address.
 * @param dst Destination address.
 * @param len Transfer length in bytes.
 * @return IM_OK on success, otherwise an error code.
 *
 * This API programs DMA channel registers directly and does not use the
 * caller-provided descriptor buffer. Completion is reported by the DMA callback.
 * Data buffer cache maintenance remains the caller's responsibility.
 * CAN RX requests are not supported in non-descriptor mode.
 */
error_code_t hal_dma_start_nondescriptor(hal_dma_handle_t *handle,
                                         void *src,
                                         void *dst,
                                         uint32_t len);

/**
 * @brief Start one linked DMA transfer split across multiple descriptors.
 * @param handle DMA handle.
 * @param src Source address.
 * @param dst Destination address.
 * @param len Total transfer length in bytes.
 * @param count Descriptor count. @p len must be divisible by @p count.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dma_start_linked(hal_dma_handle_t *handle,
                                  void *src,
                                  void *dst,
                                  uint32_t len,
                                  uint32_t count);

/**
 * @brief Start one cyclic DMA transfer split across multiple descriptors.
 * @param handle DMA handle.
 * @param src Source address.
 * @param dst Destination address.
 * @param len Total transfer length in bytes.
 * @param count Descriptor count. @p len must be divisible by @p count.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dma_start_cyclic(hal_dma_handle_t *handle,
                                  void *src,
                                  void *dst,
                                  uint32_t len,
                                  uint32_t count);

/**
 * @brief Stop a linked/cyclic transfer after the descriptor covering @p mem finishes.
 * @param handle DMA handle.
 * @param mem Source-side memory address used to select the descriptor where LINK is cleared.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dma_stop_after_current_transfer(hal_dma_handle_t *handle,
                                                 void *mem);

/**
 * @brief Stop one active DMA transfer.
 * @param handle DMA handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dma_stop(hal_dma_handle_t *handle);

/**
 * @brief Read the event recorded immediately before the most recent DMA callback.
 * @param handle DMA handle.
 * @param event_out Output event snapshot.
 * @return IM_OK on success, otherwise an error code.
 *
 * A cyclic descriptor completion leaves the handle BUSY. Transfer completion
 * and hardware errors make the handle READY and invalidate its channel ID
 * before the callback runs. The returned fields are copied as one IRQ-safe
 * snapshot; callback context is the recommended use.
 */
error_code_t hal_dma_get_last_event(const hal_dma_handle_t *handle,
                                    hal_dma_event_info_t *event_out);

/**
 * @brief Get the current DMA source address.
 * @param handle DMA handle.
 * @param addr_out Output current source address.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dma_get_src_addr(hal_dma_handle_t *handle,
                                  uintptr_t *addr_out);

/**
 * @brief Get the current DMA destination address.
 * @param handle DMA handle.
 * @param addr_out Output current destination address.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dma_get_dst_addr(hal_dma_handle_t *handle,
                                  uintptr_t *addr_out);

/**
 * @brief Dump DMA channel registers for debugging.
 * @param handle DMA handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dma_dump_regs(const hal_dma_handle_t *handle);

/**
 * @brief Dump DMA descriptors owned by one handle for debugging.
 * @param handle DMA handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dma_dump_desc(const hal_dma_handle_t *handle);

#ifdef __cplusplus
}
#endif

#endif /* HAL_DMA_H */
