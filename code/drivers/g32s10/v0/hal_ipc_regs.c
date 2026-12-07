#include "hal_ipc_regs.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "im_config.h"
#include "ll_v0.h"
#include "sdk_config.h"

#if defined(CONFIG_G32S10_V0_TIMER)
#include "im_time.h"
#define V0_IPC_USE_IM_TIME 1
#else
#define V0_IPC_USE_IM_TIME 0
#endif

#define V0_IPC_FALLBACK_POLLS_PER_MS 16000U

static v0_regs_t *hal_ipc_regs_get_regs(void)
{
    return V0_CCU;
}

#if defined(CONFIG_BUILD_CORE_V1) && defined(CONFIG_G32S10_V1_BOOT_V0)
#define V0_IPC_IMAGE_TAG_LEPT 0x4C455054U

typedef struct {
    uint32_t code;
    uint32_t tag;
    uint32_t img_start;
    uint32_t entry;
    uint32_t img_end;
    uint32_t version;
    uint32_t data_from_host;
    uint32_t data_to_host;
    uint32_t uncache_addr;
    uint32_t uncache_size;
} hal_ipc_regs_image_header_t;

extern const uint8_t g_g32s10_v0_image_start[];

static const hal_ipc_regs_image_header_t *hal_ipc_regs_get_embedded_header(void)
{
    const hal_ipc_regs_image_header_t *header =
        (const hal_ipc_regs_image_header_t *)g_g32s10_v0_image_start;

    if (header->tag != V0_IPC_IMAGE_TAG_LEPT) {
        return NULL;
    }

    return header;
}
#endif

#if defined(CONFIG_BUILD_CORE_V0)
#ifndef CONFIG_G32S10_V0_UNCACHE_MEM_SIZE
#error "CONFIG_G32S10_V0_UNCACHE_MEM_SIZE must be defined for the V0 image"
#endif

/* V0 uncached shared memory is defined by the V0 linker script. */
extern unsigned char uncache_mem[];

static unsigned char *s_v0_ipc_alloc_next =
    uncache_mem + HAL_IPC_REGS_UNCACHE_ALLOC_OFFSET;
#endif

typedef uint32_t (*hal_ipc_regs_read_fn_t)(void);
typedef void (*hal_ipc_regs_write_fn_t)(uint32_t message);

