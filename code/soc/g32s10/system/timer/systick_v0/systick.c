#include "hal_v0_timer.h"

#include <stdbool.h>
#include <stdint.h>

#include "base.h"
#include "systick.h"
#include "im_time.h"
#include "im_irq.h"
#include "irqflags.h"
#include "ll_v0.h"
#include "v0_sram.h"

#define V0_SYSTICK_CLINT_HART_ID          0U

#define V0_SYSTICK_USEC_PER_SEC           1000000ULL
#define V0_SYSTICK_NSEC_PER_USEC          1000ULL
#define V0_SYSTICK_USEC_PER_MSEC          1000ULL
#define V0_SYSTICK_COUNTS_PER_USEC        (EXTAL_CLOCK_HZ / 1000000UL)
#define V0_SYSTICK_COUNTS_PER_MSEC        (EXTAL_CLOCK_HZ / 1000UL)
#define V0_SYSTICK_MTIME_HIGH_QUOTIENT    ((uint32_t)(0x100000000ULL / V0_SYSTICK_COUNTS_PER_USEC))
#define V0_SYSTICK_MTIME_HIGH_REMAINDER   ((uint32_t)(0x100000000ULL % V0_SYSTICK_COUNTS_PER_USEC))
#define V0_SYSTICK_MTIME_MS_HIGH_QUOTIENT ((uint32_t)(0x100000000ULL / V0_SYSTICK_COUNTS_PER_MSEC))
#define V0_SYSTICK_MTIME_MS_HIGH_REMAINDER \
    ((uint32_t)(0x100000000ULL % V0_SYSTICK_COUNTS_PER_MSEC))

typedef struct {
    bool is_initialized;
    bool oneshot_is_armed;
    uint64_t pending_deadline_us;
    systick_event_handler_t event_handler;
} v0_systick_state_t;

static v0_systick_state_t s_v0_systick_state V0_SRAM_BSS;

static V0_SRAM_TEXT uint64_t v0_systick_read_mtime(void);
static V0_SRAM_TEXT uint64_t v0_systick_cycles_to_us(uint64_t cycles,
                                                     uint32_t *remainder_cycles_out);
static V0_SRAM_TEXT uint64_t v0_systick_cycles_to_ms(uint64_t cycles);
static V0_SRAM_TEXT uint64_t v0_systick_cycles_to_ns(uint64_t cycles);
#if !defined(CONFIG_OS_BACKEND_FREERTOS)
static V0_SRAM_TEXT uint64_t v0_systick_us_to_cycles(uint64_t time_us);
static V0_SRAM_TEXT void v0_systick_set_compare_count(uint32_t hart_id, uint64_t compare);
static V0_SRAM_TEXT void v0_systick_program_oneshot(uint64_t expires);
static V0_SRAM_TEXT void v0_systick_mtimer_irq_handler(uint32_t irq_id, void *user_ctx);
#endif

static V0_SRAM_TEXT void v0_systick_fence(void)
{
#if defined(__riscv)
    __asm__ volatile ("fence rw, rw" ::: "memory");
#else
    __asm__ volatile ("" ::: "memory");
#endif
}


static V0_SRAM_TEXT irq_flags_t v0_systick_lock(void)
{
    irq_flags_t flags;

    local_irq_save(flags);
    return flags;
}

static V0_SRAM_TEXT void v0_systick_unlock(irq_flags_t flags)
{
    local_irq_restore(flags);
}

static V0_SRAM_TEXT uint64_t v0_systick_read_mtime(void)
{
    v0_clint_regs_t *clint_regs = V0_CLINT;
    uint32_t mtime_high_first;
    uint32_t mtime_low;
    uint32_t mtime_high_second;

    do {
        mtime_high_first = ll_v0_clint_get_mtime_high(clint_regs);
        mtime_low = ll_v0_clint_get_mtime_low(clint_regs);
        mtime_high_second = ll_v0_clint_get_mtime_high(clint_regs);
    } while (mtime_high_first != mtime_high_second);

    v0_systick_fence();
    return (((uint64_t)mtime_high_first) << 32) | (uint64_t)mtime_low;
}

static V0_SRAM_TEXT uint64_t v0_systick_raw_time_us(void)
{
    return v0_systick_cycles_to_us(v0_systick_read_mtime(), NULL);
}

static V0_SRAM_TEXT uint64_t v0_systick_raw_time_ns(void)
{
    return v0_systick_cycles_to_ns(v0_systick_read_mtime());
}

