#include "base.h"
#include "clint.h"
#include "systick.h"
#include "hal_cpm.h"
#include "ll_ost.h"
#include "im_mmio.h"
#include "im_irq.h"

/* OST driver owns IRQ_TCU_OST when enabled. Systick keeps LL timebase only. */
#if defined(CONFIG_DRIVER_OST)
#define IM_SYSTICK_USE_OST_IRQ        0
#else
#define IM_SYSTICK_USE_OST_IRQ        1
#endif

typedef struct {
    bool is_initialized;
#if IM_SYSTICK_USE_OST_IRQ
    bool oneshot_is_armed;
    uint64_t pending_deadline_us;
    systick_event_handler_t event_handler;
#endif
} sdk_systick_state_t;

static sdk_systick_state_t s_sdk_systick_state;

#define IM_SYSTICK_USEC_PER_SEC        1000000ULL
#define IM_SYSTICK_NSEC_PER_USEC       1000ULL
#define IM_SYSTICK_COUNTS_PER_USEC     (EXTAL_CLOCK_HZ / 1000000UL)
#define IM_SYSTICK_COUNTS_PER_MSEC     (EXTAL_CLOCK_HZ / 1000UL)
#define IM_SYSTICK_OST_MAX_COUNT       OST_COUNTER_MAX
#define IM_SYSTICK_OST_MAX_DELTA_US    (IM_SYSTICK_OST_MAX_COUNT / \
                                        IM_SYSTICK_COUNTS_PER_USEC)
#define IM_SYSTICK_MTIME_HIGH_QUOTIENT \
    ((uint32_t)(0x100000000ULL / IM_SYSTICK_COUNTS_PER_USEC))
#define IM_SYSTICK_MTIME_HIGH_REMAINDER \
    ((uint32_t)(0x100000000ULL % IM_SYSTICK_COUNTS_PER_USEC))
#define IM_SYSTICK_MTIME_MS_HIGH_QUOTIENT \
    ((uint32_t)(0x100000000ULL / IM_SYSTICK_COUNTS_PER_MSEC))
#define IM_SYSTICK_MTIME_MS_HIGH_REMAINDER \
    ((uint32_t)(0x100000000ULL % IM_SYSTICK_COUNTS_PER_MSEC))

static uint64_t v1_systick_cycles_to_us(uint64_t cycles,
                                        uint32_t *remainder_cycles_out);
static uint64_t v1_systick_cycles_to_ms(uint64_t cycles);
static uint64_t v1_systick_cycles_to_ns(uint64_t cycles);
#if IM_SYSTICK_USE_OST_IRQ
static void v1_systick_program_oneshot(uint64_t expires);
#endif

static uint32_t clint_read_mtime_low(void)
{
    return im_mmio_read_32(CLINT_BASE + CLINT_MTIMEL_OFFSET);
}

static uint32_t clint_read_mtime_high(void)
{
    return im_mmio_read_32(CLINT_BASE + CLINT_MTIMEH_OFFSET);
}

static uint64_t clint_read_mtime(void)
{
    uint32_t mtime_high_first;
    uint32_t mtime_low;
    uint32_t mtime_high_second;

    do {
        mtime_high_first = clint_read_mtime_high();
        mtime_low = clint_read_mtime_low();
        mtime_high_second = clint_read_mtime_high();
    } while (mtime_high_first != mtime_high_second);

    return (((uint64_t)mtime_high_first) << 32) | (uint64_t)mtime_low;
}

#if IM_SYSTICK_USE_OST_IRQ
static void v1_systick_default_event_handler(void)
{
}
#endif

static uint64_t v1_systick_raw_time_us(void)
{
    return v1_systick_cycles_to_us(clint_read_mtime(), NULL);
}

static uint64_t v1_systick_raw_time_ns(void)
{
    return v1_systick_cycles_to_ns(clint_read_mtime());
}

static uint64_t v1_systick_cycles_to_us(uint64_t cycles,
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

    high_div = cycles_high / IM_SYSTICK_COUNTS_PER_USEC;
    high_rem = cycles_high % IM_SYSTICK_COUNTS_PER_USEC;
    low_div = cycles_low / IM_SYSTICK_COUNTS_PER_USEC;
    low_rem = cycles_low % IM_SYSTICK_COUNTS_PER_USEC;

    combined_rem = (high_rem * IM_SYSTICK_MTIME_HIGH_REMAINDER) + low_rem;

    total_us = ((uint64_t)cycles_high * IM_SYSTICK_MTIME_HIGH_QUOTIENT) +
               ((uint64_t)high_div * IM_SYSTICK_MTIME_HIGH_REMAINDER) +
               (uint64_t)low_div +
               (uint64_t)(combined_rem / IM_SYSTICK_COUNTS_PER_USEC);

    if (remainder_cycles_out != NULL) {
        *remainder_cycles_out = combined_rem % IM_SYSTICK_COUNTS_PER_USEC;
    }

    return total_us;
}

