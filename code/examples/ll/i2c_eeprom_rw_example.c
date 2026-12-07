#include <stddef.h>
#include <stdint.h>

#include "hal_cpm.h"
#include "hal_gpio.h"
#include "im_error.h"
#include "im_log.h"
#include "im_time.h"
#include "ll_i2c.h"

/*
 * LL I2C polling EEPROM self-test sample.
 *
 * This sample uses one real I2C controller on the board:
 * - I2C2 works as master
 * - An external EEPROM works as slave
 *
 * Board prerequisites before running this example:
 * - Enable board power and pull-ups for the selected I2C pins.
 * - Connect I2C2 SDA/SCL to the EEPROM SDA/SCL pins.
 * - Confirm the EEPROM 7-bit device address matches EXAMPLE_I2C_EEPROM_ADDRESS.
 * - This sample is configured for AT24C64-style 2-byte memory addressing.
 *
 * Suggested pinmux:
 * - I2C2: PC13/PC14 FUNC2
 */

#define EXAMPLE_I2C_MASTER                  I2C2
#define EXAMPLE_I2C_MASTER_GATE             HAL_CPM_ID_GATE_SMB2
#define EXAMPLE_I2C_FALLBACK_CLOCK_HZ       24000000U
#define EXAMPLE_I2C_BITRATE_HZ              100000U
#define EXAMPLE_I2C_EEPROM_ADDRESS          0x50U
#define EXAMPLE_I2C_EEPROM_MEM_ADDR         0x0000U
#define EXAMPLE_I2C_EEPROM_WRITE_CYCLE_MS   10U
#define EXAMPLE_I2C_TIMEOUT_MS              100U
#define EXAMPLE_I2C_POLL_TIMEOUT            1000000U
#define EXAMPLE_I2C_TRANSFER_LEN            4U

static const uint8_t s_example_i2c_tx_data[EXAMPLE_I2C_TRANSFER_LEN] = {
    0x11U, 0x22U, 0x33U, 0x44U,
};

static void example_i2c_log_regs(const char *tag, const i2c_regs_t *master)
{
    IM_LOGI("I2C selftest %s con=0x%08lx tar=0x%08lx sar=0x%08lx en=0x%08lx stat=0x%08lx intr=0x%08lx raw=0x%08lx abort=0x%08lx",
            tag,
            (unsigned long)master->con,
            (unsigned long)master->tar,
            (unsigned long)master->sar,
            (unsigned long)master->enable,
            (unsigned long)master->status,
            (unsigned long)master->intr_stat,
            (unsigned long)master->raw_intr_stat,
            (unsigned long)master->tx_abrt_source);
}

static error_code_t example_i2c_gpio_init(void)
{
    hal_gpio_init_t gpio_init;

    hal_gpio_struct_init(&gpio_init);
    gpio_init.gpiox = GPIOC;
    gpio_init.pin_mask = (1UL << 13U) | (1UL << 14U);
    gpio_init.mode = HAL_GPIO_FUNCTION_2;
    gpio_init.pull = HAL_GPIO_PULL_NONE;
    return hal_gpio_init(&gpio_init);
}

static error_code_t example_i2c_enable_clocks(void)
{
    return hal_cpm_clk_enable(EXAMPLE_I2C_MASTER_GATE);
}

static error_code_t example_i2c_wait_enabled(i2c_regs_t *i2cx, bool enabled)
{
    uint32_t timeout = EXAMPLE_I2C_POLL_TIMEOUT;

    while (timeout > 0U) {
        if (ll_i2c_is_enabled(i2cx) == enabled) {
            return IM_OK;
        }
        timeout--;
    }

    return IM_ERR_TIMEOUT;
}

static error_code_t example_i2c_wait_master_idle(i2c_regs_t *i2cx)
{
    uint32_t timeout = EXAMPLE_I2C_POLL_TIMEOUT;

    while (timeout > 0U) {
        if (!ll_i2c_is_master_activity(i2cx) &&
            ll_i2c_is_tx_fifo_empty(i2cx)) {
            return IM_OK;
        }
        if ((ll_i2c_get_raw_interrupt_status(i2cx) & I2C_INT_TX_ABRT_MASK) != 0U) {
            return IM_ERR_NOT_READY;
        }
        timeout--;
    }

    return IM_ERR_TIMEOUT;
}

