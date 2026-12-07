/**
 * @file hal_dsi.h
 * @brief HAL APIs for the G32S10 MIPI DSI host and D-PHY TX.
 */
#ifndef HAL_DSI_H
#define HAL_DSI_H

#include "dphy_tx_regs.h"
#include "dsi_regs.h"
#include "im_config.h"
#include "im_error.h"
#include "lcd_panel.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Default switch for optional DSI debug helper APIs. */
#ifndef CONFIG_DSI_ENABLE_DEBUG_HELPERS
#define CONFIG_DSI_ENABLE_DEBUG_HELPERS (0U)
#endif

/**
 * @brief Supported DSI command packet data types.
 */
typedef enum {
    HAL_DSI_PACKET_GEN_SHORT_WRITE_0_PARAM = 0x03,
    HAL_DSI_PACKET_GEN_READ_0_PARAM        = 0x04,
    HAL_DSI_PACKET_DCS_READ_0_PARAM        = 0x06,
    HAL_DSI_PACKET_GEN_SHORT_WRITE_1_PARAM = 0x13,
    HAL_DSI_PACKET_GEN_READ_1_PARAM        = 0x14,
    HAL_DSI_PACKET_GEN_SHORT_WRITE_2_PARAM = 0x23,
    HAL_DSI_PACKET_GEN_READ_2_PARAM        = 0x24,
    HAL_DSI_PACKET_DCS_SHORT_WRITE_0_PARAM = 0x05,
    HAL_DSI_PACKET_DCS_SHORT_WRITE_1_PARAM = 0x15,
    HAL_DSI_PACKET_GEN_LONG_WRITE          = 0x29,
    HAL_DSI_PACKET_DCS_LONG_WRITE          = 0x39,
    HAL_DSI_PACKET_SET_MAX_RETURN_SIZE     = 0x37,
} hal_dsi_packet_type_t;

/**
 * @brief Initialize the single DSI HAL instance and configure host/DPHY.
 * @param dsix  DSI host register base.
 * @param phyx  Internal D-PHY TX register base (MIPI_DPHY_TX).
 * @param panel Panel descriptor with DSI timing and link configuration.
 * @return IM_OK on success; error code otherwise.
 */
error_code_t hal_dsi_init(dsi_regs_t *dsix, dphy_tx_regs_t *phyx, const lcd_panel_t *panel);

/**
 * @brief Deinitialize the DSI host and D-PHY TX.
 * @param dsix DSI host register base passed to hal_dsi_init().
 * @return IM_OK on success; error code otherwise.
 */
error_code_t hal_dsi_deinit(dsi_regs_t *dsix);

/**
 * @brief Put the D-PHY into TTL pass-through mode for a parallel panel.
 *
 * Parallel RGB and SLCD panels on this SoC use the MIPI composite pads. The
 * D-PHY must drive those pads in TTL mode; the DSI host packet path stays idle.
 *
 * @param dsix DSI host register base (MIPI_DSI).
 * @param phyx D-PHY TX register base (MIPI_DPHY_TX).
 * @return IM_OK on success, IM_ERR_BUSY while a MIPI link is active, or the
 *         clock/programming error.
 * @note Idempotent. Mutually exclusive with hal_dsi_init().
 */
error_code_t hal_dsi_ttl_mode_init(dsi_regs_t *dsix, dphy_tx_regs_t *phyx);

/**
 * @brief Leave TTL pass-through mode and power down the shared D-PHY.
 * @param dsix DSI host register base passed to hal_dsi_ttl_mode_init().
 * @param phyx D-PHY TX register base passed to hal_dsi_ttl_mode_init().
 * @return IM_OK on success, IM_ERR_BUSY while a MIPI link still owns the PHY.
 * @note Safe to call when pass-through was never started.
 */
error_code_t hal_dsi_ttl_mode_deinit(dsi_regs_t *dsix, dphy_tx_regs_t *phyx);

/**
 * @brief Enter command mode and use low-power lanes for command packets.
 * @param dsix DSI host register base passed to hal_dsi_init().
 * @return IM_OK on success; error code otherwise.
 */
error_code_t hal_dsi_enter_command_mode(dsi_regs_t *dsix);

/**
 * @brief Configure video timing and enter video mode.
 * @param dsix  DSI host register base passed to hal_dsi_init().
 * @param panel Panel descriptor with DSI video timing.
 * @return IM_OK on success; error code otherwise.
 */
