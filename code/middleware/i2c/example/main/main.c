/**
 * @file main.c
 * @brief I2C middleware EEPROM example.
 */

#include "im_hal_i2c_bus.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "im_error.h"
#include "im_i2c_dev.h"
#include "im_log.h"
#include "im_time.h"

#define I2C_EXAMPLE_BUS_ID              2U
#define I2C_EXAMPLE_TARGET_ADDRESS      0x50U
#define I2C_EXAMPLE_INPUT_CLOCK_HZ      24000000U
#define I2C_EXAMPLE_BITRATE_HZ          100000U
#define I2C_EXAMPLE_TIMEOUT_MS          100U
#define I2C_EXAMPLE_MEMORY_ADDRESS      0x0000U
#define I2C_EXAMPLE_TRANSFER_LENGTH     16U
#define I2C_EXAMPLE_WRITE_CYCLE_MS      10U
#define I2C_EXAMPLE_ACK_POLL_COUNT      20U

static im_i2c_bus_t s_i2c_example_bus;
static im_i2c_device_t *s_i2c_example_device;

static error_code_t i2c_example_transfer(const im_i2c_msg_t *msgs,
                                         size_t msg_count)
{
    if (s_i2c_example_device == NULL) {
        return IM_ERR_NOT_READY;
    }

    return im_i2c_device_transfer(s_i2c_example_device,
                                  msgs,
                                  msg_count,
                                  I2C_EXAMPLE_TIMEOUT_MS);
}

static error_code_t i2c_example_probe(void)
{
    if (s_i2c_example_device == NULL) {
        return IM_ERR_NOT_READY;
    }

    return im_i2c_device_probe(s_i2c_example_device, I2C_EXAMPLE_TIMEOUT_MS);
}

static void i2c_example_fill_pattern(uint8_t *data, size_t data_len, uint8_t seed)
{
    size_t index;

    for (index = 0U; index < data_len; index++) {
        data[index] = (uint8_t)(seed + (index * 29U));
    }
}

static error_code_t i2c_example_verify(const char *name,
                                       const uint8_t *expected,
                                       const uint8_t *actual,
                                       size_t data_len)
{
    size_t index;

    for (index = 0U; index < data_len; index++) {
        if (expected[index] != actual[index]) {
            IM_LOGE("I2C MID example: %s mismatch offset=%u exp=0x%02x got=0x%02x",
                    name,
                    (unsigned int)index,
                    (unsigned int)expected[index],
                    (unsigned int)actual[index]);
            return IM_ERR_IO;
        }
    }

    IM_LOGI("I2C MID example: %s verify ok", name);
    return IM_OK;
}

static error_code_t i2c_example_probe_target(void)
{
    error_code_t ret;

    IM_LOGI("I2C MID example: probe target=0x%02x",
            I2C_EXAMPLE_TARGET_ADDRESS);
    ret = i2c_example_probe();
    if (ret != IM_OK) {
        IM_LOGE("I2C MID example: probe failed ret=%d", (int)ret);
        return ret;
    }

    IM_LOGI("I2C MID example: probe succeeded");
    return IM_OK;
}

static error_code_t i2c_example_write(const uint8_t *data, size_t data_len)
{
    uint8_t frame[2U + I2C_EXAMPLE_TRANSFER_LENGTH];
    const im_i2c_msg_t msg = {
        .direction = IM_I2C_DIRECTION_WRITE,
        .write_data = frame,
        .read_data = NULL,
        .data_len = data_len + 2U,
    };

    if ((data == NULL) ||
        (data_len == 0U) ||
        (data_len > I2C_EXAMPLE_TRANSFER_LENGTH)) {
        return IM_ERR_INVALID_PARAM;
    }

    frame[0] = (uint8_t)(I2C_EXAMPLE_MEMORY_ADDRESS >> 8U);
    frame[1] = (uint8_t)I2C_EXAMPLE_MEMORY_ADDRESS;
    memcpy(&frame[2], data, data_len);
    return i2c_example_transfer(&msg, 1U);
}