static error_code_t example_i2c_configure_timing(i2c_regs_t *i2cx)
{
    uint32_t input_clock_hz;
    uint32_t total_count;
    uint16_t high_count;
    uint16_t low_count;
    error_code_t ret;

    ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_PCLK, &input_clock_hz);
    if ((ret != IM_OK) || (input_clock_hz == 0U)) {
        input_clock_hz = EXAMPLE_I2C_FALLBACK_CLOCK_HZ;
        IM_LOGW("I2C EEPROM selftest PCLK query failed, use %lu Hz",
                (unsigned long)input_clock_hz);
    }
    IM_LOGI("I2C EEPROM selftest clock=%lu Hz bitrate=%lu Hz",
            (unsigned long)input_clock_hz,
            (unsigned long)EXAMPLE_I2C_BITRATE_HZ);

    total_count = input_clock_hz / EXAMPLE_I2C_BITRATE_HZ;
    if (total_count <= 9U) {
        return IM_ERR_UNSUPPORTED;
    }

    /*
     * Convert one SCL period into controller clock counts, subtract the
     * controller's fixed 9-cycle timing overhead, then split the remaining
     * cycles between the SCL high and low phases. Clamp the result so the
     * programmed standard-mode counts never go below the 6-cycle high and
     * 8-cycle low minimums required by this controller setup.
     */
    high_count = (uint16_t)((total_count - 9U) / 2U);
    low_count = (uint16_t)((total_count - 9U) - high_count);

    if (high_count < 6U) {
        high_count = 6U;
    }
    if (low_count < 8U) {
        low_count = 8U;
    }

    ll_i2c_set_speed_standard(i2cx);
    ll_i2c_set_standard_scl_counts(i2cx, high_count, low_count);
    ll_i2c_set_sda_hold(i2cx, 1U);
    ll_i2c_set_sda_setup(i2cx, 1U);
    ll_i2c_set_fs_spike_length(i2cx, 1U);
    ll_i2c_set_hs_spike_length(i2cx, 1U);
    ll_i2c_set_rx_threshold(i2cx, 0U);
    ll_i2c_set_tx_threshold(i2cx, 0U);
    ll_i2c_mask_all_interrupts(i2cx);
    ll_i2c_clear_interrupts(i2cx);
    return IM_OK;
}

static error_code_t example_i2c_configure_master(i2c_regs_t *i2cx)
{
    error_code_t ret;

    ll_i2c_disable(i2cx);
    ret = example_i2c_wait_enabled(i2cx, false);
    if (ret != IM_OK) {
        return ret;
    }

    i2cx->con = 0U;
    ll_i2c_set_master_role(i2cx);
    ll_i2c_restart_enable(i2cx);
    ll_i2c_slave_address_10bit_disable(i2cx);
    ll_i2c_set_target_address_7bit(i2cx, EXAMPLE_I2C_EEPROM_ADDRESS);

    ret = example_i2c_configure_timing(i2cx);
    if (ret != IM_OK) {
        return ret;
    }

    ll_i2c_enable(i2cx);
    return example_i2c_wait_enabled(i2cx, true);
}

static error_code_t example_i2c_wait_rx_byte(i2c_regs_t *master, uint8_t *byte_out)
{
    uint64_t start_us = sys_time_get_us();

    while (!ll_i2c_is_rx_fifo_not_empty(master)) {
        if ((ll_i2c_get_raw_interrupt_status(master) & I2C_INT_TX_ABRT_MASK) != 0U) {
            return IM_ERR_NOT_READY;
        }
        if ((sys_time_get_us() - start_us) >= ((uint64_t)EXAMPLE_I2C_TIMEOUT_MS * 1000ULL)) {
            return IM_ERR_TIMEOUT;
        }
    }

    *byte_out = ll_i2c_read_data(master);
    return IM_OK;
}

