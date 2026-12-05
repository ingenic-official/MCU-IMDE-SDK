/**
 * See mcu_example.md for the V0 entry, build prerequisites and more detailed information.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "im_config.h"
#include "ipc.h"
#include "ipc_msg.h"
#include "mcu_example.h"

#define MCU_EXAMPLE_TIMEOUT_MS   300U
#define MCU_EXAMPLE_PING_DATA    0x4d435501U
#define MCU_EXAMPLE_PONG_DATA    0x4d435502U
#define MCU_EXAMPLE_PING_STR     0x4d435503U
#define MCU_EXAMPLE_PONG_STR     0x4d435504U
#define MCU_EXAMPLE_RX_SIZE      256U

/* Enable per-packet hex/string prints when debugging. */
#ifndef MCU_EXAMPLE_VERBOSE
#define MCU_EXAMPLE_VERBOSE 0
#endif

static bool s_registered[2];

#if defined(CONFIG_BUILD_CORE_V0)
static error_code_t mcu_echo_handler(uint32_t type, const void *payload,
                                     uint32_t size, void *arg)
{
    (void)arg;
    if (payload == NULL || size == 0U || size > MCU_EXAMPLE_RX_SIZE) {
        return IM_ERR_INVALID_PARAM;
    }

    return ipc_msg_reply(type + 1U, payload, size);
}

error_code_t mcu_example_v0_init(void)
{
    const uint32_t types[2] = {MCU_EXAMPLE_PING_DATA, MCU_EXAMPLE_PING_STR};
    unsigned int i;
    error_code_t ret;

    for (i = 0U; i < 2U; ++i) {
        if (!s_registered[i]) {
            ret = ipc_msg_register_handler(types[i], mcu_echo_handler, NULL);
            if (ret != IM_OK) {
                return ret;
            }
            s_registered[i] = true;
        }
    }
    return ipc_init();
}

/* Optional standalone V0 application entry. Enable only for the V0 target,
 * replacing main/core_v0/main.c; keep main/core_v0/init.c in the build. */
#if defined(MCU_EXAMPLE_V0_DEFINE_MAIN)
int main(void)
{
    return (int)mcu_example_v0_init();
}
#endif

#else
#include "im_time.h"
#include "irqflags.h"
#include "os/os.h"

static bool s_started;
static bool s_waiting;
static bool s_received;
static uint32_t s_expected_type;
static uint32_t s_received_size;
static unsigned char s_received_data[MCU_EXAMPLE_RX_SIZE];

static void mcu_test_delay(uint32_t delay_ms)
{
    if (os_is_running()) {
        os_msleep(delay_ms);
    } else {
        sys_time_delay_ms(delay_ms);
    }
}

static error_code_t mcu_receive_handler(uint32_t type,
                                        const void *payload,
                                        uint32_t size,
                                        void *arg)
{
    (void)arg;
    if (!s_waiting || s_received || type != s_expected_type) {
        return IM_OK;
    }
    s_received_size = size;
    if (payload != NULL && size <= sizeof(s_received_data)) {
        memcpy(s_received_data, payload, size);
    }
    s_received = true;
    return IM_OK;
}

#if MCU_EXAMPLE_VERBOSE
static void print_data_out(const unsigned char *dout, uint32_t len)
{
    uint32_t i;
    printf("rbuf: ");
    for (i = 0U; i < len; ++i) {
        if (i % 16U == 0U) {
            printf("\n");
        }
        printf("%02X ", dout[i]);
    }
    printf("\n");
}
#endif

static error_code_t mcu_receive(unsigned char *rbuf, uint32_t *size_out)
{
    uint32_t start = sys_time_get_ms();
    irq_flags_t flags;

    for (;;) {
        local_irq_save(flags);
        if (s_received) {
            *size_out = s_received_size;
            if (s_received_size <= MCU_EXAMPLE_RX_SIZE) {
                memcpy(rbuf, s_received_data, s_received_size);
            }
            s_waiting = false;
            local_irq_restore(flags);
            return IM_OK;
        }
        if ((uint32_t)(sys_time_get_ms() - start) >= MCU_EXAMPLE_TIMEOUT_MS) {
            s_waiting = false;
            local_irq_restore(flags);
            return IM_ERR_TIMEOUT;
        }
        local_irq_restore(flags);
        mcu_test_delay(1U);
    }
}

