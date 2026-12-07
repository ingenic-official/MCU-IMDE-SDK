#include "hal_dpu_pinmux.h"

#include "hal_gpio.h"
#include "im_check.h"
#include "lcd_panel.h"

static uint32_t pin_mask(unsigned int n)
{
    if (n >= 32U) {
        return 0U;
    }
    return (uint32_t)1U << n;
}

static uint32_t pin_mask_range(unsigned int lsb, unsigned int msb)
{
    if (lsb > msb || msb >= 31U) {
        return 0U;
    }
    return ((uint32_t)1U << (msb + 1U)) - ((uint32_t)1U << lsb);
}

static error_code_t configure_pin_group(uint32_t mask, hal_gpio_mode_t function,
                                        hal_gpio_pull_t pull)
{
    error_code_t ret;
    unsigned int i;
    uint32_t requested = 0U;

    for (i = 0U; i < 32U; i++) {
        uint32_t single = pin_mask(i);
        if ((mask & single) == 0U) {
            continue;
        }
        ret = hal_gpio_request_pin(GPIOA, single, "DPU");
        if (ret != IM_OK) {
            unsigned int j;
            for (j = 0U; j < 32U; j++) {
                uint32_t bitj = pin_mask(j);
                if ((requested & bitj) != 0U) {
                    hal_gpio_release_pin(GPIOA, bitj);
                }
            }
            return ret;
        }
        requested |= single;
    }

    hal_gpio_init_t init = {0};

    init.gpiox    = GPIOA;
    init.pin_mask = mask;
    init.mode     = function;
    init.pull     = pull;
    init.speed    = HAL_GPIO_SPEED_HIGH;
    init.schmitt  = false;

    ret = hal_gpio_init(&init);
    return ret;
}

/* TFT data pin selection per mode and output format. */

/*
 * Physical pin mapping (D6=PA0 .. D23=PA17, D0-D5 share pads with MIPI DSI,
 * not controlled by GPIO):
 *
 *   R[msb..0]  -> D[23:16]  (PA17 .. PA10)  8-bit segment, MSB at D23
 *   G[msb..0]  -> D[15:8]   (PA9  .. PA2)   8-bit segment, MSB at D15
 *   B[msb..0]  -> D[7:6]    (PA1  .. PA0)   only 2 pins on GPIOA;
 *                  D[5:0] are internal -- no GPIO configuration needed.
 *
 * Within each segment the component is MSB-justified against the
 * highest-numbered pin, i.e. unused low bits drop off the low end.
 */

/**
 * Compute TFT data pins based on mode and output bit depth.
 */
static uint32_t tft_data_mask(lcd_panel_tft_mode_t mode, lcd_panel_output_format_t format)
{
    unsigned int r_bits;
    unsigned int g_bits;

    switch (mode) {
    case LCD_PANEL_TFT_24BITS:
        /* Map output format to per-component bit counts. */
        if (format == LCD_PANEL_OUT_RGB888) {
            r_bits = 8U;
            g_bits = 8U;
        } else if (format == LCD_PANEL_OUT_RGB565) {
            r_bits = 5U;
            g_bits = 6U;
        } else {
            /* LCD_PANEL_OUT_RGB666. */
            r_bits = 6U;
            g_bits = 6U;
        }

        /* B: always D6-D7.  G/R: upper N bits MSB-justified against D15 / D23. */
        return pin_mask_range(0U, 1U) |
               pin_mask_range(9U - g_bits + 1U, 9U) |
               pin_mask_range(17U - r_bits + 1U, 17U);

    case LCD_PANEL_TFT_18BITS:
        /* D6 .. D17.  Only RGB666 is valid. */
        return pin_mask_range(0U, 11U);

    case LCD_PANEL_TFT_16BITS:
        /* D6 .. D15.  Expected with RGB565. */
        return pin_mask_range(0U, 9U);

    case LCD_PANEL_TFT_8BITS_SERIAL:
        /* Serial (no dummy): D6-D7 only (data bit-stream goes through D0 internally). */
    case LCD_PANEL_TFT_8BITS_DUMMY_SERIAL:
        /* Serial (with dummy): D6-D7 only. */
        return pin_mask_range(0U, 1U);

    default:
        return 0U;
    }
}

/** TFT control pins: PCLK(PA18), VSYNC(PA19), HSYNC(PA20), DE(PA21). */
#define TFT_CTRL_MASK (pin_mask(18) | pin_mask(19) | pin_mask(20) | pin_mask(21))

