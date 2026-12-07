#include "../../im_shell_internal.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "hal_bus_monitor.h"
#include "im_time.h"

#define BUS_MONITOR_US_PER_SEC  1000000ULL
#define BUS_MONITOR_INTERVAL_US BUS_MONITOR_US_PER_SEC

static hal_bus_monitor_handle_t s_monitor;
static uint32_t s_clock_hz[HAL_BUS_MONITOR_CHANNEL_COUNT];
static uint32_t s_channel_mask;
static uint64_t s_due_us;
static uint64_t s_sample_start_us;
static bool s_auto_clock_enabled;
static bool s_monitor_initialized;

static uint32_t im_shell_bus_monitor_clock_from_cycles(uint32_t cycles, uint64_t elapsed_us)
{
    uint64_t clock_hz;

    if ((cycles == 0U) || (elapsed_us == 0U)) {
        return 0U;
    }

    clock_hz = (((uint64_t)cycles * BUS_MONITOR_US_PER_SEC) + (elapsed_us / 2U)) / elapsed_us;
    return (clock_hz > UINT32_MAX) ? UINT32_MAX : (uint32_t)clock_hz;
}

static uint64_t im_shell_bus_monitor_saturating_add(uint64_t lhs, uint64_t rhs)
{
    return (lhs > (UINT64_MAX - rhs)) ? UINT64_MAX : (lhs + rhs);
}

static error_code_t im_shell_bus_monitor_start_sample(void)
{
    /*
     * HAL start requests a counter clear before enabling selected channels.
     * CH7 clear support is not yet verified against the hardware.
     */
    return hal_bus_monitor_start(&s_monitor, s_channel_mask);
}

static error_code_t im_shell_bus_monitor_deinit(void)
{
    error_code_t ret;

    if (!s_monitor_initialized) {
        return IM_OK;
    }
    ret = hal_bus_monitor_deinit(&s_monitor);
    if (ret == IM_OK) {
        s_monitor_initialized = false;
    } else {
        im_shell_printf("bus_monitor: deinit failed ret=%d\r\n", (int)ret);
    }
    return ret;
}

static void im_shell_bus_monitor_finish(void)
{
    (void)im_shell_bus_monitor_deinit();
    im_shell_foreground_finish();
}

static void im_shell_bus_monitor_cancel(void *user_ctx)
{
    (void)user_ctx;
    im_shell_bus_monitor_finish();
}

static void im_shell_bus_monitor_render(
    const hal_bus_monitor_counter_t counters[HAL_BUS_MONITOR_CHANNEL_COUNT],
    uint64_t elapsed_us)
{
    hal_bus_monitor_bandwidth_t bandwidth;
    uint64_t total_read_hits = 0U;
    uint64_t total_write_hits = 0U;
    uint64_t total_read_bytes_per_sec = 0U;
    uint64_t total_write_bytes_per_sec = 0U;
    bool total_bandwidth_available = false;
    uint32_t channel;

    im_shell_output_lock();
    (void)im_shell_write_string("\033[2J\033[H");
    im_shell_printf("Bus Monitor: last %llu us sample, "
                    "%s clocks, Ctrl+C exits\r\n",
                    (unsigned long long)elapsed_us,
                    s_auto_clock_enabled ? "automatic" : "manual");
    im_shell_printf("| channel | cycles     | read hits  | write hits |"
                    " read B/s     | write B/s    |\r\n");
    for (channel = 0U; channel < HAL_BUS_MONITOR_CHANNEL_COUNT; channel++) {
        const hal_bus_monitor_counter_t *counter = &counters[channel];

        if ((s_channel_mask & HAL_BUS_MONITOR_CHANNEL_MASK(channel)) == 0U) {
            im_shell_printf("| CH%-5u | %10s | %10s | %10s | %12s | %12s |\r\n",
                            (unsigned int)channel, "-", "-", "-", "-", "-");
            continue;
        }
        total_read_hits  = im_shell_bus_monitor_saturating_add(total_read_hits,
                                                               counter->rval_hit_num);
        total_write_hits = im_shell_bus_monitor_saturating_add(total_write_hits,
                                                               counter->wval_hit_num);
        im_shell_printf("| CH%-5u | %10u | %10u | %10u | ", (unsigned int)channel,
                        (unsigned int)counter->val_clk_num, (unsigned int)counter->rval_hit_num,
                        (unsigned int)counter->wval_hit_num);
        if ((s_clock_hz[channel] != 0U) && (counter->val_clk_num != 0U) &&
            (hal_bus_monitor_bandwidth_calculate((hal_bus_monitor_channel_t)channel, counter,
                                                 s_clock_hz[channel], &bandwidth) == IM_OK)) {
            total_read_bytes_per_sec = im_shell_bus_monitor_saturating_add(
                total_read_bytes_per_sec, bandwidth.read_bytes_per_sec);
            total_write_bytes_per_sec = im_shell_bus_monitor_saturating_add(
                total_write_bytes_per_sec, bandwidth.write_bytes_per_sec);
            total_bandwidth_available = true;
            im_shell_printf("%12llu | %12llu |\r\n",
                            (unsigned long long)bandwidth.read_bytes_per_sec,
                            (unsigned long long)bandwidth.write_bytes_per_sec);
        } else {
            im_shell_printf("%12s | %12s |\r\n", "-", "-");
        }
    }
    im_shell_printf("| TOTAL   | %10s | %10llu | %10llu | ", "-",
                    (unsigned long long)total_read_hits,
                    (unsigned long long)total_write_hits);
    if (total_bandwidth_available) {
        im_shell_printf("%12llu | %12llu |\r\n",
                        (unsigned long long)total_read_bytes_per_sec,
                        (unsigned long long)total_write_bytes_per_sec);
    } else {
        im_shell_printf("%12s | %12s |\r\n", "-", "-");
    }
    im_shell_output_unlock();
}

