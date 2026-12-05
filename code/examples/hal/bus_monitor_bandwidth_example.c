#include <string.h>

#include "hal_bus_monitor.h"

#include "im_cache.h"
#include "im_error.h"
#include "im_log.h"

/*
 * FPGA test values:
 * channel 0-2: 25 MHz
 * channel 3-7: 50 MHz
 *
 * Bus Monitor counters are cycle based. This example monitors channel 1.
 */
#define EXAMPLE_BUS_MONITOR_CHANNEL_CLOCK_HZ 25000000U
#define EXAMPLE_BUS_MONITOR_CHANNEL          HAL_BUS_MONITOR_CHANNEL_1
#define EXAMPLE_BUS_MONITOR_CHANNEL_MASK     HAL_BUS_MONITOR_CHANNEL_MASK(EXAMPLE_BUS_MONITOR_CHANNEL)
#define EXAMPLE_BUS_MONITOR_COPY_SIZE        (1024U * 1024U)

static hal_bus_monitor_handle_t s_example_bus_monitor;
static uint8_t s_example_bus_monitor_src[EXAMPLE_BUS_MONITOR_COPY_SIZE]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));
static uint8_t s_example_bus_monitor_dst[EXAMPLE_BUS_MONITOR_COPY_SIZE]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));

static void example_bus_monitor_prepare_buffers(void)
{
    uint32_t index;

    for (index = 0U; index < EXAMPLE_BUS_MONITOR_COPY_SIZE; index++) {
        s_example_bus_monitor_src[index] = (uint8_t)(index ^ (index >> 8U));
        s_example_bus_monitor_dst[index] = 0U;
    }
}

static void example_bus_monitor_prepare_copy(void)
{
    sys_cache_data_clean_invalidate_by_addr(s_example_bus_monitor_src,
                                           EXAMPLE_BUS_MONITOR_COPY_SIZE);
    sys_cache_data_clean_invalidate_by_addr(s_example_bus_monitor_dst,
                                           EXAMPLE_BUS_MONITOR_COPY_SIZE);
}

static void example_bus_monitor_memcpy_1m(void)
{
    (void)memcpy(s_example_bus_monitor_dst, s_example_bus_monitor_src,
                 EXAMPLE_BUS_MONITOR_COPY_SIZE);
}

static error_code_t example_bus_monitor_verify_copy(void)
{
    sys_cache_data_invalidate_by_addr(s_example_bus_monitor_dst, EXAMPLE_BUS_MONITOR_COPY_SIZE);
    if (memcmp(s_example_bus_monitor_dst, s_example_bus_monitor_src,
               EXAMPLE_BUS_MONITOR_COPY_SIZE) != 0) {
        return IM_ERR_NOT_READY;
    }

    return IM_OK;
}

static error_code_t example_bus_monitor_configure_manual(void)
{
    hal_bus_monitor_channel_config_t config;

    hal_bus_monitor_channel_config_struct_init(&config);
    return hal_bus_monitor_channel_configure(&s_example_bus_monitor, EXAMPLE_BUS_MONITOR_CHANNEL,
                                             &config);
}

static error_code_t example_bus_monitor_report(void)
{
    hal_bus_monitor_bandwidth_t bandwidth;
    hal_bus_monitor_counter_t counter;
    error_code_t ret;

    ret =
        hal_bus_monitor_counter_read(&s_example_bus_monitor, EXAMPLE_BUS_MONITOR_CHANNEL, &counter);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_bus_monitor_bandwidth_calculate(EXAMPLE_BUS_MONITOR_CHANNEL, &counter,
                                              EXAMPLE_BUS_MONITOR_CHANNEL_CLOCK_HZ, &bandwidth);
    if (ret != IM_OK) {
        return ret;
    }

    IM_LOGI("Bus Monitor CH1 CPU memcpy manual: cycles=%u wr_hits=%u rd_hits=%u "
            "write=%llu B/s read=%llu B/s",
            (unsigned int)counter.val_clk_num, (unsigned int)counter.wval_hit_num,
            (unsigned int)counter.rval_hit_num, (unsigned long long)bandwidth.write_bytes_per_sec,
            (unsigned long long)bandwidth.read_bytes_per_sec);

    if ((counter.val_clk_num == 0U) ||
        ((counter.wval_hit_num == 0U) && (counter.rval_hit_num == 0U))) {
        return IM_ERR_NOT_READY;
    }

    return IM_OK;
}

error_code_t example_bus_monitor_bandwidth_run(void)
{
    error_code_t ret;

    example_bus_monitor_prepare_buffers();

    ret = hal_bus_monitor_init(&s_example_bus_monitor);
    if (ret != IM_OK) {
        return ret;
    }

    ret = example_bus_monitor_configure_manual();
    if (ret != IM_OK) {
        goto out_deinit;
    }

    example_bus_monitor_prepare_copy();

    ret = hal_bus_monitor_start(&s_example_bus_monitor, EXAMPLE_BUS_MONITOR_CHANNEL_MASK);
    if (ret != IM_OK) {
        goto out_deinit;
    }

    example_bus_monitor_memcpy_1m();

    ret = hal_bus_monitor_stop(&s_example_bus_monitor, EXAMPLE_BUS_MONITOR_CHANNEL_MASK);
    if (ret != IM_OK) {
        goto out_deinit;
    }

    ret = example_bus_monitor_verify_copy();
    if (ret != IM_OK) {
        goto out_deinit;
    }

    ret = example_bus_monitor_report();

out_deinit: {
    error_code_t deinit_ret = hal_bus_monitor_deinit(&s_example_bus_monitor);

    if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
        ret = deinit_ret;
    }
}
    return ret;
}