static V0_SRAM_TEXT uint64_t v0_systick_cycles_to_us(
    uint64_t cycles,
    uint32_t *remainder_cycles_out)
{
    uint32_t cycles_high;
    uint32_t cycles_low;
    uint32_t high_div;
    uint32_t high_rem;
    uint32_t low_div;
    uint32_t low_rem;
    uint32_t combined_rem;
    uint64_t total_us;

    cycles_high = (uint32_t)(cycles >> 32);
    cycles_low = (uint32_t)cycles;

    high_div = cycles_high / V0_SYSTICK_COUNTS_PER_USEC;
    high_rem = cycles_high % V0_SYSTICK_COUNTS_PER_USEC;
    low_div = cycles_low / V0_SYSTICK_COUNTS_PER_USEC;
    low_rem = cycles_low % V0_SYSTICK_COUNTS_PER_USEC;

    combined_rem = (high_rem * V0_SYSTICK_MTIME_HIGH_REMAINDER) + low_rem;

    total_us = ((uint64_t)cycles_high * V0_SYSTICK_MTIME_HIGH_QUOTIENT) +
               ((uint64_t)high_div * V0_SYSTICK_MTIME_HIGH_REMAINDER) +
               (uint64_t)low_div +
               (uint64_t)(combined_rem / V0_SYSTICK_COUNTS_PER_USEC);

    if (remainder_cycles_out != NULL) {
        *remainder_cycles_out = combined_rem % V0_SYSTICK_COUNTS_PER_USEC;
    }

    return total_us;
}

static V0_SRAM_TEXT uint64_t v0_systick_cycles_to_ns(uint64_t cycles)
{
    uint32_t remainder_cycles;
    uint64_t total_us;

    total_us = v0_systick_cycles_to_us(cycles, &remainder_cycles);
    return (total_us * V0_SYSTICK_NSEC_PER_USEC) +
           (uint64_t)(((uint32_t)remainder_cycles *
                       (uint32_t)V0_SYSTICK_NSEC_PER_USEC) /
                      V0_SYSTICK_COUNTS_PER_USEC);
}

static V0_SRAM_TEXT uint64_t v0_systick_cycles_to_ms(uint64_t cycles)
{
    uint32_t cycles_high;
    uint32_t cycles_low;
    uint32_t high_div;
    uint32_t high_rem;
    uint32_t low_div;
    uint32_t low_rem;
    uint32_t combined_rem;

    cycles_high = (uint32_t)(cycles >> 32);
    cycles_low = (uint32_t)cycles;

    high_div = cycles_high / V0_SYSTICK_COUNTS_PER_MSEC;
    high_rem = cycles_high % V0_SYSTICK_COUNTS_PER_MSEC;
    low_div = cycles_low / V0_SYSTICK_COUNTS_PER_MSEC;
    low_rem = cycles_low % V0_SYSTICK_COUNTS_PER_MSEC;

    combined_rem = (high_rem * V0_SYSTICK_MTIME_MS_HIGH_REMAINDER) + low_rem;

    return ((uint64_t)cycles_high * V0_SYSTICK_MTIME_MS_HIGH_QUOTIENT) +
           ((uint64_t)high_div * V0_SYSTICK_MTIME_MS_HIGH_REMAINDER) +
           (uint64_t)low_div +
           (uint64_t)(combined_rem / V0_SYSTICK_COUNTS_PER_MSEC);
}

#if !defined(CONFIG_OS_BACKEND_FREERTOS)
static V0_SRAM_TEXT uint64_t v0_systick_us_to_cycles(uint64_t time_us)
{
    return ((time_us / V0_SYSTICK_USEC_PER_SEC) * (uint64_t)EXTAL_CLOCK_HZ) +
           (((time_us % V0_SYSTICK_USEC_PER_SEC) * (uint64_t)EXTAL_CLOCK_HZ) /
            V0_SYSTICK_USEC_PER_SEC);
}

static V0_SRAM_TEXT void v0_systick_set_compare_count(uint32_t hart_id, uint64_t compare)
{
    v0_clint_regs_t *clint_regs = V0_CLINT;

    ll_v0_clint_set_mtimecmp_low(clint_regs, hart_id, UINT32_MAX);
    v0_systick_fence();
    ll_v0_clint_set_mtimecmp_high(clint_regs,
                                  hart_id,
                                  (uint32_t)(compare >> 32));
    ll_v0_clint_set_mtimecmp_low(clint_regs, hart_id, (uint32_t)compare);
    v0_systick_fence();
}