static void im_shell_bus_monitor_poll(void *user_ctx)
{
    hal_bus_monitor_counter_t counters[HAL_BUS_MONITOR_CHANNEL_COUNT] = {0};
    error_code_t ret;
    uint64_t sample_end_us;
    uint64_t elapsed_us;
    uint32_t channel;

    (void)user_ctx;
    if (sys_time_get_us() < s_due_us) {
        return;
    }

    sample_end_us = sys_time_get_us();
    ret = hal_bus_monitor_stop(&s_monitor, s_channel_mask);
    for (channel = 0U; (ret == IM_OK) && (channel < HAL_BUS_MONITOR_CHANNEL_COUNT); channel++) {
        if ((s_channel_mask & HAL_BUS_MONITOR_CHANNEL_MASK(channel)) == 0U) {
            continue;
        }
        ret = hal_bus_monitor_counter_read(&s_monitor, (hal_bus_monitor_channel_t)channel,
                                           &counters[channel]);
    }
    if (ret == IM_OK) {
        ret = im_shell_bus_monitor_start_sample();
    }
    if (ret != IM_OK) {
        im_shell_printf("bus_monitor: sampling failed ret=%d\r\n", (int)ret);
        im_shell_bus_monitor_finish();
        return;
    }
    elapsed_us        = sample_end_us - s_sample_start_us;
    s_sample_start_us = sys_time_get_us();
    s_due_us          = s_sample_start_us + BUS_MONITOR_INTERVAL_US;
    if (s_auto_clock_enabled) {
        for (channel = 0U; channel < HAL_BUS_MONITOR_CHANNEL_COUNT; channel++) {
            if ((s_channel_mask & HAL_BUS_MONITOR_CHANNEL_MASK(channel)) == 0U) {
                continue;
            }
            s_clock_hz[channel] =
                im_shell_bus_monitor_clock_from_cycles(counters[channel].val_clk_num, elapsed_us);
        }
    }

    im_shell_bus_monitor_render(counters, elapsed_us);
}

static const im_shell_foreground_op_t s_operation = {
    .poll = im_shell_bus_monitor_poll,
    .cancel = im_shell_bus_monitor_cancel,
    .user_ctx = NULL,
};

/* One explicit clock overrides every channel; otherwise provide one per channel. */
static bool im_shell_bus_monitor_clocks_parse(const char *text)
{
    uint32_t count = 0U;
    uint32_t channel;

    while (*text != '\0') {
        uint32_t value = 0U;

        if ((*text < '0') || (*text > '9') || (count >= HAL_BUS_MONITOR_CHANNEL_COUNT)) {
            return false;
        }
        do {
            uint32_t digit = (uint32_t)(*text++ - '0');

            if (value > (UINT32_MAX - digit) / 10U) {
                return false;
            }
            value = value * 10U + digit;
        } while ((*text >= '0') && (*text <= '9'));
        if (value == 0U) {
            return false;
        }
        s_clock_hz[count++] = value;
        if (*text == '\0') {
            break;
        }
        if ((*text++ != ',') || (*text == '\0')) {
            return false;
        }
    }
    if (count == 1U) {
        for (channel = 1U; channel < HAL_BUS_MONITOR_CHANNEL_COUNT; channel++) {
            s_clock_hz[channel] = s_clock_hz[0];
        }
    }
    return (count == 1U) || (count == HAL_BUS_MONITOR_CHANNEL_COUNT);
}