static error_code_t tft_pinmux_init(const lcd_panel_t *panel)
{
    uint32_t pins = tft_data_mask(panel->tft.mode, panel->output_format);

    IM_HAL_PARAM_CHECK(pins != 0U);
    pins |= TFT_CTRL_MASK;

    return configure_pin_group(pins, HAL_GPIO_FUNCTION_0, HAL_GPIO_PULL_NONE);
}

/* SLCD data pin selection from MCU data and command width. */

/** Map MCU width enum to actual bit count. */
static unsigned int mcu_width_to_bits(lcd_panel_mcu_width_t width)
{
    switch (width) {
    case LCD_PANEL_MCU_WIDTH_8BITS:
        return 8U;
    case LCD_PANEL_MCU_WIDTH_9BITS:
        return 9U;
    case LCD_PANEL_MCU_WIDTH_16BITS:
        return 16U;
    default:
        return 0U;
    }
}

/**
 * Compute SLCD data-pin mask for a given bus width in bits.
 *
 * SLCD data lines use D6 (PA0) as the lowest-order GPIO pin, i.e. the
 * logical pin index within GPIOA starts at 0, not 6:
 *
 *   D[7:6] -> PA[1:0]   (controllable via GPIO)
 *   D[5:0]   internal   (shared with MIPI DSI, not controlled by GPIO)
 *
 * Reference: lcd_gpio.c formula
 *   bit_field_mask(SLCD_D6, SLCD_D6 + width - 7)
 * where SLCD_D6 = 0, i.e. pin_mask_range(0, width - 7).
 *
 * SPI modes: data goes through D0 (internal/MIPI DSI), no GPIO data pins
 * need configuration.  Return 0.
 */
static uint32_t slcd_data_mask(unsigned int width_bits)
{
    if (width_bits < 8U) {
        return 0U; /* SPI: D0 internal, no GPIO data pins */
    }
    return pin_mask_range(0U, width_bits - 7U);
}

static error_code_t slcd_pinmux_init(const lcd_panel_t *panel)
{
    unsigned int width_bits;
    uint32_t data_pins;
    uint32_t ctrl_pins;
    uint32_t te_pin;
    uint32_t non_te_pins;
    error_code_t ret;

    /* Data-width: max of command and data bus width. */
    if ((panel->slcd.dbi_type == LCD_PANEL_DBI_SPI_3WIRE) ||
        (panel->slcd.dbi_type == LCD_PANEL_DBI_SPI_4WIRE)) {
        width_bits = 1U;
    } else {
        unsigned int cmd_bits  = mcu_width_to_bits(panel->slcd.command_width);
        unsigned int data_bits = mcu_width_to_bits(panel->slcd.data_width);

        width_bits = (cmd_bits > data_bits) ? cmd_bits : data_bits;
    }

    data_pins = slcd_data_mask(width_bits);

    /* Control pins: DC=PA19, WR=PA20. CS (PA18) is not managed */
    ctrl_pins = pin_mask(19) | pin_mask(20);

    /* TE (PA21) -- only when LCDC-managed TE is requested. */
    te_pin = 0U;
    if (panel->slcd.te_mode == LCD_PANEL_TE_LCDC) {
        te_pin = pin_mask(21);
    }

    /* Configure non-TE pins: FUNC_0, high-impedance (no pull). */
    non_te_pins = data_pins | ctrl_pins;

    if (non_te_pins != 0U) {
        ret = configure_pin_group(non_te_pins, HAL_GPIO_FUNCTION_0, HAL_GPIO_PULL_NONE);
        if (ret != IM_OK) {
            return ret;
        }
    }

    /*
     * Configure TE pin separately: FUNC_2, high-impedance.
     * Reference: TE uses a different function number from other SLCD pins.
     */
    if (te_pin != 0U) {
        ret = configure_pin_group(te_pin, HAL_GPIO_FUNCTION_2, HAL_GPIO_PULL_NONE);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}

error_code_t hal_dpu_pinmux_init(const lcd_panel_t *panel)
{
    IM_HAL_PARAM_CHECK(panel != NULL);

    switch (panel->interface) {
    case LCD_PANEL_IF_TFT:
        return tft_pinmux_init(panel);

    case LCD_PANEL_IF_SLCD:
        return slcd_pinmux_init(panel);

    case LCD_PANEL_IF_DSI:
        return IM_OK;

    default:
        return IM_ERR_UNSUPPORTED;
    }
}
