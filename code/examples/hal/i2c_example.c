#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "hal_cpm.h"
#include "hal_gpio.h"
#include "hal_i2c.h"
#include "im_hal_i2c_bus.h"
#include "im_i2c_dev.h"
#include "im_error.h"
#include "im_log.h"
#include "im_time.h"

/*
 * I2C middleware EEPROM example.
 *
 * This example is intentionally small and application-facing. It demonstrates:
 * - GPIO pinmux setup for one I2C controller;
 * - master initialization with 7-bit addressing;
 * - target probe;
 * - single-message write and read transfers;
 * - repeated-START multi-message transfer;
 * - status and TX abort diagnostics.
 *
 * Board assumptions:
 * - I2C2 is connected to an AT24Cxx-like EEPROM at 7-bit address 0x50.
 * - The EEPROM uses 16-bit memory addresses and supports page writes.
 * - I2C2 pins use the 4th board wiring:
 *   SCL = PC14 FUNC2, SDA = PC13 FUNC2.
 *
 * To use a different board, change the EXAMPLE_I2C_* instance, pinmux, and
 * address macros below.
 */

#define EXAMPLE_I2C_BUS_ID                2U
#define EXAMPLE_I2C_INSTANCE              I2C2
#define EXAMPLE_I2C_INSTANCE_NAME         "I2C2"
#define EXAMPLE_I2C_GPIO_PORT             GPIOC
#define EXAMPLE_I2C_GPIO_PIN_MASK         (GPIO_PIN_14 | GPIO_PIN_13)
#define EXAMPLE_I2C_GPIO_FUNCTION         HAL_GPIO_FUNCTION_2

#define EXAMPLE_I2C_FALLBACK_CLOCK_HZ     24000000U
#define EXAMPLE_I2C_BITRATE_HZ            100000U
#define EXAMPLE_I2C_TIMEOUT_MS            100U

#define EXAMPLE_I2C_EEPROM_ADDRESS        0x50U
#define EXAMPLE_I2C_NO_RESPONSE_ADDRESS   0x51U
#define EXAMPLE_I2C_EEPROM_MEM_ADDR       0x0000U
#define EXAMPLE_I2C_EEPROM_PAGE_SIZE      32U
#define EXAMPLE_I2C_TRANSFER_LEN          16U
#define EXAMPLE_I2C_ACK_POLL_MAX          20U
#define EXAMPLE_I2C_WRITE_CYCLE_MS        10U

static im_i2c_bus_t s_example_i2c_bus;
static im_i2c_device_t *s_example_i2c_device;

static error_code_t example_i2c_transfer(const im_i2c_msg_t *msgs, size_t msg_count)
{
    if ((s_example_i2c_device == NULL) || (msg_count > IM_I2C_MAX_MESSAGE_COUNT)) {
        return IM_ERR_INVALID_PARAM;
    }
    return im_i2c_device_transfer(s_example_i2c_device,
                                  msgs,
                                  msg_count,
                                  EXAMPLE_I2C_TIMEOUT_MS);
}

static error_code_t example_i2c_probe(void)
{
    if (s_example_i2c_device == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    return im_i2c_device_probe(s_example_i2c_device, EXAMPLE_I2C_TIMEOUT_MS);
}

static error_code_t example_i2c_check_ret(error_code_t ret, const char *step)
{
    if (ret != IM_OK) {
        IM_LOGE("I2C example: %s failed, ret=%d", step, (int)ret);
    }

    return ret;
}

static void example_i2c_log_section(const char *section)
{
    IM_LOGI("---------------- %s ----------------", section);
}

static void example_i2c_fill_pattern(uint8_t *data, size_t data_len)
{
    size_t index;

    for (index = 0U; index < data_len; index++) {
        data[index] = (uint8_t)(0x30U + (index * 7U));
    }
}

static void example_i2c_log_buffer(const char *name,
                                   const uint8_t *data,
                                   size_t data_len)
{
    char line[(EXAMPLE_I2C_TRANSFER_LEN * 3U) + 1U];
    size_t offset = 0U;
    size_t index;

    line[0] = '\0';
    for (index = 0U; (index < data_len) && (offset < sizeof(line)); index++) {
        int written;

        written = snprintf(&line[offset],
                           sizeof(line) - offset,
                           " %02x",
                           (unsigned int)data[index]);
        if (written <= 0) {
            break;
        }
        offset += (size_t)written;
    }

    IM_LOGI("I2C example: %s:%s", name, line);
}

static uint32_t example_i2c_get_input_clock_hz(void)
{
    uint32_t input_clock_hz = 0U;
    error_code_t ret;

    ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_PCLK, &input_clock_hz);
    if ((ret == IM_OK) && (input_clock_hz != 0U)) {
        return input_clock_hz;
    }

    IM_LOGW("I2C example: PCLK query failed, ret=%d, use fallback %luHz",
            (int)ret,
            (unsigned long)EXAMPLE_I2C_FALLBACK_CLOCK_HZ);
    return EXAMPLE_I2C_FALLBACK_CLOCK_HZ;
}