static error_code_t i2c_example_write_read(uint8_t *data_out, size_t data_len)
{
    uint8_t address[2] = {
        (uint8_t)(I2C_EXAMPLE_MEMORY_ADDRESS >> 8U),
        (uint8_t)I2C_EXAMPLE_MEMORY_ADDRESS,
    };
    const im_i2c_msg_t msgs[2] = {
        {
            .direction = IM_I2C_DIRECTION_WRITE,
            .write_data = address,
            .read_data = NULL,
            .data_len = sizeof(address),
        },
        {
            .direction = IM_I2C_DIRECTION_READ,
            .write_data = NULL,
            .read_data = data_out,
            .data_len = data_len,
        },
    };

    if ((data_out == NULL) || (data_len == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    return i2c_example_transfer(msgs, 2U);
}

static error_code_t i2c_example_wait_write_complete(void)
{
    uint32_t poll;
    error_code_t ret = IM_ERR_TIMEOUT;

    for (poll = 0U; poll < I2C_EXAMPLE_ACK_POLL_COUNT; poll++) {
        sys_time_delay_ms(I2C_EXAMPLE_WRITE_CYCLE_MS);
        ret = i2c_example_probe();
        if (ret == IM_OK) {
            return IM_OK;
        }
    }

    return ret;
}

static error_code_t i2c_example_data_transfer(void)
{
    uint8_t write_data[I2C_EXAMPLE_TRANSFER_LENGTH];
    uint8_t read_data[I2C_EXAMPLE_TRANSFER_LENGTH];
    error_code_t ret;

    i2c_example_fill_pattern(write_data, sizeof(write_data), 0x35U);
    (void)memset(read_data, 0, sizeof(read_data));

    IM_LOGI("I2C MID example: single-message write");
    ret = i2c_example_write(write_data, sizeof(write_data));
    if (ret != IM_OK) {
        IM_LOGE("I2C MID example: write failed ret=%d", (int)ret);
        return ret;
    }

    ret = i2c_example_wait_write_complete();
    if (ret != IM_OK) {
        IM_LOGE("I2C MID example: EEPROM write cycle failed ret=%d", (int)ret);
        return ret;
    }

    IM_LOGI("I2C MID example: write-read repeated-START transfer");
    ret = i2c_example_write_read(read_data, sizeof(read_data));
    if (ret != IM_OK) {
        IM_LOGE("I2C MID example: write-read failed ret=%d", (int)ret);
        return ret;
    }

    return i2c_example_verify("EEPROM write-read", write_data, read_data, sizeof(read_data));
}

static error_code_t i2c_example_run(void)
{
    hal_i2c_init_t hal_init;
    error_code_t ret;
    error_code_t cleanup_ret;

    IM_LOGI("I2C MID example: begin bus=%u target=0x%02x bitrate=%u",
            I2C_EXAMPLE_BUS_ID,
            I2C_EXAMPLE_TARGET_ADDRESS,
            I2C_EXAMPLE_BITRATE_HZ);

    hal_i2c_struct_init(&hal_init);
    hal_init.i2cx = I2C2;
    hal_init.role = HAL_I2C_ROLE_MASTER;
    hal_init.address_mode = HAL_I2C_ADDRESS_MODE_7BIT;
    hal_init.speed = HAL_I2C_SPEED_STANDARD;
    hal_init.input_clock_hz = I2C_EXAMPLE_INPUT_CLOCK_HZ;
    hal_init.bitrate_hz = I2C_EXAMPLE_BITRATE_HZ;
    hal_init.restart_enable = true;

    ret = im_hal_i2c_bus_register(&s_i2c_example_bus,
                                  I2C_EXAMPLE_BUS_ID,
                                  "i2c2",
                                  &hal_init);
    if (ret == IM_OK) {
        ret = im_i2c_device_register(&s_i2c_example_device,
                                     I2C_EXAMPLE_BUS_ID,
                                     I2C_EXAMPLE_TARGET_ADDRESS,
                                     "eeprom");
    }
    if (ret == IM_OK) {
        ret = i2c_example_probe_target();
    }
    if (ret == IM_OK) {
        ret = i2c_example_data_transfer();
    }

    if (ret != IM_OK) {
        IM_LOGE("I2C MID example: failed ret=%d", (int)ret);
    }

    if (s_i2c_example_device != NULL) {
        cleanup_ret = im_i2c_device_unregister(s_i2c_example_device);
        s_i2c_example_device = NULL;
        if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
            ret = cleanup_ret;
        }
    }
    cleanup_ret = im_hal_i2c_bus_unregister(&s_i2c_example_bus);
    if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
        ret = cleanup_ret;
    }

    if (ret == IM_OK) {
        IM_LOGI("I2C MID example: done");
    }
    return ret;
}

int main(void)
{
    IM_LOGI("Running code/middleware/i2c/example/main/main.c");

#ifdef CONFIG_DRIVER_I2C
    return (int)i2c_example_run();
#else
    IM_LOGE("I2C MID example requires CONFIG_DRIVER_I2C=y");
    return 1;
#endif
}
