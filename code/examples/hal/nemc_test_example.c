#include "hal_nemc.h"

#include <stdint.h>

#include "hal_cpm.h"
#include "hal_gpio.h"
#include "im_error.h"
#include "im_log.h"
#include "im_time.h"

/*
 * HAL NEMC write/read test example.
 *
 * Board prerequisites before running this example:
 * - Connect an address/data multiplexed external memory or FPGA target to CS1#.
 * - Use the default SACR mapping, which selects the static memory window at
 *   0x1B000000. This example intentionally does not program SACR.
 * - Configure the selected board pins for the NEMC function before accessing
 *   the external window.
 *
 * This example programs only the G32S10-supported CS1# static-memory path through HAL
 * configuration APIs.
 */

#define EXAMPLE_NEMC_HALF_WORD_COUNT        (16U)
#define EXAMPLE_NEMC_WRITE_ENABLE           (1U)
#define EXAMPLE_NEMC_READ_ENABLE            (0U)
/* The current FPGA environment requires PB06 to be driven high before NEMC access. */
#define EXAMPLE_FPGA_CTRL_GPIO              GPIOB
#define EXAMPLE_FPGA_CTRL_PIN               GPIO_PIN_6
#define EXAMPLE_FPGA_CTRL_READY_DELAY_MS    (500U)

/* Read timing configuration. */
#define EXAMPLE_NEMC_READ_TRAS              HAL_NEMC_TRAS_CYCLE_5
#define EXAMPLE_NEMC_READ_TAW_OE            HAL_NEMC_TAW_OE_CYCLE_10

/* Write timing configuration. */
#define EXAMPLE_NEMC_WRITE_TWAS             HAL_NEMC_TWAS_CYCLE_5
#define EXAMPLE_NEMC_WRITE_TBP_DS           HAL_NEMC_TBP_DS_CYCLE_10

/* AVD signal timing configuration. */
#define EXAMPLE_NEMC_AVD_TAVDS              HAL_NEMC_TAVDS_CYCLE_10
#define EXAMPLE_NEMC_AVD_TAVDP              HAL_NEMC_TAVDP_CYCLE_10
#define EXAMPLE_NEMC_AVD_TAVDH              HAL_NEMC_TAVDH_CYCLE_10

/* Chip-select signal timing configuration. */
#define EXAMPLE_NEMC_CS_TCH                 HAL_NEMC_TCH_CYCLE_5
#define EXAMPLE_NEMC_CS_TRDRV               HAL_NEMC_TRDRV_CYCLE_1

/* Wait insertion cycle configuration. */
#define EXAMPLE_NEMC_STRV                   (15U)

#if EXAMPLE_NEMC_WRITE_ENABLE
static const uint16_t s_example_nemc_tx_data[EXAMPLE_NEMC_HALF_WORD_COUNT] = {
    0x0000U, 0x1111U, 0x2222U, 0x3333U,
    0x4444U, 0x5555U, 0x6666U, 0x7777U,
    0x8888U, 0x9999U, 0xAAAAU, 0xBBBBU,
    0xCCCCU, 0xDDDDU, 0xEEEEU, 0xFFFFU,
};
#endif

static error_code_t example_nemc_enable_clock(void)
{
    return hal_cpm_clk_enable(HAL_CPM_ID_GATE_NEMC);
}

static error_code_t example_fpga_ctrl_gpio(void)
{
    hal_gpio_init_t gpio_init;
    error_code_t ret;

    hal_gpio_struct_init(&gpio_init);

    gpio_init.gpiox = EXAMPLE_FPGA_CTRL_GPIO;
    gpio_init.mode = HAL_GPIO_FUNCTION_OUTPUT_HIGH;
    gpio_init.pull = HAL_GPIO_PULL_NONE;
    gpio_init.pin_mask = EXAMPLE_FPGA_CTRL_PIN;

    ret = hal_gpio_init(&gpio_init);
    if (ret != IM_OK) {
        return ret;
    }

    return hal_gpio_write_pin(EXAMPLE_FPGA_CTRL_GPIO,
                              EXAMPLE_FPGA_CTRL_PIN,
                              HAL_GPIO_PIN_SET);
}

static error_code_t example_nemc_gpio_init(void)
{
    hal_gpio_init_t gpio_init;

    hal_gpio_struct_init(&gpio_init);

    gpio_init.gpiox = GPIOA;
    gpio_init.mode = HAL_GPIO_FUNCTION_2;
    gpio_init.pull = HAL_GPIO_PULL_NONE;
    gpio_init.pin_mask = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3 |
                         GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_6 | GPIO_PIN_7 |
                         GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10 | GPIO_PIN_11 |
                         GPIO_PIN_12 | GPIO_PIN_13 | GPIO_PIN_14 | GPIO_PIN_15 |
                         GPIO_PIN_16 | GPIO_PIN_17 | GPIO_PIN_18 | GPIO_PIN_19 |
                         GPIO_PIN_20;

    return hal_gpio_init(&gpio_init);
}