static int im_shell_bus_monitor_handler(int argc, char *argv[], void *user_ctx)
{
    hal_bus_monitor_channel_config_t config;
    error_code_t ret;
    uint32_t channel;

    (void)user_ctx;
    if (im_shell_background_active() || im_shell_foreground_active()) {
        im_shell_printf("bus_monitor: another shell operation is active\r\n");
        return -1;
    }
    if (im_shell_bus_monitor_deinit() != IM_OK) {
        return -1;
    }
    for (channel = 0U; channel < HAL_BUS_MONITOR_CHANNEL_COUNT; channel++) {
        s_clock_hz[channel] = 0U;
    }
    if ((argc > 2) || ((argc == 2) && !im_shell_bus_monitor_clocks_parse(argv[1]))) {
        im_shell_printf("Usage: bus_monitor [clock_hz[,clock_hz...]]\r\n");
        im_shell_printf("  Without arguments, channel clocks are detected automatically.\r\n");
        im_shell_printf("  One clock overrides all channels, including AHB CH5/CH6;\r\n");
        im_shell_printf("  use it only when all active channels share that clock.\r\n");
        im_shell_printf("  Alternatively, provide %u clock_hz values separated by commas.\r\n",
                        (unsigned int)HAL_BUS_MONITOR_CHANNEL_COUNT);
        return -1;
    }
    s_auto_clock_enabled = (argc == 1);
    if ((argc == 2) && (strchr(argv[1], ',') == NULL)) {
        im_shell_printf("bus_monitor: single clock applies to every channel; "
                        "bandwidth requires matching active clocks\r\n");
    }
    ret = hal_bus_monitor_init(&s_monitor);
    if (ret != IM_OK) {
        im_shell_printf("bus_monitor: init failed ret=%d\r\n", (int)ret);
        return -1;
    }
    s_monitor_initialized = true;
    hal_bus_monitor_channel_config_struct_init(&config);
    config.mode = HAL_BUS_MONITOR_MODE_MANUAL_STOP;
    config.auto_stop_threshold_cycles = 0U;
    s_channel_mask = 0U;
    for (channel = 0U; channel < HAL_BUS_MONITOR_CHANNEL_COUNT; channel++) {
        ret = hal_bus_monitor_channel_configure(&s_monitor,
                                                (hal_bus_monitor_channel_t)channel,
                                                &config);
        if (ret != IM_OK) {
            break;
        }
        s_channel_mask |= HAL_BUS_MONITOR_CHANNEL_MASK(channel);
    }
    if (ret == IM_OK) {
        ret = im_shell_bus_monitor_start_sample();
    }
    if (ret == IM_OK) {
        s_sample_start_us = sys_time_get_us();
        s_due_us          = s_sample_start_us + BUS_MONITOR_INTERVAL_US;
        ret = im_shell_foreground_start(&s_operation);
    }
    if (ret != IM_OK) {
        im_shell_printf("bus_monitor: setup/start failed ret=%d\r\n", (int)ret);
        (void)im_shell_bus_monitor_deinit();
        return -1;
    }
    im_shell_printf("bus_monitor: sampling with %s clocks; Ctrl+C exits\r\n",
                    s_auto_clock_enabled ? "automatic" : "manual");
    return 0;
}

static const im_shell_command_t s_command = {
    .name = "bus_monitor",
    .usage = "bus_monitor [clock_hz[,clock_hz...]]",
    .help = "show Bus Monitor counters; detect channel clocks unless overridden",
    .handler = im_shell_bus_monitor_handler,
    .user_ctx = NULL,
};

/**
 * @brief Register the bus_monitor shell command during shell initialization.
 * @return IM_OK on success, otherwise an error from command registration.
 * @note Registration must be serialized with shell command list access.
 */
error_code_t im_shell_cmd_bus_monitor_register(void)
{
    return im_shell_register_command(&s_command);
}