error_code_t hal_ipc_regs_shared_alloc(size_t size_bytes,
                                       size_t align_bytes,
                                       void **mem_out)
{
#if defined(CONFIG_BUILD_CORE_V0)
    uintptr_t current;
    uintptr_t end;

    if (mem_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    *mem_out = NULL;
    current = (uintptr_t)s_v0_ipc_alloc_next;
    end = (uintptr_t)uncache_mem + CONFIG_G32S10_V0_UNCACHE_MEM_SIZE;

    if (align_bytes > 0U) {
        const uintptr_t remainder = current % align_bytes;
        if (remainder != 0U) {
            current += align_bytes - remainder;
        }
    }

    if ((current > end) || (size_bytes > (size_t)(end - current))) {
        return IM_ERR_BUSY;
    }

    s_v0_ipc_alloc_next = (unsigned char *)(current + size_bytes);
    *mem_out = (void *)current;
    return IM_OK;
#else
    (void)size_bytes;
    (void)align_bytes;

    if (mem_out != NULL) {
        *mem_out = NULL;
    }
    return IM_ERR_UNSUPPORTED;
#endif
}

void *hal_ipc_regs_get_data_from_host(void)
{
#if defined(CONFIG_BUILD_CORE_V0)
    return (void *)(uncache_mem + HAL_IPC_REGS_DATA_FROM_HOST_OFFSET);
#elif defined(CONFIG_BUILD_CORE_V1) && defined(CONFIG_G32S10_V1_BOOT_V0)
    const hal_ipc_regs_image_header_t *header =
        hal_ipc_regs_get_embedded_header();

    if (header != NULL) {
        return (void *)(uintptr_t)header->data_from_host;
    }
    return NULL;
#else
    return NULL;
#endif
}

void *hal_ipc_regs_get_data_to_host(void)
{
#if defined(CONFIG_BUILD_CORE_V0)
    return (void *)(uncache_mem + HAL_IPC_REGS_DATA_TO_HOST_OFFSET);
#elif defined(CONFIG_BUILD_CORE_V1) && defined(CONFIG_G32S10_V1_BOOT_V0)
    const hal_ipc_regs_image_header_t *header =
        hal_ipc_regs_get_embedded_header();

    if (header != NULL) {
        return (void *)(uintptr_t)header->data_to_host;
    }
    return NULL;
#else
    return NULL;
#endif
}

error_code_t hal_ipc_regs_get_shared_base(uintptr_t *base_out)
{
    uintptr_t base;

    if (base_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

#if defined(CONFIG_BUILD_CORE_V0)
    base = (uintptr_t)uncache_mem;
#elif defined(CONFIG_BUILD_CORE_V1) && defined(CONFIG_G32S10_V1_BOOT_V0)
    const hal_ipc_regs_image_header_t *header =
        hal_ipc_regs_get_embedded_header();

    if (header == NULL) {
        return IM_ERR_NOT_READY;
    }
    /*
     * An SRAM-only V0 image intentionally leaves uncache_addr/size at 0 (pure
     * SRAM PMA layout, see startup/v0/startup.S), so unlike the in-memory
     * layout the header does not carry the region base there. Detect it from
     * the header and use data_from_host instead (= V0's uncache_mem); the
     * extent belongs to the V0 side and is not needed here (all protocol
     * offsets are relative to the base).
     */
    if ((header->uncache_addr == 0U) && (header->uncache_size == 0U)) {
        base = (uintptr_t)header->data_from_host;
    } else {
        base = (uintptr_t)header->uncache_addr;
    }
#else
    return IM_ERR_UNSUPPORTED;
#endif

    if (base == 0U) {
        return IM_ERR_NOT_READY;
    }

    *base_out = base;
    return IM_OK;
}

#if defined(CONFIG_G32S10_V0_IPC)
static uint32_t hal_ipc_regs_read_from_host_irq(void)
{
    return ll_v0_mailbox_get_from_host(hal_ipc_regs_get_regs());
}

static void hal_ipc_regs_write_from_host_irq(uint32_t message)
{
    v0_regs_t *regs = hal_ipc_regs_get_regs();

    ll_v0_mailbox_set_from_host(regs, message);
    ll_v0_fence();
}

static void hal_ipc_regs_clear_from_host_irq(void)
{
    v0_regs_t *regs = hal_ipc_regs_get_regs();

    ll_v0_mailbox_set_from_host(regs, 0U);
    ll_v0_fence();
}

static uint32_t hal_ipc_regs_read_to_host_irq(void)
{
    return ll_v0_mailbox_get_to_host(hal_ipc_regs_get_regs());
}

static void hal_ipc_regs_write_to_host_irq(uint32_t message)
{
    v0_regs_t *regs = hal_ipc_regs_get_regs();

    ll_v0_mailbox_set_to_host(regs, message);
    ll_v0_fence();
}

static void hal_ipc_regs_clear_to_host_irq(void)
{
    v0_regs_t *regs = hal_ipc_regs_get_regs();

    ll_v0_mailbox_set_to_host(regs, 0U);
    ll_v0_fence();
}

static void hal_ipc_regs_poll_pause(void)
{
    __asm__ volatile ("nop" ::: "memory");
}

#if !V0_IPC_USE_IM_TIME
static uint32_t hal_ipc_regs_get_fallback_limit(uint32_t timeout_ms)
{
    if (timeout_ms > (UINT32_MAX / V0_IPC_FALLBACK_POLLS_PER_MS)) {
        return UINT32_MAX;
    }

    return timeout_ms * V0_IPC_FALLBACK_POLLS_PER_MS;
}
#endif

static uint64_t hal_ipc_regs_get_time_ms(void)
{
#if V0_IPC_USE_IM_TIME
    return sys_time_get_ms();
#else
    return 0ULL;
#endif
}

static bool hal_ipc_regs_timeout_elapsed(uint64_t start_ms,
                                         uint32_t timeout_ms,
                                         uint32_t poll_count)
{
    if (timeout_ms == 0U) {
        return true;
    }

#if V0_IPC_USE_IM_TIME
    (void)poll_count;
    return (sys_time_get_ms() - start_ms) >= (uint64_t)timeout_ms;
#else
    uint32_t fallback_limit;

    (void)start_ms;
    fallback_limit = hal_ipc_regs_get_fallback_limit(timeout_ms);
    return poll_count >= fallback_limit;
#endif
}

static error_code_t hal_ipc_regs_wait_empty(hal_ipc_regs_read_fn_t read_fn,
                                            uint32_t timeout_ms)
{
    uint64_t start_ms = 0ULL;
    uint32_t poll_count = 0U;
    uint32_t message;

    if (read_fn == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    start_ms = hal_ipc_regs_get_time_ms();

    for (;;) {
        message = read_fn();
        if (message == 0U) {
            return IM_OK;
        }
        if (timeout_ms == 0U) {
            return IM_ERR_BUSY;
        }
#if V0_IPC_USE_IM_TIME
        if (!sys_time_is_initialized()) {
            return IM_ERR_NOT_READY;
        }
#endif
        if (hal_ipc_regs_timeout_elapsed(start_ms, timeout_ms, poll_count)) {
            return IM_ERR_TIMEOUT;
        }

        hal_ipc_regs_poll_pause();
        poll_count++;
    }
}

static error_code_t hal_ipc_regs_send(hal_ipc_regs_read_fn_t read_fn,
                                      hal_ipc_regs_write_fn_t write_fn,
                                      uint32_t message,
                                      uint32_t timeout_ms)
{
    error_code_t ret;

    if ((read_fn == NULL) || (write_fn == NULL) || (message == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_ipc_regs_wait_empty(read_fn, timeout_ms);
    if (ret != IM_OK) {
        return ret;
    }

    write_fn(message);
    return IM_OK;
}

static error_code_t hal_ipc_regs_wait_message(hal_ipc_regs_read_fn_t read_fn,
                                              uint32_t timeout_ms,
                                              uint32_t *message_out)
{
    uint64_t start_ms = 0ULL;
    uint32_t poll_count = 0U;
    uint32_t message;

    if ((read_fn == NULL) || (message_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    *message_out = 0U;
    start_ms = hal_ipc_regs_get_time_ms();

    for (;;) {
        message = read_fn();
        if (message != 0U) {
            *message_out = message;
            return IM_OK;
        }
#if V0_IPC_USE_IM_TIME
        if ((timeout_ms != 0U) && !sys_time_is_initialized()) {
            return IM_ERR_NOT_READY;
        }
#endif
        if (hal_ipc_regs_timeout_elapsed(start_ms, timeout_ms, poll_count)) {
            return IM_ERR_TIMEOUT;
        }

        hal_ipc_regs_poll_pause();
        poll_count++;
    }
}

error_code_t hal_ipc_regs_send_to_core(uint32_t message, uint32_t timeout_ms)
{
    return hal_ipc_regs_send(hal_ipc_regs_read_from_host_irq,
                             hal_ipc_regs_write_from_host_irq,
                             message,
                             timeout_ms);
}

error_code_t hal_ipc_regs_recv_from_host(uint32_t *message_out)
{
    if (message_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    *message_out = hal_ipc_regs_read_from_host_irq();
    return IM_OK;
}

error_code_t hal_ipc_regs_clear_from_host(void)
{
    hal_ipc_regs_clear_from_host_irq();
    return IM_OK;
}

error_code_t hal_ipc_regs_send_to_host(uint32_t message, uint32_t timeout_ms)
{
    return hal_ipc_regs_send(hal_ipc_regs_read_to_host_irq,
                             hal_ipc_regs_write_to_host_irq,
                             message,
                             timeout_ms);
}

error_code_t hal_ipc_regs_recv_from_core(uint32_t *message_out)
{
    if (message_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    *message_out = hal_ipc_regs_read_to_host_irq();
    return IM_OK;
}

error_code_t hal_ipc_regs_clear_to_host(void)
{
    hal_ipc_regs_clear_to_host_irq();
    return IM_OK;
}

error_code_t hal_ipc_regs_has_to_core_message(bool *has_message_out)
{
    uint32_t message;
    error_code_t ret;

    if (has_message_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_ipc_regs_recv_from_host(&message);
    if (ret != IM_OK) {
        return ret;
    }

    *has_message_out = (message != 0U);
    return IM_OK;
}

error_code_t hal_ipc_regs_has_to_host_message(bool *has_message_out)
{
    uint32_t message;
    error_code_t ret;

    if (has_message_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_ipc_regs_recv_from_core(&message);
    if (ret != IM_OK) {
        return ret;
    }

    *has_message_out = (message != 0U);
    return IM_OK;
}

error_code_t hal_ipc_regs_wait_from_host(uint32_t timeout_ms,
                                         uint32_t *message_out)
{
    return hal_ipc_regs_wait_message(hal_ipc_regs_read_from_host_irq,
                                     timeout_ms,
                                     message_out);
}

error_code_t hal_ipc_regs_wait_from_core(uint32_t timeout_ms,
                                         uint32_t *message_out)
{
    return hal_ipc_regs_wait_message(hal_ipc_regs_read_to_host_irq,
                                     timeout_ms,
                                     message_out);
}
#else
error_code_t hal_ipc_regs_send_to_core(uint32_t message, uint32_t timeout_ms)
{
    (void)message;
    (void)timeout_ms;
    return IM_ERR_UNSUPPORTED;
}

error_code_t hal_ipc_regs_recv_from_host(uint32_t *message_out)
{
    if (message_out != NULL) {
        *message_out = 0U;
    }
    return IM_ERR_UNSUPPORTED;
}

error_code_t hal_ipc_regs_clear_from_host(void)
{
    return IM_ERR_UNSUPPORTED;
}

error_code_t hal_ipc_regs_send_to_host(uint32_t message, uint32_t timeout_ms)
{
    (void)message;
    (void)timeout_ms;
    return IM_ERR_UNSUPPORTED;
}

error_code_t hal_ipc_regs_recv_from_core(uint32_t *message_out)
{
    if (message_out != NULL) {
        *message_out = 0U;
    }
    return IM_ERR_UNSUPPORTED;
}

error_code_t hal_ipc_regs_clear_to_host(void)
{
    return IM_ERR_UNSUPPORTED;
}

error_code_t hal_ipc_regs_has_to_core_message(bool *has_message_out)
{
    if (has_message_out != NULL) {
        *has_message_out = false;
    }
    return IM_ERR_UNSUPPORTED;
}

error_code_t hal_ipc_regs_has_to_host_message(bool *has_message_out)
{
    if (has_message_out != NULL) {
        *has_message_out = false;
    }
    return IM_ERR_UNSUPPORTED;
}

error_code_t hal_ipc_regs_wait_from_host(uint32_t timeout_ms,
                                         uint32_t *message_out)
{
    (void)timeout_ms;
    if (message_out != NULL) {
        *message_out = 0U;
    }
    return IM_ERR_UNSUPPORTED;
}

error_code_t hal_ipc_regs_wait_from_core(uint32_t timeout_ms,
                                         uint32_t *message_out)
{
    (void)timeout_ms;
    if (message_out != NULL) {
        *message_out = 0U;
    }
    return IM_ERR_UNSUPPORTED;
}
#endif