static error_code_t example_i2c_wait_tx_slot(i2c_regs_t *master)
{
    uint64_t start_us = sys_time_get_us();

    while (!ll_i2c_is_tx_fifo_not_full(master)) {
        if ((ll_i2c_get_raw_interrupt_status(master) & I2C_INT_TX_ABRT_MASK) != 0U) {
            return IM_ERR_NOT_READY;
        }
        if ((sys_time_get_us() - start_us) >= ((uint64_t)EXAMPLE_I2C_TIMEOUT_MS * 1000ULL)) {
            return IM_ERR_TIMEOUT;
        }
    }

    return IM_OK;
}

static error_code_t example_i2c_eeprom_write(i2c_regs_t *master,
                                             uint16_t mem_addr,
                                             const uint8_t *data,
                                             size_t data_len)
{
    size_t index;
    error_code_t ret;

    ret = example_i2c_wait_tx_slot(master);
    if (ret != IM_OK) {
        return ret;
    }
    ll_i2c_write_data_cmd(master, (uint8_t)(mem_addr >> 8U), 0U);

    ret = example_i2c_wait_tx_slot(master);
    if (ret != IM_OK) {
        return ret;
    }
    ll_i2c_write_data_cmd(master, (uint8_t)mem_addr, 0U);

    for (index = 0U; index < data_len; index++) {
        ret = example_i2c_wait_tx_slot(master);
        if (ret != IM_OK) {
            return ret;
        }
        ll_i2c_write_data_cmd(master,
                              data[index],
                              ((index + 1U) == data_len) ? I2C_DATA_CMD_STOP_MASK : 0U);
    }

    ret = example_i2c_wait_master_idle(master);
    if (ret != IM_OK) {
        return ret;
    }

    ll_i2c_clear_stop_detect(master);
    return IM_OK;
}

static error_code_t example_i2c_eeprom_read(i2c_regs_t *master,
                                            uint16_t mem_addr,
                                            uint8_t *data_out,
                                            size_t data_len)
{
    size_t index;
    error_code_t ret;

    ret = example_i2c_wait_tx_slot(master);
    if (ret != IM_OK) {
        return ret;
    }
    ll_i2c_write_data_cmd(master, (uint8_t)(mem_addr >> 8U), 0U);

    ret = example_i2c_wait_tx_slot(master);
    if (ret != IM_OK) {
        return ret;
    }
    ll_i2c_write_data_cmd(master, (uint8_t)mem_addr, 0U);

    for (index = 0U; index < data_len; index++) {
        ret = example_i2c_wait_tx_slot(master);
        if (ret != IM_OK) {
            return ret;
        }
        ll_i2c_write_data_cmd(master,
                              0U,
                              I2C_DATA_CMD_READ_MASK |
                              (((index + 1U) == data_len) ? I2C_DATA_CMD_STOP_MASK : 0U) |
                              ((index == 0U) ? I2C_DATA_CMD_RESTART_MASK : 0U));
    }

    for (index = 0U; index < data_len; index++) {
        ret = example_i2c_wait_rx_byte(master, &data_out[index]);
        if (ret != IM_OK) {
            return ret;
        }
    }

    ret = example_i2c_wait_master_idle(master);
    if (ret != IM_OK) {
        return ret;
    }

    ll_i2c_clear_stop_detect(master);
    return IM_OK;
}

static error_code_t example_i2c_check_buffer(const uint8_t *actual,
                                             const uint8_t *expected,
                                             size_t data_len)
{
    size_t index;

    for (index = 0U; index < data_len; index++) {
        if (actual[index] != expected[index]) {
            IM_LOGE("I2C EEPROM selftest mismatch index=%u actual=0x%02x expected=0x%02x",
                    (unsigned int)index,
                    (unsigned int)actual[index],
                    (unsigned int)expected[index]);
            return IM_ERR_NOT_READY;
        }
    }

    return IM_OK;
}