error_code_t hal_dsi_enter_video_mode(dsi_regs_t *dsix, const lcd_panel_t *panel);

/**
 * @brief Send one DSI command packet.
 * @param dsix       DSI host register base passed to hal_dsi_init().
 * @param vc         Virtual channel ID, range 0-3.
 * @param packet     Packet descriptor. Long packets require payload != NULL.
 * @param timeout_us Maximum FIFO wait time in microseconds.
 * @return IM_OK on success; error code otherwise.
 */
error_code_t hal_dsi_send_packet(dsi_regs_t *dsix, uint8_t vc,
                                 const lcd_panel_dsi_packet_t *packet,
                                 uint32_t timeout_us);

/**
 * @brief Send one DSI read command and fetch its response payload.
 * @param dsix       DSI host register base passed to hal_dsi_init().
 * @param vc         Virtual channel ID, range 0-3.
 * @param packet     Read packet descriptor.
 * @param data_out   Output buffer for response bytes.
 * @param data_len   Number of response bytes to read.
 * @param timeout_us Maximum FIFO wait time in microseconds.
 * @return IM_OK on success; error code otherwise.
 */
error_code_t hal_dsi_read_packet(dsi_regs_t *dsix, uint8_t vc,
                                 const lcd_panel_dsi_packet_t *packet,
                                 uint8_t *data_out, uint32_t data_len,
                                 uint32_t timeout_us);

/**
 * @brief Send all DSI initialization packets listed by the panel.
 * @param dsix       DSI host register base passed to hal_dsi_init().
 * @param panel      Panel descriptor with dsi_init_packets.
 * @param timeout_us Maximum FIFO wait time in microseconds per FIFO access.
 * @return IM_OK on success; error code otherwise.
 */
error_code_t hal_dsi_send_init_packets(dsi_regs_t *dsix, const lcd_panel_t *panel,
                                       uint32_t timeout_us);

/**
 * @brief Request D-PHY clock and data lanes to enter ULPM.
 * @param dsix DSI host register base passed to hal_dsi_init().
 * @return IM_OK on success; error code otherwise.
 */
error_code_t hal_dsi_enter_ulpm(dsi_regs_t *dsix);

/**
 * @brief Request D-PHY clock and data lanes to exit ULPM.
 * @param dsix DSI host register base passed to hal_dsi_init().
 * @return IM_OK on success; error code otherwise.
 */
error_code_t hal_dsi_exit_ulpm(dsi_regs_t *dsix);

/**
 * @brief Read PHY_STATUS (0x0B0).
 * @param dsix       DSI host register base passed to hal_dsi_init().
 * @param status_out Output PHY_STATUS value.
 * @return IM_OK on success; error code otherwise.
 */
error_code_t hal_dsi_get_dphy_status(dsi_regs_t *dsix, uint32_t *status_out);

/**
 * @brief Read CMD_PKT_STATUS (0x074).
 * @param dsix       DSI host register base passed to hal_dsi_init().
 * @param status_out Output CMD_PKT_STATUS value.
 * @return IM_OK on success; error code otherwise.
 */
error_code_t hal_dsi_get_command_status(dsi_regs_t *dsix, uint32_t *status_out);

/**
 * @brief Read INT_ST0 (0x0BC) and INT_ST1 (0x0C0).
 * @param dsix        DSI host register base passed to hal_dsi_init().
 * @param status0_out Output INT_ST0 value.
 * @param status1_out Output INT_ST1 value.
 * @return IM_OK on success; error code otherwise.
 */
error_code_t hal_dsi_get_irq_status(dsi_regs_t *dsix, uint32_t *status0_out,
                                    uint32_t *status1_out);

/**
 * @brief Dump DSI host register state to the log.
 * @param dsix DSI host register base.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when @p dsix is invalid,
 *         or IM_ERR_UNSUPPORTED when debug helpers are disabled.
 * @note This function logs output only when both CONFIG_SDK_ENABLE_DEBUG_HELPERS
 *       and CONFIG_DSI_ENABLE_DEBUG_HELPERS are enabled.
 */
error_code_t hal_dsi_dump_regs(dsi_regs_t *dsix);

#ifdef __cplusplus
}
#endif

#endif /* HAL_DSI_H */