static uint64_t v1_systick_cycles_to_ns(uint64_t cycles)
{
    uint32_t remainder_cycles;
    uint64_t total_us;

    total_us = v1_systick_cycles_to_us(cycles, &remainder_cycles);
    return (total_us * IM_SYSTICK_NSEC_PER_USEC) +
           (uint64_t)(((uint32_t)remainder_cycles *
                       (uint32_t)IM_SYSTICK_NSEC_PER_USEC) /
                      IM_SYSTICK_COUNTS_PER_USEC);
}

static uint64_t v1_systick_cycles_to_ms(uint64_t cycles)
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

    high_div = cycles_high / IM_SYSTICK_COUNTS_PER_MSEC;
    high_rem = cycles_high % IM_SYSTICK_COUNTS_PER_MSEC;
    low_div = cycles_low / IM_SYSTICK_COUNTS_PER_MSEC;
    low_rem = cycles_low % IM_SYSTICK_COUNTS_PER_MSEC;

    combined_rem = (high_rem * IM_SYSTICK_MTIME_MS_HIGH_REMAINDER) + low_rem;

    return ((uint64_t)cycles_high * IM_SYSTICK_MTIME_MS_HIGH_QUOTIENT) +
           ((uint64_t)high_div * IM_SYSTICK_MTIME_MS_HIGH_REMAINDER) +
           (uint64_t)low_div +
           (uint64_t)(combined_rem / IM_SYSTICK_COUNTS_PER_MSEC);
}

static void v1_systick_ost_stop(void)
{
#if IM_SYSTICK_USE_OST_IRQ
    ll_ost_interrupt_status_clear(OST);
    ll_ost_interrupt_disable(OST);
#endif
    ll_ost_counter_disable(OST);
}

#if IM_SYSTICK_USE_OST_IRQ
static void v1_systick_ost_start(uint32_t delta_count)
{
    v1_systick_ost_stop();
    ll_ost_full_set(OST, delta_count);
    ll_ost_count_set(OST, 0U);
    ll_ost_interrupt_enable(OST);
    ll_ost_counter_enable(OST);
}

static void v1_systick_ost_irq_handler(uint32_t irq_id, void *user_ctx)
{
    uint64_t now_us;
    systick_event_handler_t event_handler;

    (void)irq_id;
    (void)user_ctx;

    v1_systick_ost_stop();

    if ((!s_sdk_systick_state.is_initialized) ||
        (!s_sdk_systick_state.oneshot_is_armed)) {
        return;
    }

    now_us = v1_systick_raw_time_us();
    if (now_us < s_sdk_systick_state.pending_deadline_us) {
        v1_systick_program_oneshot(s_sdk_systick_state.pending_deadline_us);
        return;
    }

    s_sdk_systick_state.oneshot_is_armed = false;
    event_handler = s_sdk_systick_state.event_handler;
    if (event_handler != NULL) {
        event_handler();
    }
}
#endif

static error_code_t v1_systick_hw_init(void)
{
    error_code_t ret;
    uint32_t timeout = 1000000U;

    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_TCU);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_OST);
    if (ret != IM_OK) {
        (void)hal_cpm_clk_disable(HAL_CPM_ID_GATE_TCU);
        return ret;
    }

    ll_ost_soft_reset(OST);
    while ((ll_ost_soft_reset_status_get(OST) & OST_SOFT_RST_STATUS) == 0U &&
           (timeout-- != 0U)) {
        __asm__ volatile ("nop");
    }
    if ((ll_ost_soft_reset_status_get(OST) & OST_SOFT_RST_STATUS) == 0U) {
        (void)hal_cpm_clk_disable(HAL_CPM_ID_GATE_OST);
        (void)hal_cpm_clk_disable(HAL_CPM_ID_GATE_TCU);
        return IM_ERR_TIMEOUT;
    }
    ll_ost_soft_reset_status_clear(OST);

    ll_ost_control_set(OST, 0U);
    ll_ost_clock_source_set(OST, (uint8_t)OST_CONTROL_EXT_EN);
    ll_ost_prescaler_set(OST, (uint8_t)OST_PRESCALER_DIV_1);
    ll_ost_shutdown_mode_set(OST, (uint8_t)OST_SHUTDOWN_SLOW_DOWN);
    ll_ost_count_mode_set(OST, (uint8_t)OST_COUNT_MODE_COUNT_TO_PERIOD);
    ll_ost_count_set(OST, 0U);
    v1_systick_ost_stop();

    return IM_OK;
}

