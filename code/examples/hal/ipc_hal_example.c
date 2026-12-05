/**
 * @file ipc_hal_example.c
 * @brief Explicit G32S10 V0/V1 IPC initialization example.
 *
 * Build this source into both images. V0 initializes the shared transport.
 * V1 may initialize its local IPC endpoint earlier, but shared messages are
 * available only after V0 has initialized the shared rings.
 */

#include <stddef.h>
#include <stdint.h>

#include "im_config.h"
#include "ipc.h"
#include "ipc_msg.h"

#define EXAMPLE_IPC_MSG_PING       0x45585001U
#define EXAMPLE_IPC_MSG_PONG       0x45585002U

static volatile uint32_t s_example_ipc_last_value;

#if defined(CONFIG_BUILD_CORE_V0)
static error_code_t example_ipc_ping_handler(uint32_t type,
                                             const void *payload,
                                             uint32_t size,
                                             void *arg)
{
    /* IPC handlers run in interrupt context; keep this path non-blocking. */
    const uint32_t *value = (const uint32_t *)payload;

    (void)type;
    (void)arg;
    if ((value == NULL) || (size != sizeof(*value))) {
        return IM_ERR_INVALID_PARAM;
    }

    s_example_ipc_last_value = *value;
    return ipc_msg_reply(EXAMPLE_IPC_MSG_PONG, value, sizeof(*value));
}
#else
static error_code_t example_ipc_pong_handler(uint32_t type,
                                             const void *payload,
                                             uint32_t size,
                                             void *arg)
{
    /* Complex work should copy payload data and wake an application task. */
    const uint32_t *value = (const uint32_t *)payload;

    (void)type;
    (void)arg;
    if ((value == NULL) || (size != sizeof(*value))) {
        return IM_ERR_INVALID_PARAM;
    }

    s_example_ipc_last_value = *value;
    return IM_OK;
}
#endif

error_code_t example_ipc_init(void)
{
    error_code_t ret;

#if defined(CONFIG_BUILD_CORE_V0)
    ret = ipc_msg_register_handler(EXAMPLE_IPC_MSG_PING, example_ipc_ping_handler, NULL);
#else
    ret = ipc_msg_register_handler(EXAMPLE_IPC_MSG_PONG, example_ipc_pong_handler, NULL);
#endif
    if ((ret != IM_OK) && (ret != IM_ERR_ALREADY_REGISTERED)) {
        return ret;
    }

    return ipc_init();
}

error_code_t example_ipc_send(uint32_t value)
{
#if defined(CONFIG_BUILD_CORE_V0)
    (void)value;
    return IM_ERR_UNSUPPORTED;
#else
    return ipc_msg_send_to_core(EXAMPLE_IPC_MSG_PING, &value, sizeof(value));
#endif
}

uint32_t example_ipc_last_value_get(void)
{
    return s_example_ipc_last_value;
}