static V0_SRAM_TEXT void v0_systick_mtimer_irq_handler(uint32_t irq_id, void *user_ctx)
{
    irq_flags_t flags;
    uint64_t now_us;
    uint64_t deadline_us;
    systick_event_handler_t event_handler = NULL;

    (void)irq_id;
    (void)user_ctx;

    v0_systick_set_compare_count(V0_SYSTICK_CLINT_HART_ID,
                                 UINT64_MAX);

    flags = v0_systick_lock();
    if ((!s_v0_systick_state.is_initialized) ||
        (!s_v0_systick_state.oneshot_is_armed)) {
        v0_systick_unlock(flags);
        return;
    }

    deadline_us = s_v0_systick_state.pending_deadline_us;
    now_us = v0_systick_raw_time_us();
    if (now_us < deadline_us) {
        v0_systick_program_oneshot(deadline_us);
        v0_systick_unlock(flags);
        return;
    }

    s_v0_systick_state.oneshot_is_armed = false;
    s_v0_systick_state.pending_deadline_us = 0ULL;
    event_handler = s_v0_systick_state.event_handler;
    v0_systick_unlock(flags);

    if (event_handler != NULL) {
        event_handler();
    }
}
#endif

error_code_t systick_init(void)
{
#if !defined(CONFIG_OS_BACKEND_FREERTOS)
    error_code_t ret;
#endif

    if (s_v0_systick_state.is_initialized) {
        return IM_OK;
    }

#if !defined(CONFIG_OS_BACKEND_FREERTOS)
    v0_systick_set_compare_count(V0_SYSTICK_CLINT_HART_ID,
                                 UINT64_MAX);

    ret = sys_irq_request((uint32_t)IRQ_V_MTIMER,
                         v0_systick_mtimer_irq_handler,
                         "v0_mtimer",
                         NULL);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_cpu_irq_enable_mtimer();
    if (ret != IM_OK) {
        (void)sys_irq_release((uint32_t)IRQ_V_MTIMER);
        return ret;
    }
#endif

    s_v0_systick_state.pending_deadline_us = 0ULL;
    s_v0_systick_state.oneshot_is_armed = false;
    s_v0_systick_state.is_initialized = true;
    return IM_OK;
}

error_code_t systick_resume(void)
{
    error_code_t ret;

    if (!s_v0_systick_state.is_initialized) {
        return systick_init();
    }

#if !defined(CONFIG_OS_BACKEND_FREERTOS)
    s_v0_systick_state.pending_deadline_us = 0ULL;
    s_v0_systick_state.oneshot_is_armed = false;
    v0_systick_set_compare_count(V0_SYSTICK_CLINT_HART_ID,
                                 UINT64_MAX);
    ret = im_cpu_irq_enable_mtimer();
    if (ret != IM_OK) {
        return ret;
    }
#else
    ret = IM_OK;
#endif
    return ret;
}

V0_SRAM_TEXT bool systick_is_initialized(void)
{
    return s_v0_systick_state.is_initialized;
}

V0_SRAM_TEXT uint64_t systick_get_time_us(void)
{
    if (!systick_is_initialized()) {
        return 0ULL;
    }

    return v0_systick_raw_time_us();
}

V0_SRAM_TEXT uint64_t systick_get_time_ns(void)
{
    if (!systick_is_initialized()) {
        return 0ULL;
    }

    return v0_systick_raw_time_ns();
}

V0_SRAM_TEXT uint64_t systick_get_time_ms(void)
{
    if (!systick_is_initialized()) {
        return 0ULL;
    }

    return v0_systick_cycles_to_ms(v0_systick_read_mtime());
}

V0_SRAM_TEXT void systick_delay_us(uint32_t delay_us)
{
    uint64_t start_time_us;

    if (!systick_is_initialized()) {
        return;
    }

    start_time_us = systick_get_time_us();
    while ((systick_get_time_us() - start_time_us) < (uint64_t)delay_us) {
    }
}

V0_SRAM_TEXT void systick_delay_ms(uint32_t delay_ms)
{
    uint32_t start_time_ms;

    if (!systick_is_initialized()) {
        return;
    }

    start_time_ms = (uint32_t)systick_get_time_ms();
    while ((uint32_t)((uint32_t)systick_get_time_ms() - start_time_ms) < delay_ms) {
    }
}

V0_SRAM_TEXT uint64_t im_log_port_get_timestamp_us(void *user_ctx)
{
    (void)user_ctx;
    return systick_get_time_us();
}

#if !defined(CONFIG_OS_BACKEND_FREERTOS)
static V0_SRAM_TEXT void v0_systick_program_oneshot(uint64_t expires)
{
    uint64_t now_us;
    uint64_t compare_us;

    now_us = systick_get_time_us();
    compare_us = (expires > now_us) ? expires : (now_us + 1ULL);
    v0_systick_set_compare_count(V0_SYSTICK_CLINT_HART_ID,
                                 v0_systick_us_to_cycles(compare_us));
}
#endif

V0_SRAM_TEXT void systick_set_next_time(uint64_t expires)
{
#if defined(CONFIG_OS_BACKEND_FREERTOS)
    (void)expires;
#else
    irq_flags_t flags;

    if (!systick_is_initialized()) {
        return;
    }

    flags = v0_systick_lock();
    s_v0_systick_state.pending_deadline_us = expires;
    s_v0_systick_state.oneshot_is_armed = true;
    v0_systick_program_oneshot(expires);
    v0_systick_unlock(flags);
#endif
}