error_code_t systick_init(void)
{
    error_code_t ret;

    if (s_sdk_systick_state.is_initialized) {
        return IM_OK;
    }

    ret = v1_systick_hw_init();
    if (ret != IM_OK) {
        return ret;
    }

#if IM_SYSTICK_USE_OST_IRQ
    ret = sys_irq_request(IRQ_TCU_OST,
                         v1_systick_ost_irq_handler,
                         "systick-ost",
                         NULL);
    if (ret != IM_OK) {
        (void)hal_cpm_clk_disable(HAL_CPM_ID_GATE_OST);
        (void)hal_cpm_clk_disable(HAL_CPM_ID_GATE_TCU);
        return ret;
    }

    ret = sys_irq_enable(IRQ_TCU_OST);
    if (ret != IM_OK) {
        (void)sys_irq_release(IRQ_TCU_OST);
        (void)hal_cpm_clk_disable(HAL_CPM_ID_GATE_OST);
        (void)hal_cpm_clk_disable(HAL_CPM_ID_GATE_TCU);
        return ret;
    }

    s_sdk_systick_state.event_handler = v1_systick_default_event_handler;
    s_sdk_systick_state.pending_deadline_us = 0ULL;
    s_sdk_systick_state.oneshot_is_armed = false;
#endif
    s_sdk_systick_state.is_initialized = true;
    return IM_OK;
}

error_code_t systick_resume(void)
{
    error_code_t ret;

    if (!s_sdk_systick_state.is_initialized) {
        return systick_init();
    }

    ret = v1_systick_hw_init();
    if (ret != IM_OK) {
        return ret;
    }

#if IM_SYSTICK_USE_OST_IRQ
    s_sdk_systick_state.pending_deadline_us = 0ULL;
    s_sdk_systick_state.oneshot_is_armed = false;
    ll_ost_interrupt_status_clear(OST);
    ll_ost_interrupt_enable(OST);
#endif
    return IM_OK;
}

bool systick_is_initialized(void)
{
    return s_sdk_systick_state.is_initialized;
}

uint64_t systick_get_time_us(void)
{
    if (!systick_is_initialized()) {
        return 0U;
    }

    return v1_systick_raw_time_us();
}

uint64_t systick_get_time_ns(void)
{
    if (!systick_is_initialized()) {
        return 0U;
    }

    return v1_systick_raw_time_ns();
}

uint64_t systick_get_time_ms(void)
{
    if (!systick_is_initialized()) {
        return 0U;
    }

    return v1_systick_cycles_to_ms(clint_read_mtime());
}

void systick_delay_us(uint32_t delay_us)
{
    uint64_t start_time_us;

    if (!systick_is_initialized()) {
        return;
    }

    start_time_us = systick_get_time_us();
    while ((systick_get_time_us() - start_time_us) < (uint64_t)delay_us) {
    }
}

void systick_delay_ms(uint32_t delay_ms)
{
    uint32_t start_time_ms;

    if (!systick_is_initialized()) {
        return;
    }

    start_time_ms = (uint32_t)systick_get_time_ms();
    while ((uint32_t)((uint32_t)systick_get_time_ms() - start_time_ms) < delay_ms) {
    }
}

uint64_t im_log_port_get_timestamp_us(void *user_ctx)
{
    (void)user_ctx;
    return systick_get_time_us();
}

#if IM_SYSTICK_USE_OST_IRQ
static void v1_systick_program_oneshot(uint64_t expires)
{
    uint64_t now_us;
    uint64_t delta_us;
    uint64_t delta_count;

    now_us = systick_get_time_us();
    delta_us = (expires > now_us) ? (expires - now_us) : 1ULL;
    if (delta_us > IM_SYSTICK_OST_MAX_DELTA_US) {
        delta_count = IM_SYSTICK_OST_MAX_COUNT;
    } else {
        delta_count = delta_us * IM_SYSTICK_COUNTS_PER_USEC;
    }

    v1_systick_ost_start((uint32_t)delta_count);
}
#endif

void systick_set_next_time(uint64_t expires)
{
#if IM_SYSTICK_USE_OST_IRQ
    if (!systick_is_initialized()) {
        return;
    }

    s_sdk_systick_state.pending_deadline_us = expires;
    s_sdk_systick_state.oneshot_is_armed = true;
    v1_systick_program_oneshot(expires);
#else
    (void)expires;
#endif
}

void systick_cancel_event(void)
{
#if IM_SYSTICK_USE_OST_IRQ
    s_sdk_systick_state.oneshot_is_armed = false;
    s_sdk_systick_state.pending_deadline_us = 0ULL;
    v1_systick_ost_stop();
#endif
}

void systick_set_event_callback(systick_event_handler_t callback)
{
#if IM_SYSTICK_USE_OST_IRQ
    if (callback == NULL) {
        s_sdk_systick_state.event_handler = v1_systick_default_event_handler;
        return;
    }

    s_sdk_systick_state.event_handler = callback;
#else
    (void)callback;
#endif
}

error_code_t sys_time_init(void)
{
    return systick_init();
}

bool sys_time_is_initialized(void)
{
    return systick_is_initialized();
}

uint64_t sys_time_get_us(void)
{
    return systick_get_time_us();
}

uint32_t sys_time_get_ms(void)
{
    return (uint32_t)systick_get_time_ms();
}

void sys_time_delay_us(uint32_t delay_us)
{
    systick_delay_us(delay_us);
}

void sys_time_delay_ms(uint32_t delay_ms)
{
    systick_delay_ms(delay_ms);
}