void mcu_example_start(void)
{
    char buf[64] = {0};
    unsigned char rbuf[MCU_EXAMPLE_RX_SIZE] = {0};
    uint64_t count = 0;
    uint64_t passed = 0;
    uint64_t tx_errors = 0;
    uint64_t rx_timeouts = 0;
    uint64_t verify_errors = 0;
    uint32_t last_report;
    const uint32_t reply_types[2] = {MCU_EXAMPLE_PONG_DATA, MCU_EXAMPLE_PONG_STR};
    error_code_t ret;
    irq_flags_t flags;
    unsigned int i;

    local_irq_save(flags);
    if (s_started) {
        local_irq_restore(flags);
        printf("[test_mcu] already running\n");
        return;
    }
    s_started = true;
    local_irq_restore(flags);

    for (i = 0U; i < 2U; ++i) {
        if (!s_registered[i]) {
            ret = ipc_msg_register_handler(reply_types[i], mcu_receive_handler, NULL);
            if (ret != IM_OK) {
                goto init_failed;
            }
            s_registered[i] = true;
        }
    }
    ret = ipc_init();
    if (ret != IM_OK) {
        goto init_failed;
    }

    printf("[test_mcu] start test mcu...\n");
    mcu_test_delay(10U);
    last_report = sys_time_get_ms();

    for (;;) {
        uint32_t len;
        unsigned int phase;

        memset(buf, 0, sizeof(buf));
        snprintf(buf, sizeof(buf), "%s_%llu", "g32s10x_riscv_test123",
                 (unsigned long long)count++);
        len = (uint32_t)strlen(buf) + 1U;

        for (phase = 0U; phase < 2U; ++phase) {
            const void *tx_buf = phase == 0U ? (const void *)buf : (const void *)rbuf;
            uint32_t received_size = 0U;
            uint32_t start;

            local_irq_save(flags);
            s_expected_type = reply_types[phase];
            s_received = false;
            s_waiting = true;
            local_irq_restore(flags);

            start = sys_time_get_ms();
            for (;;) {
                ret = ipc_msg_send_to_core(reply_types[phase] - 1U, tx_buf, len);
                if (ret != IM_ERR_BUSY && ret != IM_ERR_NOT_READY) {
                    break;
                }
                if ((uint32_t)(sys_time_get_ms() - start) >= MCU_EXAMPLE_TIMEOUT_MS) {
                    break;
                }
            }

            if (ret != IM_OK) {
                local_irq_save(flags);
                s_waiting = false;
                local_irq_restore(flags);
                ++tx_errors;
                break;
            }
            mcu_test_delay(10U);
            memset(rbuf, 0, sizeof(rbuf));
            ret = mcu_receive(rbuf, &received_size);
            if (ret != IM_OK) {
                ++rx_timeouts;
                break;
            }
            if (received_size != len || memcmp(rbuf, buf, len) != 0) {
                ++verify_errors;
                break;
            }
            ++passed;
#if MCU_EXAMPLE_VERBOSE
            if (phase == 0U) {
                print_data_out(rbuf, received_size);
            } else {
                printf("rbuf: %s\n", (const char *)rbuf);
            }
#endif
        }

        if ((count % 1000U) == 0U ||
            (phase < 2U &&
             (uint32_t)(sys_time_get_ms() - last_report) >= 1000U)) {
            printf("[test_mcu] loops=%llu pass=%llu tx_errors=%llu "
                   "rx_timeouts=%llu verify_errors=%llu\n",
                   (unsigned long long)count, (unsigned long long)passed,
                   (unsigned long long)tx_errors, (unsigned long long)rx_timeouts,
                   (unsigned long long)verify_errors);
            last_report = sys_time_get_ms();
        }

        if (phase < 2U) {
            mcu_test_delay(10U);
        }
    }

init_failed:
    printf("[test_mcu] init failed: %d\n", (int)ret);
    local_irq_save(flags);
    s_started = false;
    local_irq_restore(flags);
}
#endif