static error_code_t example_nemc_config(hal_nemc_handle_t *hnemc,
                                        nemc_regs_t *nemcx)
{
    hal_nemc_config_t config;
    error_code_t ret;

    ret = hal_nemc_config_default(&config);
    if (ret != IM_OK) {
        return ret;
    }

    config.bus_width = (uint8_t)HAL_NEMC_BUS_WIDTH_16;
    config.wait_pin_enable = 0U;
    config.timing.tras = EXAMPLE_NEMC_READ_TRAS;
    config.timing.taw_oe = EXAMPLE_NEMC_READ_TAW_OE;
    config.timing.tch = EXAMPLE_NEMC_CS_TCH;
    config.timing.twas = EXAMPLE_NEMC_WRITE_TWAS;
    config.timing.tbp_ds = EXAMPLE_NEMC_WRITE_TBP_DS;
    config.timing.double_enable = 0U;
    config.timing.trdrv = EXAMPLE_NEMC_CS_TRDRV;
    config.timing.tavds = EXAMPLE_NEMC_AVD_TAVDS;
    config.timing.tavdp = EXAMPLE_NEMC_AVD_TAVDP;
    config.timing.tavdh = EXAMPLE_NEMC_AVD_TAVDH;
    config.timing.strv = EXAMPLE_NEMC_STRV;

    return hal_nemc_init(hnemc, nemcx, &config);
}

static void example_nemc_log_regs(const nemc_regs_t *nemcx)
{
    IM_LOGI("NEMC regs smc0r=0x%08lx sacr=0x%08lx smc1r=0x%08lx swrst=0x%08lx",
            (unsigned long)nemcx->smc0r,
            (unsigned long)nemcx->sacr,
            (unsigned long)nemcx->smc1r,
            (unsigned long)nemcx->swrst);
}

static error_code_t example_nemc_write_read_test(volatile uint16_t *base)
{
#if EXAMPLE_NEMC_WRITE_ENABLE || EXAMPLE_NEMC_READ_ENABLE
    const uint32_t access_size = EXAMPLE_NEMC_HALF_WORD_COUNT * (uint32_t)sizeof(uint16_t);
    uint32_t index;

    /*
     * The fixed NEMC static-memory address space is 64 KB. Do not access beyond
     * this window.
     */
    if (access_size > HAL_NEMC_STATIC_MEMORY_MAX_SIZE) {
        IM_LOGE("NEMC access size overflow: access=%lu max=%lu",
                (unsigned long)access_size,
                (unsigned long)HAL_NEMC_STATIC_MEMORY_MAX_SIZE);
        return IM_ERR_INVALID_PARAM;
    }
#else
    (void)base;
#endif

#if EXAMPLE_NEMC_WRITE_ENABLE
    for (index = 0U; index < EXAMPLE_NEMC_HALF_WORD_COUNT; index++) {
        base[index] = s_example_nemc_tx_data[index];
    }
#endif

#if EXAMPLE_NEMC_READ_ENABLE
    for (index = 0U; index < EXAMPLE_NEMC_HALF_WORD_COUNT; index++) {
        uint16_t read_data = base[index];
        (void)read_data;

/*
 * No external memory data response is available in the current timing test
 * setup. Keep the read transaction for waveform observation, but do not verify
 * or log data until a real NEMC target is connected.
 */
#if 0
#if EXAMPLE_NEMC_WRITE_ENABLE
        if (read_data != s_example_nemc_tx_data[index]) {
            IM_LOGE("NEMC verify failed index=%lu expect=0x%04x actual=0x%04x",
                    (unsigned long)index,
                    (unsigned int)s_example_nemc_tx_data[index],
                    (unsigned int)read_data);
            return IM_ERR_NOT_READY;
        }
#endif

        IM_LOGI("NEMC word[%lu]=0x%04x",
                (unsigned long)index,
                (unsigned int)read_data);
#endif
    }
#endif

    return IM_OK;
}

error_code_t example_nemc_test_run(void)
{
    hal_nemc_handle_t hnemc;
    nemc_regs_t *nemcx = NEMC;
    volatile uint16_t *window = (volatile uint16_t *)(uintptr_t)HAL_NEMC_STATIC_MEMORY_BASE;
    error_code_t ret;

    IM_LOGI("HAL NEMC write/read test example begin");
    IM_LOGI("NEMC window base=0x%08lx words=%lu max_size=%lu",
            (unsigned long)HAL_NEMC_STATIC_MEMORY_BASE,
            (unsigned long)EXAMPLE_NEMC_HALF_WORD_COUNT,
            (unsigned long)HAL_NEMC_STATIC_MEMORY_MAX_SIZE);

    ret = example_nemc_enable_clock();
    if (ret != IM_OK) {
        IM_LOGE("NEMC clock enable failed: %d", (int)ret);
        return ret;
    }

    ret = example_fpga_ctrl_gpio();
    if (ret != IM_OK) {
        IM_LOGE("FPGA control GPIO init failed: %d", (int)ret);
        return ret;
    }

    sys_time_delay_ms(EXAMPLE_FPGA_CTRL_READY_DELAY_MS);

    ret = example_nemc_gpio_init();
    if (ret != IM_OK) {
        IM_LOGE("NEMC GPIO init failed: %d", (int)ret);
        return ret;
    }

    ret = example_nemc_config(&hnemc, nemcx);
    if (ret != IM_OK) {
        IM_LOGE("NEMC HAL config failed: %d", (int)ret);
        return ret;
    }
    example_nemc_log_regs(nemcx);

    ret = example_nemc_write_read_test(window);
    if (ret != IM_OK) {
        return ret;
    }

    IM_LOGI("HAL NEMC write/read test example done");

    return IM_OK;
}