V0_SRAM_TEXT void systick_cancel_event(void)
{
#if !defined(CONFIG_OS_BACKEND_FREERTOS)
    irq_flags_t flags;

    flags = v0_systick_lock();
    s_v0_systick_state.oneshot_is_armed = false;
    s_v0_systick_state.pending_deadline_us = 0ULL;
    v0_systick_set_compare_count(V0_SYSTICK_CLINT_HART_ID,
                                 UINT64_MAX);
    v0_systick_unlock(flags);
#endif
}

void systick_set_event_callback(systick_event_handler_t callback)
{
    irq_flags_t flags;

    flags = v0_systick_lock();
    s_v0_systick_state.event_handler = callback;
    v0_systick_unlock(flags);
}

error_code_t hal_v0_timer_init(void)
{
    return systick_init();
}

V0_SRAM_TEXT bool hal_v0_timer_is_initialized(void)
{
    return systick_is_initialized();
}

V0_SRAM_TEXT error_code_t hal_v0_timer_get_count(uint64_t *count_out)
{
    if (count_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!systick_is_initialized()) {
        return IM_ERR_NOT_READY;
    }

    *count_out = v0_systick_read_mtime();
    return IM_OK;
}

V0_SRAM_TEXT error_code_t hal_v0_timer_get_time_us(uint64_t *time_us_out)
{
    uint64_t count;
    error_code_t ret;

    if (time_us_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_v0_timer_get_count(&count);
    if (ret != IM_OK) {
        return ret;
    }

    *time_us_out = v0_systick_cycles_to_us(count, NULL);
    return IM_OK;
}

V0_SRAM_TEXT error_code_t hal_v0_timer_get_time_ms(uint32_t *time_ms_out)
{
    uint64_t time_us;
    error_code_t ret;

    if (time_ms_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_v0_timer_get_time_us(&time_us);
    if (ret != IM_OK) {
        return ret;
    }

    *time_ms_out = (uint32_t)(time_us / V0_SYSTICK_USEC_PER_MSEC);
    return IM_OK;
}

V0_SRAM_TEXT error_code_t hal_v0_timer_delay_us(uint32_t delay_us)
{
    uint64_t start_us;
    uint64_t now_us;
    error_code_t ret;

    ret = hal_v0_timer_get_time_us(&start_us);
    if (ret != IM_OK) {
        return ret;
    }

    do {
        ret = hal_v0_timer_get_time_us(&now_us);
        if (ret != IM_OK) {
            return ret;
        }
    } while ((now_us - start_us) < (uint64_t)delay_us);

    return IM_OK;
}

V0_SRAM_TEXT error_code_t hal_v0_timer_delay_ms(uint32_t delay_ms)
{
    if (delay_ms > (UINT32_MAX / (uint32_t)V0_SYSTICK_USEC_PER_MSEC)) {
        return IM_ERR_INVALID_PARAM;
    }

    return hal_v0_timer_delay_us(delay_ms * (uint32_t)V0_SYSTICK_USEC_PER_MSEC);
}

V0_SRAM_TEXT error_code_t hal_v0_timer_set_deadline_us(uint64_t deadline_us)
{
#if defined(CONFIG_OS_BACKEND_FREERTOS)
    (void)deadline_us;
    return IM_ERR_UNSUPPORTED;
#else
    if (!systick_is_initialized()) {
        return IM_ERR_NOT_READY;
    }

    systick_set_next_time(deadline_us);
    return IM_OK;
#endif
}

V0_SRAM_TEXT error_code_t hal_v0_timer_cancel_deadline(void)
{
#if defined(CONFIG_OS_BACKEND_FREERTOS)
    return IM_ERR_UNSUPPORTED;
#else
    if (!systick_is_initialized()) {
        return IM_ERR_NOT_READY;
    }

    systick_cancel_event();
    return IM_OK;
#endif
}

error_code_t sys_time_init(void)
{
    return systick_init();
}

V0_SRAM_TEXT bool sys_time_is_initialized(void)
{
    return systick_is_initialized();
}

V0_SRAM_TEXT uint64_t sys_time_get_us(void)
{
    return systick_get_time_us();
}

V0_SRAM_TEXT uint32_t sys_time_get_ms(void)
{
    return (uint32_t)systick_get_time_ms();
}

V0_SRAM_TEXT void sys_time_delay_us(uint32_t delay_us)
{
    systick_delay_us(delay_us);
}

V0_SRAM_TEXT void sys_time_delay_ms(uint32_t delay_ms)
{
    systick_delay_ms(delay_ms);
}