error_code_t example_i2c_eeprom_rw_run(void)
{
    i2c_regs_t *master = EXAMPLE_I2C_MASTER;
    uint8_t rx_data[EXAMPLE_I2C_TRANSFER_LEN];
    error_code_t ret;

    ret = example_i2c_enable_clocks();
    if (ret != IM_OK) {
        IM_LOGE("I2C EEPROM selftest clock enable failed: %d", (int)ret);
        return ret;
    }

    ret = example_i2c_gpio_init();
    if (ret != IM_OK) {
        IM_LOGE("I2C EEPROM selftest GPIO config failed: %d", (int)ret);
        return ret;
    }

    ret = example_i2c_configure_master(master);
    if (ret != IM_OK) {
        IM_LOGE("I2C EEPROM selftest master configure failed: %d", (int)ret);
        return ret;
    }

    example_i2c_log_regs("configured", master);

    ret = example_i2c_eeprom_write(master,
                                   EXAMPLE_I2C_EEPROM_MEM_ADDR,
                                   s_example_i2c_tx_data,
                                   EXAMPLE_I2C_TRANSFER_LEN);
    if (ret != IM_OK) {
        IM_LOGE("I2C EEPROM selftest write failed: %d", (int)ret);
        example_i2c_log_regs("write-fail", master);
        return ret;
    }

    sys_time_delay_ms(EXAMPLE_I2C_EEPROM_WRITE_CYCLE_MS);

    ret = example_i2c_eeprom_read(master,
                                  EXAMPLE_I2C_EEPROM_MEM_ADDR,
                                  rx_data,
                                  EXAMPLE_I2C_TRANSFER_LEN);
    if (ret != IM_OK) {
        IM_LOGE("I2C EEPROM selftest read failed: %d", (int)ret);
        example_i2c_log_regs("read-fail", master);
        return ret;
    }

    ret = example_i2c_check_buffer(rx_data,
                                   s_example_i2c_tx_data,
                                   EXAMPLE_I2C_TRANSFER_LEN);
    if (ret != IM_OK) {
        example_i2c_log_regs("compare-fail", master);
        return ret;
    }

    IM_LOGI("I2C EEPROM selftest passed");
    example_i2c_log_regs("passed", master);
    return IM_OK;
}

error_code_t example_i2c_ll_regs_selftest(void)
{
    return example_i2c_eeprom_rw_run();
}

error_code_t example_i2c_selftest_run(void)
{
    return example_i2c_eeprom_rw_run();
}

void example_i2c_ll_regs_dump(const i2c_regs_t *i2cx)
{
    if (i2cx == (const i2c_regs_t *)0) {
        IM_LOGE("I2C LL dump failed: null instance");
        return;
    }

    IM_LOGI("I2C regs con=0x%08lx tar=0x%08lx sar=0x%08lx enable=0x%08lx status=0x%08lx",
            (unsigned long)i2cx->con,
            (unsigned long)i2cx->tar,
            (unsigned long)i2cx->sar,
            (unsigned long)i2cx->enable,
            (unsigned long)i2cx->status);
    IM_LOGI("I2C regs intr=0x%08lx raw=0x%08lx mask=0x%08lx txflr=%lu rxflr=%lu abort=0x%08lx",
            (unsigned long)i2cx->intr_stat,
            (unsigned long)i2cx->raw_intr_stat,
            (unsigned long)i2cx->intr_mask,
            (unsigned long)i2cx->txflr,
            (unsigned long)i2cx->rxflr,
            (unsigned long)i2cx->tx_abrt_source);
    IM_LOGI("I2C regs dma_cr=0x%08lx dma_tdlr=%lu dma_rdlr=%lu ack_gc=0x%08lx enable_status=0x%08lx",
            (unsigned long)i2cx->dma_cr,
            (unsigned long)i2cx->dma_tdlr,
            (unsigned long)i2cx->dma_rdlr,
            (unsigned long)i2cx->ack_general_call,
            (unsigned long)i2cx->enable_status);
}
