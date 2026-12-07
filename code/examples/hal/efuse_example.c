#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "efuse_regs.h"
#include "hal_cpm.h"
#include "hal_efuse.h"
#include "hal_gpio.h"
#include "im_error.h"
#include "im_log.h"

/*
 * EFUSE HAL example. Configure the board's VDDQ pin before running it.
 * Programming is one-time and is disabled unless explicitly enabled below.
 */
#define EXAMPLE_EFUSE_ENABLE_WRITE       0
#define EXAMPLE_EFUSE_READ_SEGMENT       HAL_EFUSE_SEGMENT_CHIP_ID
#define EXAMPLE_EFUSE_WRITE_SEGMENT      HAL_EFUSE_SEGMENT_USER_KEY
#define EXAMPLE_EFUSE_MAX_SEGMENT_BYTES  32U
#define EXAMPLE_EFUSE_BYTES_PER_LINE     8U

/* Current G32S10 BSP wiring; adjust this descriptor for another board. */
static const hal_efuse_gpio_t s_efuse_vddq = {GPIOD, GPIO_PIN_3};

typedef struct {
    hal_efuse_handle_t handle;
    bool gpio_requested;
    bool gate_enabled_by_example;
} example_efuse_context_t;

#if EXAMPLE_EFUSE_ENABLE_WRITE
static const uint8_t s_write_pattern[] = {
    0x12U, 0x34U, 0x56U, 0x78U, 0x9AU, 0xBCU, 0xDEU, 0xF0U,
};
#endif

static error_code_t example_efuse_check_ret(error_code_t ret, const char *step)
{
    if (ret != IM_OK) {
        IM_LOGE("EFUSE example: %s failed ret=%d", step, (int)ret);
    }
    return ret;
}

static error_code_t example_efuse_finish(example_efuse_context_t *context)
{
    error_code_t ret = IM_OK;
    error_code_t cleanup_ret;

    if (context->handle.is_initialized) {
        ret = hal_efuse_handle_deinit(&context->handle);
    }
    if (context->gate_enabled_by_example) {
        cleanup_ret = hal_cpm_clk_disable(HAL_CPM_ID_GATE_EFUSE);
        if (ret == IM_OK) {
            ret = cleanup_ret;
        }
        context->gate_enabled_by_example = false;
    }
    if (context->gpio_requested) {
        cleanup_ret = hal_gpio_release_pin(s_efuse_vddq.gpiox,
                                           s_efuse_vddq.pin_mask);
        if (ret == IM_OK) {
            ret = cleanup_ret;
        }
        context->gpio_requested = false;
    }
    return example_efuse_check_ret(ret, "finish");
}

static error_code_t example_efuse_prepare(example_efuse_context_t *context)
{
    hal_gpio_init_t gpio_init;
    bool gate_enabled = false;
    uint32_t rate_hz = 0U;
    error_code_t ret;

    ret = hal_gpio_request_pin(s_efuse_vddq.gpiox,
                               s_efuse_vddq.pin_mask, "efuse-example-vddq");
    if (ret != IM_OK) {
        return example_efuse_check_ret(ret, "request VDDQ pin");
    }
    context->gpio_requested = true;

    hal_gpio_struct_init(&gpio_init);
    gpio_init.gpiox = s_efuse_vddq.gpiox;
    gpio_init.pin_mask = s_efuse_vddq.pin_mask;
    gpio_init.mode = HAL_GPIO_FUNCTION_OUTPUT_LOW;
    ret = hal_gpio_init(&gpio_init);
    if (ret != IM_OK) {
        goto fail;
    }

    ret = hal_cpm_clk_is_enabled(HAL_CPM_ID_GATE_EFUSE, &gate_enabled);
    if (ret != IM_OK) {
        goto fail;
    }
    if (!gate_enabled) {
        ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_EFUSE);
        if (ret != IM_OK) {
            goto fail;
        }
        context->gate_enabled_by_example = true;
    }

    ret = hal_efuse_handle_init(&context->handle, EFUSE, &s_efuse_vddq);
    if (ret != IM_OK) {
        goto fail;
    }

    ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_H2CLK, &rate_hz);
    if ((ret == IM_OK) && (rate_hz == 0U)) {
        ret = IM_ERR_NOT_READY;
    }
    if (ret == IM_OK) {
        ret = hal_efuse_set_timing(&context->handle, rate_hz);
    }
    if (ret == IM_OK) {
        return IM_OK;
    }

fail:
    (void)example_efuse_finish(context);
    return example_efuse_check_ret(ret, "prepare");
}

static error_code_t example_efuse_segment_size(hal_efuse_segment_id_t segment,
                                               uint32_t *size_out)
{
    const hal_efuse_segment_info_t *info = hal_efuse_get_segment_info(segment);

    if ((info == NULL) || (size_out == NULL) ||
        (info->size_bytes == 0U) ||
        (info->size_bytes > EXAMPLE_EFUSE_MAX_SEGMENT_BYTES)) {
        return IM_ERR_INVALID_PARAM;
    }
    *size_out = info->size_bytes;
    return IM_OK;
}