static error_code_t example_i2c_gpio_init(void)
{
    hal_gpio_init_t gpio_init;

    hal_gpio_struct_init(&gpio_init);
    gpio_init.gpiox = EXAMPLE_I2C_GPIO_PORT;
    gpio_init.pin_mask = EXAMPLE_I2C_GPIO_PIN_MASK;
    gpio_init.mode = EXAMPLE_I2C_GPIO_FUNCTION;
    gpio_init.pull = HAL_GPIO_PULL_NONE;
    gpio_init.speed = HAL_GPIO_SPEED_HIGH;

    IM_LOGI("I2C example: %s pinmux SCL=PC14 SDA=PC13 FUNC2", EXAMPLE_I2C_INSTANCE_NAME);
    return example_i2c_check_ret(hal_gpio_init(&gpio_init), "gpio_init");
}

static error_code_t example_i2c_init_master(bool *initialized_by_example)
{
    hal_i2c_status_t status;
    hal_i2c_init_t init;
    error_code_t cleanup_ret;
    error_code_t ret;

    if (initialized_by_example == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    *initialized_by_example = false;

    ret = example_i2c_gpio_init();
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_i2c_get_status(EXAMPLE_I2C_INSTANCE, &status);
    if ((ret == IM_OK) && status.is_initialized) {
        IM_LOGE("I2C example: %s is already owned by another I2C user", EXAMPLE_I2C_INSTANCE_NAME);
        return IM_ERR_BUSY;
    }

    hal_i2c_struct_init(&init);
    init.i2cx = EXAMPLE_I2C_INSTANCE;
    init.role = HAL_I2C_ROLE_MASTER;
    init.address_mode = HAL_I2C_ADDRESS_MODE_7BIT;
    init.speed = HAL_I2C_SPEED_STANDARD;
    init.input_clock_hz = example_i2c_get_input_clock_hz();
    init.bitrate_hz = EXAMPLE_I2C_BITRATE_HZ;
    init.restart_enable = true;
    init.rx_threshold = 0U;
    init.tx_threshold = 0U;

    ret = im_hal_i2c_bus_register(&s_example_i2c_bus, EXAMPLE_I2C_BUS_ID,
                                  EXAMPLE_I2C_INSTANCE_NAME, &init);
    if (ret == IM_OK) {
        *initialized_by_example = true;
        ret = im_i2c_device_register(&s_example_i2c_device, EXAMPLE_I2C_BUS_ID,
                                     EXAMPLE_I2C_EEPROM_ADDRESS, "eeprom");
        if (ret != IM_OK) {
            cleanup_ret = im_hal_i2c_bus_unregister(&s_example_i2c_bus);
            if (cleanup_ret == IM_OK) {
                *initialized_by_example = false;
            } else {
                IM_LOGE("I2C example: rollback bus failed, ret=%d", (int)cleanup_ret);
            }
        }
    }

    return example_i2c_check_ret(ret, "init");
}

static void example_i2c_log_status(const char *stage)
{
    hal_i2c_status_t status;
    error_code_t ret;

    ret = hal_i2c_get_status(EXAMPLE_I2C_INSTANCE, &status);
    if (ret != IM_OK) {
        (void)example_i2c_check_ret(ret, "get_status");
        return;
    }

    IM_LOGI("I2C example: %s status init=%u en=%u busy=%u tx=%lu rx=%lu raw=0x%08lx abort=0x%08lx",
            stage,
            status.is_initialized ? 1U : 0U,
            status.is_enabled ? 1U : 0U,
            status.bus_busy ? 1U : 0U,
            (unsigned long)status.tx_fifo_level,
            (unsigned long)status.rx_fifo_level,
            (unsigned long)status.raw_interrupt_status,
            (unsigned long)status.last_tx_abort_source);
}

static void example_i2c_log_timing(void)
{
    hal_i2c_timing_state_t timing;
    error_code_t ret;

    ret = hal_i2c_get_timing(EXAMPLE_I2C_INSTANCE, &timing);
    if (ret != IM_OK) {
        (void)example_i2c_check_ret(ret, "get_timing");
        return;
    }

    IM_LOGI("I2C example: timing speed=%u scl_h=%u scl_l=%u sda_hold=%u sda_setup=%u",
            (unsigned int)timing.speed,
            (unsigned int)timing.scl_high_count,
            (unsigned int)timing.scl_low_count,
            (unsigned int)timing.sda_hold_count,
            (unsigned int)timing.sda_setup_count);
}

static void example_i2c_log_abort_source(void)
{
    uint32_t abort_source = 0U;
    error_code_t ret;

    ret = hal_i2c_get_tx_abort_source(EXAMPLE_I2C_INSTANCE, &abort_source);
    if (ret != IM_OK) {
        (void)example_i2c_check_ret(ret, "get_tx_abort_source");
        return;
    }

    IM_LOGI("I2C example: TX abort source=0x%08lx",
            (unsigned long)abort_source);
    if ((abort_source & HAL_I2C_ABORT_REASON_7B_ADDR_NOACK) != 0U) {
        IM_LOGI("I2C example: target address was not ACKed");
    }
    if ((abort_source & HAL_I2C_ABORT_REASON_TXDATA_NOACK) != 0U) {
        IM_LOGI("I2C example: target NACKed a data byte");
    }
    if ((abort_source & HAL_I2C_ABORT_REASON_ARB_LOST) != 0U) {
        IM_LOGI("I2C example: master arbitration was lost");
    }
}

static error_code_t example_i2c_probe_target(void)
{
    error_code_t ret;

    example_i2c_log_section("PROBE");
    ret = example_i2c_probe();
    if (ret != IM_OK) {
        example_i2c_log_abort_source();
        return example_i2c_check_ret(ret, "master_probe");
    }

    IM_LOGI("I2C example: target 0x%02x responded", (unsigned int)EXAMPLE_I2C_EEPROM_ADDRESS);
    return IM_OK;
}

static error_code_t example_i2c_wait_eeprom_ready(void)
{
    uint32_t poll;
    error_code_t ret = IM_ERR_TIMEOUT;

    for (poll = 0U; poll < EXAMPLE_I2C_ACK_POLL_MAX; poll++) {
        sys_time_delay_ms(1U);
        ret = example_i2c_probe();
        if (ret == IM_OK) {
            return IM_OK;
        }
    }

    sys_time_delay_ms(EXAMPLE_I2C_WRITE_CYCLE_MS);
    return ret;
}

static error_code_t example_i2c_eeprom_write(uint16_t mem_addr,
                                             const uint8_t *data,
                                             size_t data_len)
{
    uint8_t frame[2U + EXAMPLE_I2C_EEPROM_PAGE_SIZE];
    const im_i2c_msg_t msg = {
        .direction = IM_I2C_DIRECTION_WRITE,
        .write_data = frame,
        .read_data = NULL,
        .data_len = data_len + 2U,
    };

    if ((data == NULL) ||
        (data_len == 0U) ||
        (data_len > EXAMPLE_I2C_EEPROM_PAGE_SIZE)) {
        return IM_ERR_INVALID_PARAM;
    }

    frame[0] = (uint8_t)(mem_addr >> 8U);
    frame[1] = (uint8_t)mem_addr;
    memcpy(&frame[2], data, data_len);

    return example_i2c_transfer(&msg, 1U);
}

static error_code_t example_i2c_eeprom_write_read(uint16_t mem_addr,
                                                  uint8_t *data_out,
                                                  size_t data_len)
{
    uint8_t addr_buf[2] = {
        (uint8_t)(mem_addr >> 8U),
        (uint8_t)mem_addr,
    };
    const im_i2c_msg_t msgs[2] = {
        {
            .direction = IM_I2C_DIRECTION_WRITE,
            .write_data = addr_buf,
            .read_data = NULL,
            .data_len = sizeof(addr_buf),
        },
        {
            .direction = IM_I2C_DIRECTION_READ,
            .write_data = NULL,
            .read_data = data_out,
            .data_len = data_len,
        },
    };

    return example_i2c_transfer(msgs, 2U);
}

static error_code_t example_i2c_eeprom_transfer_read(uint16_t mem_addr,
                                                     uint8_t *data_out,
                                                     size_t data_len)
{
    uint8_t addr_buf[2] = {
        (uint8_t)(mem_addr >> 8U),
        (uint8_t)mem_addr,
    };
    im_i2c_msg_t msgs[2] = {
        {
            .direction = IM_I2C_DIRECTION_WRITE,
            .write_data = addr_buf,
            .read_data = NULL,
            .data_len = sizeof(addr_buf),
        },
        {
            .direction = IM_I2C_DIRECTION_READ,
            .write_data = NULL,
            .read_data = data_out,
            .data_len = data_len,
        },
    };

    return example_i2c_transfer(msgs, 2U);
}

static error_code_t example_i2c_eeprom_data_flow(void)
{
    uint8_t write_data[EXAMPLE_I2C_TRANSFER_LEN];
    uint8_t read_data[EXAMPLE_I2C_TRANSFER_LEN];
    uint8_t transfer_read_data[EXAMPLE_I2C_TRANSFER_LEN];
    uint8_t current_read_data[1] = {0U};
    const im_i2c_msg_t current_read_msg = {
        .direction = IM_I2C_DIRECTION_READ,
        .write_data = NULL,
        .read_data = current_read_data,
        .data_len = sizeof(current_read_data),
    };
    error_code_t ret;

    example_i2c_log_section("WRITE");
    example_i2c_fill_pattern(write_data, sizeof(write_data));
    example_i2c_log_buffer("write", write_data, sizeof(write_data));

    ret = example_i2c_eeprom_write(EXAMPLE_I2C_EEPROM_MEM_ADDR,
                                   write_data,
                                   sizeof(write_data));
    if (ret != IM_OK) {
        example_i2c_log_abort_source();
        return example_i2c_check_ret(ret, "master_transfer");
    }

    ret = example_i2c_wait_eeprom_ready();
    if (ret != IM_OK) {
        example_i2c_log_abort_source();
        return example_i2c_check_ret(ret, "eeprom_ready");
    }

    example_i2c_log_section("MULTI_MESSAGE_TRANSFER");
    memset(read_data, 0, sizeof(read_data));
    ret = example_i2c_eeprom_write_read(EXAMPLE_I2C_EEPROM_MEM_ADDR,
                                        read_data,
                                        sizeof(read_data));
    if (ret != IM_OK) {
        example_i2c_log_abort_source();
        return example_i2c_check_ret(ret, "master_transfer");
    }

    example_i2c_log_buffer("read", read_data, sizeof(read_data));
    if (memcmp(write_data, read_data, sizeof(write_data)) != 0) {
        IM_LOGE("I2C example: multi-message transfer data mismatch");
        return IM_ERR_IO;
    }
    IM_LOGI("I2C example: multi-message transfer verify PASS");

    example_i2c_log_section("MASTER_TRANSFER");
    memset(transfer_read_data, 0, sizeof(transfer_read_data));
    ret = example_i2c_eeprom_transfer_read(EXAMPLE_I2C_EEPROM_MEM_ADDR,
                                           transfer_read_data,
                                           sizeof(transfer_read_data));
    if (ret != IM_OK) {
        example_i2c_log_abort_source();
        return example_i2c_check_ret(ret, "master_transfer");
    }

    if (memcmp(write_data, transfer_read_data, sizeof(write_data)) != 0) {
        IM_LOGE("I2C example: master_transfer data mismatch");
        return IM_ERR_IO;
    }
    IM_LOGI("I2C example: custom message transfer verify PASS");

    example_i2c_log_section("CURRENT_ADDRESS_READ");
    ret = example_i2c_transfer(&current_read_msg, 1U);
    if (ret != IM_OK) {
        example_i2c_log_abort_source();
        return example_i2c_check_ret(ret, "master_transfer");
    }

    IM_LOGI("I2C example: current-address read byte=0x%02x",
            (unsigned int)current_read_data[0]);
    return IM_OK;
}

static error_code_t example_i2c_no_response_demo(void)
{
    im_i2c_device_t *device = NULL;
    uint8_t data = 0xA5U;
    const im_i2c_msg_t msg = {
        .direction = IM_I2C_DIRECTION_WRITE,
        .write_data = &data,
        .read_data = NULL,
        .data_len = sizeof(data),
    };
    error_code_t ret;

    example_i2c_log_section("ERROR DIAGNOSTIC");
    (void)hal_i2c_clear_irq(EXAMPLE_I2C_INSTANCE, HAL_I2C_IRQ_EVENT_ALL);

    ret = im_i2c_device_register(&device,
                                 EXAMPLE_I2C_BUS_ID,
                                 EXAMPLE_I2C_NO_RESPONSE_ADDRESS,
                                 "no-response");
    if (ret != IM_OK) {
        return example_i2c_check_ret(ret, "register no-response device");
    }
    ret = im_i2c_device_transfer(device, &msg, 1U, EXAMPLE_I2C_TIMEOUT_MS);
    (void)im_i2c_device_unregister(device);
    if (ret == IM_OK) {
        IM_LOGW("I2C example: address 0x%02x responded; change EXAMPLE_I2C_NO_RESPONSE_ADDRESS for abort demo",
                (unsigned int)EXAMPLE_I2C_NO_RESPONSE_ADDRESS);
        return IM_OK;
    }

    IM_LOGI("I2C example: no-response transfer returned ret=%d as expected",
            (int)ret);
    example_i2c_log_abort_source();
    return IM_OK;
}

error_code_t example_i2c_eeprom_run(void)
{
    bool initialized_by_example = false;
    error_code_t ret;
    error_code_t deinit_ret;

    IM_LOGI("I2C example: begin");

    ret = example_i2c_init_master(&initialized_by_example);
    if (ret != IM_OK) {
        if (initialized_by_example) {
            goto out;
        }
        return ret;
    }

    example_i2c_log_status("after init");
    example_i2c_log_timing();

    ret = example_i2c_probe_target();
    if (ret != IM_OK) {
        goto out;
    }

    ret = example_i2c_eeprom_data_flow();
    if (ret != IM_OK) {
        goto out;
    }

    ret = example_i2c_no_response_demo();

out:
    example_i2c_log_status("final");
    if (initialized_by_example) {
        if (s_example_i2c_device != NULL) {
            deinit_ret = im_i2c_device_unregister(s_example_i2c_device);
            s_example_i2c_device = NULL;
        } else {
            deinit_ret = IM_OK;
        }
        if (deinit_ret == IM_OK) {
            deinit_ret = im_hal_i2c_bus_unregister(&s_example_i2c_bus);
        }
        if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
            ret = example_i2c_check_ret(deinit_ret, "deinit");
        }
    }

    if (ret == IM_OK) {
        IM_LOGI("I2C example: done");
    }

    return ret;
}

void test_main(void)
{
    error_code_t ret;

    ret = example_i2c_eeprom_run();
    if (ret != IM_OK) {
        IM_LOGE("I2C example: failed ret=%d", (int)ret);
    }
}
