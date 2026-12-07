/**
 * @file lcd_panel.h
 * @brief G32S10 LCD panel description shared by panel drivers and fb middleware.
 */
#ifndef LCD_PANEL_H
#define LCD_PANEL_H

#include <stdint.h>

#include "im_error.h"
#include "fb.h"

#ifdef __cplusplus
extern "C" {
#endif

struct lcd_panel;

/**
 * @brief Panel transport interface.
 *
 * DSI panels receive the DPU TFT/DPI output through the MIPI DSI host.
 */
typedef enum {
    LCD_PANEL_IF_TFT  = 1, /**< Parallel TFT/DPI panel. */
    LCD_PANEL_IF_SLCD = 2, /**< Smart LCD/DBI panel. */
    LCD_PANEL_IF_DSI  = 3, /**< MIPI DSI panel. */
} lcd_panel_interface_t;

/**
 * @brief SLCD output pixel format -- SLCD_CFG (0xA000) PIX_FMT (22:21).
 */
typedef enum {
    LCD_PANEL_OUT_RGB565 = 0,
    LCD_PANEL_OUT_RGB666 = 1,
    LCD_PANEL_OUT_RGB888 = 2,
} lcd_panel_output_format_t;

/**
 * @brief RGB component order on the panel interface -- TFT_CFG (0x9010) COLOR_EVEN (21:19) /
 * COLOR_ODD (18:16).
 */
typedef enum {
    LCD_PANEL_ORDER_RGB = 0, /**< 000: RGB->RGB */
    LCD_PANEL_ORDER_RBG,     /**< 001: RGB->RBG */
    LCD_PANEL_ORDER_BGR,     /**< 010: RGB->BGR */
    LCD_PANEL_ORDER_BRG,     /**< 011: RGB->BRG */
    LCD_PANEL_ORDER_GBR,     /**< 100: RGB->GBR */
    LCD_PANEL_ORDER_GRB,     /**< 101: RGB->GRB */
} lcd_panel_order_t;

/**
 * @brief Signal sampling edge.
 */
typedef enum {
    LCD_PANEL_EDGE_FALLING = 0,
    LCD_PANEL_EDGE_RISING,
} lcd_panel_edge_t;

/**
 * @brief Signal active level.
 */
typedef enum {
    LCD_PANEL_LEVEL_LOW = 0,
    LCD_PANEL_LEVEL_HIGH,
} lcd_panel_level_t;

/**
 * @brief Smart LCD MCU bus type (DBI protocol) -- SLCD_CFG (0xA000) DBI_TYPE (25:23).
 */
typedef enum {
    LCD_PANEL_DBI_6800      = 1, /**< 001: type-A (6800) */
    LCD_PANEL_DBI_8080      = 2, /**< 010: type-B (8080, default) */
    LCD_PANEL_DBI_SPI_3WIRE = 4, /**< 100: type-C (SPI 3-line) */
    LCD_PANEL_DBI_SPI_4WIRE = 5, /**< 101: type-C (SPI 4-line) */
} lcd_panel_dbi_type_t;

/**
 * @brief Smart LCD command/data pin polarity -- SLCD_CFG (0xA000) DC_MD (9).
 */
typedef enum {
    LCD_PANEL_DC_CMD_LOW_DATA_HIGH = 0,
    LCD_PANEL_DC_CMD_HIGH_DATA_LOW,
} lcd_panel_dc_polarity_t;

/**
 * @brief Smart LCD MCU data or command bus width -- SLCD_CFG (0xA000) CWIDTH (2:0) / DWIDTH (5:3).
 */
typedef enum {
    LCD_PANEL_MCU_WIDTH_8BITS  = 0, /**< 000: 8 bits */
    LCD_PANEL_MCU_WIDTH_9BITS  = 1, /**< 001: 9 bits */
    LCD_PANEL_MCU_WIDTH_16BITS = 2, /**< 010: 16 bits */
} lcd_panel_mcu_width_t;

/**
 * @brief TFT output mode -- TFT_CFG (0x9010) MODE (2:0).
 */
typedef enum {
    LCD_PANEL_TFT_24BITS             = 0, /**< 000: 24-bit parallel */
    LCD_PANEL_TFT_18BITS             = 1, /**< 001: 18-bit parallel */
    LCD_PANEL_TFT_16BITS             = 2, /**< 010: 16-bit parallel */
    LCD_PANEL_TFT_8BITS_SERIAL       = 4, /**< 100: 8-bit serial, no dummy */
    LCD_PANEL_TFT_8BITS_DUMMY_SERIAL = 5, /**< 101: 8-bit serial, with dummy */
} lcd_panel_tft_mode_t;

/**
 * @brief Tearing effect signal source -- abstract control, mapped to SLCD_CFG TE_SWITCH /
 * TE_SWITCH_MIPI + GPIO.
 */
typedef enum {
    LCD_PANEL_TE_DISABLED = 0,
    LCD_PANEL_TE_GPIO_IRQ,
    LCD_PANEL_TE_LCDC,
} lcd_panel_te_mode_t;

/**
 * @brief Tearing effect active edge -- SLCD_CFG (0xA000) TE_MD (19).
 */
typedef enum {
    LCD_PANEL_TE_EDGE_FRONT = 0,
    LCD_PANEL_TE_EDGE_BACK,
} lcd_panel_te_edge_t;

/**
 * @brief Smart LCD register operation entry type -- SLCD_REG_IF (0xA014) FLAG (31:30).
 */
typedef enum {
    LCD_PANEL_SMART_DATA    = 0, /**< 00: pixel data */
    LCD_PANEL_SMART_PARAM   = 1, /**< 01: parameter */
    LCD_PANEL_SMART_COMMAND = 2, /**< 1x: command */
    LCD_PANEL_SMART_DELAY_US,    /**< software-only, no register mapping */
} lcd_panel_smart_entry_type_t;

/**
 * @brief MIPI DSI video mode.
 */
typedef enum {
    LCD_PANEL_DSI_VIDEO_NON_BURST_SYNC_PULSES = 0,
    LCD_PANEL_DSI_VIDEO_NON_BURST_SYNC_EVENTS,
    LCD_PANEL_DSI_VIDEO_BURST_SYNC_PULSES,
} lcd_panel_dsi_video_mode_t;

/**
 * @brief MIPI DSI high-speed clock control mode.
 */
typedef enum {
    LCD_PANEL_DSI_CLK_CONTINUOUS = 0,
    LCD_PANEL_DSI_CLK_NON_CONTINUOUS,
} lcd_panel_dsi_clk_mode_t;

/**
 * @brief MIPI DSI DPI color coding.
 */
typedef enum {
    LCD_PANEL_DSI_COLOR_16BIT_CONFIG1 = 0,
    LCD_PANEL_DSI_COLOR_16BIT_CONFIG2,
    LCD_PANEL_DSI_COLOR_16BIT_CONFIG3,
    LCD_PANEL_DSI_COLOR_18BIT_CONFIG1,
    LCD_PANEL_DSI_COLOR_18BIT_CONFIG2,
    LCD_PANEL_DSI_COLOR_24BIT,
} lcd_panel_dsi_color_coding_t;

/**
 * @brief MIPI DSI 18-bit pixel packing.
 */
typedef enum {
    LCD_PANEL_DSI_18BIT_PACKED = 0,
    LCD_PANEL_DSI_18BIT_LOOSELY,
} lcd_panel_dsi_18bit_type_t;

/**
 * @brief MIPI DSI video windows that stay in HS mode instead of entering LP.
 */
typedef enum {
    LCD_PANEL_DSI_EXIT_LP_MODE_IN_VSA  = 1U << 0U,
    LCD_PANEL_DSI_EXIT_LP_MODE_IN_VBP  = 1U << 1U,
    LCD_PANEL_DSI_EXIT_LP_MODE_IN_VFP  = 1U << 2U,
    LCD_PANEL_DSI_EXIT_LP_MODE_IN_VACT = 1U << 3U,
    LCD_PANEL_DSI_EXIT_LP_MODE_IN_HBP  = 1U << 4U,
    LCD_PANEL_DSI_EXIT_LP_MODE_IN_HFP  = 1U << 5U,
} lcd_panel_dsi_exit_lp_mode_t;

/**
 * @brief One Smart LCD command/parameter/delay entry.
 */
typedef struct {
    lcd_panel_smart_entry_type_t type;
    uint32_t value;
} lcd_panel_smart_entry_t;

/**
 * @brief MIPI DSI command packet types (MIPI DSI specification values).
 *
 * Defined here so panel drivers describe their init sequence without depending
 * on any chip-specific DSI HAL header.
 */
typedef enum {
    LCD_PANEL_DSI_PACKET_GEN_SHORT_WRITE_0_PARAM = 0x03U,
    LCD_PANEL_DSI_PACKET_GEN_READ_0_PARAM        = 0x04U,
    LCD_PANEL_DSI_PACKET_DCS_READ_0_PARAM        = 0x06U,
    LCD_PANEL_DSI_PACKET_GEN_SHORT_WRITE_1_PARAM = 0x13U,
    LCD_PANEL_DSI_PACKET_GEN_READ_1_PARAM        = 0x14U,
    LCD_PANEL_DSI_PACKET_GEN_SHORT_WRITE_2_PARAM = 0x23U,
    LCD_PANEL_DSI_PACKET_GEN_READ_2_PARAM        = 0x24U,
    LCD_PANEL_DSI_PACKET_DCS_SHORT_WRITE_0_PARAM = 0x05U,
    LCD_PANEL_DSI_PACKET_DCS_SHORT_WRITE_1_PARAM = 0x15U,
    LCD_PANEL_DSI_PACKET_GEN_LONG_WRITE          = 0x29U,
    LCD_PANEL_DSI_PACKET_DCS_LONG_WRITE          = 0x39U,
    LCD_PANEL_DSI_PACKET_SET_MAX_RETURN_SIZE     = 0x37U,
} lcd_panel_dsi_packet_type_t;

/**
 * @brief One MIPI DSI command packet.
 */
typedef struct {
    uint8_t packet_type;
    uint8_t cmd0_or_wc_lsb;
    uint8_t cmd1_or_wc_msb;
    const uint8_t *payload;
    uint32_t payload_len;
    /**
     * Extra wait after this packet has been sent, in microseconds.
     *
     * The DSI HAL already applies lcd_panel_dsi_config_t::command_delay_us to
     * every packet.  Panels that need longer pauses between groups of commands
     * (for example after a page switch or after sleep-out) set this on the last
     * packet of the group and leave command_delay_us at zero.
     */
    uint32_t delay_after_us;
} lcd_panel_dsi_packet_t;

/**
 * @brief Commands the panel's dsi_init_packets table already contains.
 *
 * The fb middleware normally sends DCS sleep-out (0x11) followed by a fixed
 * delay and then display-on (0x29).  Some panels must run their own sequence
 * around those commands (for example ST7701S needs a page write between
 * sleep-out and display-on), so their init table includes the command and the
 * matching flag tells the middleware not to inject it a second time.
 */
#define LCD_PANEL_DSI_INIT_INCLUDES_SLEEP_OUT  (1U << 0)
#define LCD_PANEL_DSI_INIT_INCLUDES_DISPLAY_ON (1U << 1)

/**
 * @brief Common active video timing.
 */
typedef struct {
    uint32_t refresh_hz;
    uint32_t pixclock_hz;
    uint16_t hactive;
    uint16_t vactive;
    uint16_t hfront_porch;
    uint16_t hback_porch;
    uint16_t hsync_len;
    uint16_t vfront_porch;
    uint16_t vback_porch;
    uint16_t vsync_len;
} lcd_panel_video_timing_t;

/**
 * @brief DPU TFT/DPI output configuration for TFT and DSI panels.
 */
typedef struct {
    lcd_panel_tft_mode_t mode;
    lcd_panel_order_t even_line_order;
    lcd_panel_order_t odd_line_order;
    lcd_panel_edge_t pixclk_edge;
    lcd_panel_level_t data_enable_active;
    lcd_panel_level_t hsync_active;
    lcd_panel_level_t vsync_active;
} lcd_panel_tft_config_t;

/**
 * @brief Smart LCD panel interface configuration.
 */
typedef struct {
    uint32_t pixclock_when_init_hz;
    int32_t te_gpio;
    uint32_t start_frame_command;
    lcd_panel_dbi_type_t dbi_type;
    lcd_panel_mcu_width_t data_width;
    lcd_panel_mcu_width_t command_width;
    lcd_panel_edge_t write_sample_edge;
    lcd_panel_dc_polarity_t dc_polarity;
    lcd_panel_te_mode_t te_mode;
    lcd_panel_te_edge_t te_active_edge;
    lcd_panel_level_t te_inactive_level;
} lcd_panel_slcd_config_t;

/**
 * @brief MIPI DSI panel interface configuration.
 */
typedef struct {
    uint8_t lane_count;
    uint8_t virtual_channel;
    uint32_t byte_clock_hz;
    /** Receiver limit for the per-lane byte clock, 0 = no limit.
     *
     * hal_dsi clamps the byte clock to this value, whether it came from
     * byte_clock_hz or from the pixel timing, and warns on the clamp.  A limit
     * that cannot carry the pixel payload fails the init instead. */
    uint32_t max_byte_clock_hz;
    uint32_t command_delay_us;
    uint8_t max_hs_to_lp_cycles;
    uint8_t max_lp_to_hs_cycles;
    uint16_t max_bta_cycles;
    lcd_panel_dsi_color_coding_t color_coding;
    lcd_panel_edge_t data_enable_polarity;
    lcd_panel_level_t hsync_active;
    lcd_panel_level_t vsync_active;
    lcd_panel_dsi_video_mode_t video_mode;
    lcd_panel_edge_t color_mode_polarity;
    lcd_panel_edge_t shutdown_polarity;
    lcd_panel_dsi_clk_mode_t clk_mode;
    uint32_t exit_lp_mode;
    lcd_panel_dsi_18bit_type_t color_type_18bit;
    lcd_panel_te_mode_t slcd_te_mode;
    lcd_panel_te_edge_t slcd_te_edge;
} lcd_panel_dsi_config_t;

/**
 * @brief G32S10 LCD panel lifecycle callbacks.
 */
typedef struct {
    error_code_t (*power_on)(const struct lcd_panel *panel);
    error_code_t (*power_off)(const struct lcd_panel *panel);
    error_code_t (*init)(const struct lcd_panel *panel);
} lcd_panel_ops_t;

/**
 * @brief Static G32S10 LCD panel description.
 */
typedef struct lcd_panel {
    const char *name;
    lcd_panel_video_timing_t timing;
    fb_pixel_format_t default_fb_format;
    lcd_panel_interface_t interface;
    lcd_panel_output_format_t output_format;
    lcd_panel_tft_config_t tft;
    lcd_panel_slcd_config_t slcd;
    lcd_panel_dsi_config_t dsi;
    uint16_t physical_width_mm;
    uint16_t physical_height_mm;
    const lcd_panel_smart_entry_t *smart_init_table;
    uint32_t smart_init_table_count;
    const lcd_panel_dsi_packet_t *dsi_init_packets;
    uint32_t dsi_init_packet_count;
    /** Bitmask of LCD_PANEL_DSI_INIT_INCLUDES_* for commands in the table above. */
    uint32_t dsi_init_includes;
    const lcd_panel_ops_t *ops;
    void *user_ctx;
} lcd_panel_t;

#ifdef __cplusplus
}
#endif

#endif /* LCD_PANEL_H */