static void example_efuse_log_bytes(const char *label, const uint8_t *data,
                                    uint32_t size)
{
    char line[(EXAMPLE_EFUSE_BYTES_PER_LINE * 3U) + 1U];
    uint32_t offset;

    for (offset = 0U; offset < size; offset += EXAMPLE_EFUSE_BYTES_PER_LINE) {
        uint32_t count = size - offset;
        uint32_t index;
        size_t used = 0U;

        if (count > EXAMPLE_EFUSE_BYTES_PER_LINE) {
            count = EXAMPLE_EFUSE_BYTES_PER_LINE;
        }
        for (index = 0U; index < count; index++) {
            int written = snprintf(&line[used], sizeof(line) - used,
                                   "%s%02x", index == 0U ? "" : " ",
                                   (unsigned int)data[offset + index]);
            if (written < 0) {
                return;
            }
            used += (size_t)written;
        }
        IM_LOGI("EFUSE example: %s +0x%02x: %s",
                label, (unsigned int)offset, line);
    }
}

static error_code_t example_efuse_read(hal_efuse_handle_t *handle,
                                       hal_efuse_segment_id_t segment,
                                       bool use_backup, uint8_t *data,
                                       uint32_t *size_out)
{
    error_code_t ret;

    ret = example_efuse_segment_size(segment, size_out);
    if (ret != IM_OK) {
        return example_efuse_check_ret(ret, "segment size");
    }

    ret = hal_efuse_read_segment_ex(handle, segment, data,
                                    *size_out, use_backup);
    if (ret == IM_OK) {
        example_efuse_log_bytes(hal_efuse_get_segment_name(segment),
                                data, *size_out);
    }
    return example_efuse_check_ret(ret, "read");
}

#if EXAMPLE_EFUSE_ENABLE_WRITE
static error_code_t example_efuse_write_test(hal_efuse_handle_t *handle,
                                             bool use_backup)
{
    uint8_t before[EXAMPLE_EFUSE_MAX_SEGMENT_BYTES] = {0};
    uint8_t after[EXAMPLE_EFUSE_MAX_SEGMENT_BYTES] = {0};
    uint8_t pattern[EXAMPLE_EFUSE_MAX_SEGMENT_BYTES];
    uint32_t size;
    uint32_t index;
    error_code_t ret;

    ret = example_efuse_read(handle, EXAMPLE_EFUSE_WRITE_SEGMENT,
                             use_backup, before, &size);
    if (ret != IM_OK) {
        return ret;
    }

    for (index = 0U; index < size; index++) {
        pattern[index] = s_write_pattern[index % sizeof(s_write_pattern)];
    }
    IM_LOGW("EFUSE example: programming %s is irreversible",
            hal_efuse_get_segment_name(EXAMPLE_EFUSE_WRITE_SEGMENT));
    ret = hal_efuse_write_segment_ex(handle, EXAMPLE_EFUSE_WRITE_SEGMENT,
                                     pattern, size, use_backup);
    if (ret != IM_OK) {
        return example_efuse_check_ret(ret, "write");
    }

    ret = example_efuse_read(handle, EXAMPLE_EFUSE_WRITE_SEGMENT,
                             use_backup, after, &size);
    if (ret != IM_OK) {
        return ret;
    }
    for (index = 0U; index < size; index++) {
        if (after[index] != (uint8_t)(before[index] | pattern[index])) {
            return example_efuse_check_ret(IM_ERR_IO, "verify");
        }
    }
    return IM_OK;
}
#endif

error_code_t example_efuse_run_ex(bool read_use_backup, bool write_use_backup)
{
    example_efuse_context_t context = {0};
    uint8_t data[EXAMPLE_EFUSE_MAX_SEGMENT_BYTES] = {0};
    uint32_t size;
    error_code_t ret;
    error_code_t finish_ret;

    IM_LOGI("EFUSE example: begin");
    ret = example_efuse_prepare(&context);
    if (ret != IM_OK) {
        return ret;
    }

    ret = example_efuse_read(&context.handle, EXAMPLE_EFUSE_READ_SEGMENT,
                             read_use_backup, data, &size);
    if (ret == IM_OK) {
        error_code_t dump_ret = hal_efuse_regs_dump(&context.handle);

        if ((dump_ret != IM_OK) && (dump_ret != IM_ERR_UNSUPPORTED)) {
            ret = example_efuse_check_ret(dump_ret, "register dump");
        }
    }
#if EXAMPLE_EFUSE_ENABLE_WRITE
    if (ret == IM_OK) {
        ret = example_efuse_write_test(&context.handle, write_use_backup);
    }
#else
    (void)write_use_backup;
#endif

    finish_ret = example_efuse_finish(&context);
    if (ret == IM_OK) {
        ret = finish_ret;
    }
    if (ret == IM_OK) {
        IM_LOGI("EFUSE example: done");
    }
    return ret;
}

error_code_t example_efuse_run(void)
{
    return example_efuse_run_ex(false, false);
}

void test_main(void)
{
    error_code_t ret = example_efuse_run();

    if (ret != IM_OK) {
        IM_LOGE("EFUSE example: failed ret=%d", (int)ret);
    }
}
