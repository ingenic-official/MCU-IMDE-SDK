/**
 * @file skw6621_compat.c
 * @brief SDIO/GPIO/IRQ and FreeRTOS shims for the SKW6621 vendor libraries.
 *
 * The precompiled libskw_sdio.a references Linux kernel APIs
 * (sdio_claim_host, gpio_get_value, request_irq, etc.).  This file maps
 * those to the proj MSC SDIO and driver APIs.
 */
#include "msc-core.h"
#include "msc-sdio-cis.h"
#include "msc-sdio-io.h"
#include "msc-sdio-irq.h"
#include "skw6621_sdio_compat.h"

#include "hal_gpio.h"
#include "im_gpio.h"
#include "im_config.h"
#include "im_irq.h"
#include "im_hrtimer.h"

#include <os/mutex.h>

#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* --------------------------------------------------------------------------
 *  OS mutex shims
 * -------------------------------------------------------------------------- */

/*
 * libskw_sdio.a / libskw_wifi.a are precompiled against the old os/mutex.h
 * names (mutex_init, mutex_lock, mutex_unlock).  The mutex struct layout is
 * unchanged, so forward the legacy symbols to the current os_* API.
 */

void mutex_init(struct mutex *mutex)
{
    os_mutex_init(mutex);
}

void mutex_lock(struct mutex *mutex)
{
    os_mutex_lock(mutex);
}

void mutex_unlock(struct mutex *mutex)
{
    os_mutex_unlock(mutex);
}

/* --------------------------------------------------------------------------
 *  GPIO helpers
 * -------------------------------------------------------------------------- */

/** Number of pins per GPIO port. */
#define GPIO_PER_PORT  32U

/** GPIO port register array (port 0-4 → GPIOA-GPIOE). */
static const gpio_regs_t *const gpio_ports[HAL_GPIO_PORT_COUNT] = {
    GPIOA, GPIOB, GPIOC, GPIOD, GPIOE,
};

/** GPIO interrupt table: one IRQ_GPIOx per port. */
static const uint32_t gpio_irq_table[HAL_GPIO_PORT_COUNT] = {
    IRQ_GPIOA, IRQ_GPIOB, IRQ_GPIOC, IRQ_GPIOD, IRQ_GPIOE,
};

/**
 * @brief Range-check a GPIO number and split into (port_index, pin_mask).
 * @return 0 on success, -1 if the GPIO number is out of range.
 */
static int gpio_decode(unsigned int gpio, unsigned int *port_out,
                       uint32_t *pin_mask_out)
{
    unsigned int port;

    port = gpio / GPIO_PER_PORT;
    if (port >= HAL_GPIO_PORT_COUNT) {
        return -1;
    }

    if (port_out != NULL) {
        *port_out = port;
    }
    if (pin_mask_out != NULL) {
        *pin_mask_out = (uint32_t)(1UL << (gpio % GPIO_PER_PORT));
    }
    return 0;
}

/* --------------------------------------------------------------------------
 *  GPIO API
 * -------------------------------------------------------------------------- */

int gpio_get_value(unsigned int gpio)
{
    unsigned int          port;
    uint32_t              pin_mask;
    hal_gpio_pin_state_t  state;

    if (gpio_decode(gpio, &port, &pin_mask) != 0) {
        return -1;
    }

    if (hal_gpio_read_pin(gpio_ports[port], pin_mask, &state) != IM_OK) {
        return -1;
    }

    return (state == HAL_GPIO_PIN_SET) ? 1 : 0;
}

int gpio_to_irq(unsigned int gpio)
{
    unsigned int port;

    if (gpio_decode(gpio, &port, NULL) != 0) {
        return -1;
    }

    return (int)gpio_irq_table[port];
}

/* --------------------------------------------------------------------------
 *  IRQ API
 * -------------------------------------------------------------------------- */

/**
 * @brief Thin wrapper that adapts the vendor's IRQ handler signature
 *        (int irq, void *arg) to the proj signature (uint32_t irq, void *arg).
 */
struct irq_wrapper {
    void (*vendor_handler)(int irq, void *arg);
    void *vendor_arg;
};

static struct irq_wrapper s_irq_wrapper;

static void irq_handler_thunk(uint32_t irq_id, void *arg)
{
    struct irq_wrapper *wrap = (struct irq_wrapper *)arg;

    (void)irq_id;
    if ((wrap != NULL) && (wrap->vendor_handler != NULL)) {
        wrap->vendor_handler((int)irq_id, wrap->vendor_arg);
    }
}

void request_irq(int irq,
                 unsigned int flags,
                 void (*handler)(int irq, void *arg),
                 const char *name, void *dev)
{
    error_code_t status;

    (void)flags;

    s_irq_wrapper.vendor_handler = handler;
    s_irq_wrapper.vendor_arg     = dev;

    if (irq < 0) {
        return;
    }

    status = sys_irq_request((uint32_t)irq, irq_handler_thunk,
                            name, &s_irq_wrapper);
    if (status != IM_OK) {
        printf("SKW compat: request_irq(%d) failed ret=%d\n",
               irq, (int)status);
    }
}

void disable_irq(int irq)
{
    if (irq < 0)
        return;
    sys_irq_disable((uint32_t)irq);
}

void enable_irq(int irq)
{
    if (irq < 0)
        return;
    sys_irq_enable((uint32_t)irq);
}

/* --------------------------------------------------------------------------
 *  SDIO API
 * -------------------------------------------------------------------------- */

void sdio_claim_host(struct sdio_func *func)
{
    if ((func == NULL) || (func->card == NULL) || (func->card->host == NULL)) {
        return;
    }
    msc_sdio_claim_host(func->card->host);
}

void sdio_release_host(struct sdio_func *func)
{
    if ((func == NULL) || (func->card == NULL) || (func->card->host == NULL)) {
        return;
    }
    msc_sdio_release_host(func->card->host);
}

unsigned char sdio_readb(struct sdio_func *func, unsigned int addr,
                         int *err_ret)
{
    uint8_t      val;
    error_code_t ec;

    ec = msc_sdio_readb(func, (uint32_t)addr, &val);
    if (err_ret != NULL) {
        *err_ret = (int)ec;
    }
    return val;
}

void sdio_writeb(struct sdio_func *func, unsigned char b,
                 unsigned int addr, int *err_ret)
{
    error_code_t ec;

    ec = msc_sdio_writeb(func, (uint8_t)b, (uint32_t)addr);
    if (err_ret != NULL) {
        *err_ret = (int)ec;
    }
}

uint32_t sdio_readl(struct sdio_func *func, unsigned int addr,
                    int *err_ret)
{
    uint32_t     val = 0U;
    error_code_t ec;

    ec = msc_sdio_readl(func, (uint32_t)addr, &val);
    if (err_ret != NULL) {
        *err_ret = (int)ec;
    }
    return val;
}

void sdio_writel(struct sdio_func *func, uint32_t b,
                 unsigned int addr, int *err_ret)
{
    error_code_t ec;

    ec = msc_sdio_writel(func, b, (uint32_t)addr);
    if (err_ret != NULL) {
        *err_ret = (int)ec;
    }
}

unsigned char sdio_f0_readb(struct sdio_func *func, unsigned int addr,
                            int *err_ret)
{
    uint8_t      val;
    error_code_t ec;

    ec = msc_sdio_f0_readb(func, (uint32_t)addr, &val);
    if (err_ret != NULL) {
        *err_ret = (int)ec;
    }
    return val;
}

int sdio_release_irq(struct sdio_func *func)
{
    return (int)msc_sdio_release_irq(func);
}

/* --------------------------------------------------------------------------
 *  Additional FreeRTOS / platform stubs
 * -------------------------------------------------------------------------- */

#include "FreeRTOS.h"
#include "task.h"
#include "portmacro.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"

BaseType_t __real_xTaskCreate(TaskFunction_t pxTaskCode,
                              const char * const pcName,
                              const configSTACK_DEPTH_TYPE uxStackDepth,
                              void * const pvParameters,
                              UBaseType_t uxPriority,
                              TaskHandle_t * const pxCreatedTask);

/*
 * The vendor workqueues are created at priority 3 inside libskw_wifi.a, the
 * same level the lwIP tcpip thread now runs at (TCPIP_THREAD_PRIO 3).
 * skw_rx_wq is where received packets enter tcpip_inpkt(), and skw_tx_wq
 * services command frames, so both must stay above the tcpip thread; at
 * equal priority they sink into one round-robin band and every handoff waits
 * up to a tick.  Keep one level of headroom over tcpip.
 */
#define SKW_COMPAT_WIFI_WQ_PRIORITY  4U

/*
 * wpa_supplicant's event loop and its control-interface worker are created at
 * priority 2 inside libwpa_supplicant.a. Run them with the tcpip thread so
 * scan/connect replies are not left a tick behind network processing.
 */
#define SKW_COMPAT_WPA_PRIORITY      3U

static UBaseType_t skw_compat_task_priority(const char *name,
                                            UBaseType_t requested_priority)
{
    if (name == NULL) {
        return requested_priority;
    }

    if ((strcmp(name, "skw_rx_wq") == 0) ||
        (strcmp(name, "skw_tx_wq") == 0) ||
        (strcmp(name, "skw_work_wq") == 0)) {
        return SKW_COMPAT_WIFI_WQ_PRIORITY;
    }

    if ((strcmp(name, "wpa_supplicant") == 0) ||
        (strcmp(name, "wpa_ctrl_iface") == 0)) {
        return SKW_COMPAT_WPA_PRIORITY;
    }

    return requested_priority;
}

BaseType_t __wrap_xTaskCreate(TaskFunction_t pxTaskCode,
                              const char * const pcName,
                              const configSTACK_DEPTH_TYPE uxStackDepth,
                              void * const pvParameters,
                              UBaseType_t uxPriority,
                              TaskHandle_t * const pxCreatedTask)
{
    UBaseType_t effective_priority =
        skw_compat_task_priority(pcName, uxPriority);

    if (effective_priority >= (UBaseType_t)configMAX_PRIORITIES) {
        effective_priority = (UBaseType_t)configMAX_PRIORITIES - 1U;
        printf("SKW compat: clamp task %s priority %lu -> %lu\n",
               pcName != NULL ? pcName : "<unnamed>",
               (unsigned long)uxPriority,
               (unsigned long)effective_priority);
    }

    return __real_xTaskCreate(pxTaskCode, pcName, uxStackDepth, pvParameters,
                              effective_priority, pxCreatedTask);
}

/*
 * skw_msg_xmit_timeout() in the precompiled Wi-Fi library queues its TX work
 * before clearing the previous command-completion bit.  With the current
 * scheduler the high-priority TX/RX tasks can complete a fast command in that
 * window, after which the caller clears the new completion and waits for the
 * full timeout.  The vendor object has a single call site for skw_wakeup_tx(),
 * immediately followed by xEventGroupClearBits(), so defer that one wakeup
 * until the compatibility event-group layer has completed the clear.
 */

/**
 * @brief Wrapper for FreeRTOS task notifications.
 *
 * The vendor library was compiled against an older FreeRTOS where
 * xTaskNotifyWait was a real function.  The current SDK provides it as a
 * macro that expands to xTaskGenericNotifyWait — we undefine the macro
 * and provide a real function with the same name for link compatibility.
 */
#ifdef xTaskNotifyWait
#undef xTaskNotifyWait
#endif
BaseType_t xTaskNotifyWait(uint32_t ulBitsToClearOnEntry,
                           uint32_t ulBitsToClearOnExit,
                           uint32_t *pulNotificationValue,
                           TickType_t xTicksToWait)
{
    return xTaskGenericNotifyWait(tskDEFAULT_INDEX_TO_NOTIFY,
                                  ulBitsToClearOnEntry,
                                  ulBitsToClearOnExit,
                                  pulNotificationValue,
                                  xTicksToWait);
}

#if defined(CONFIG_WIRELESS_SKW6621_BT) || defined(CONFIG_WIRELESS_SKW6621_BLE)
/*
 * libbtstack_swt.a uses the pre-10.4 notification ABI, without an index as
 * the second argument. CMake renames only that archive's references to these
 * wrappers, leaving the firmware's FreeRTOS V11 ABI intact.  Both wrappers
 * use index 0.  The shared archive needs them for Classic BT and BLE-only
 * builds.
 */
BaseType_t swtbt_oldabi_xTaskGenericNotify(TaskHandle_t xTaskToNotify,
                                          uint32_t ulValue,
                                          eNotifyAction eAction,
                                          uint32_t *pulPreviousValue)
{
    return xTaskGenericNotify(xTaskToNotify, tskDEFAULT_INDEX_TO_NOTIFY,
                             ulValue, eAction, pulPreviousValue);
}

BaseType_t swtbt_oldabi_xTaskGenericNotifyFromISR(
    TaskHandle_t xTaskToNotify,
    uint32_t ulValue,
    eNotifyAction eAction,
    uint32_t *pulPreviousValue,
    BaseType_t *pxHigherPriorityTaskWoken)
{
    return xTaskGenericNotifyFromISR(xTaskToNotify, tskDEFAULT_INDEX_TO_NOTIFY,
                                    ulValue, eAction, pulPreviousValue,
                                    pxHigherPriorityTaskWoken);
}
#endif

/**
 * @brief Yield wrapper — older FreeRTOS used vPortYield() instead of
 *        the portYIELD() macro.
 */
void vPortYield(void)
{
    portYIELD();
}

/* --------------------------------------------------------------------------
 *  GPIO setup — pin reservation and mode configuration
 *  GPIO number = port_index * 32 + pin (port_index 0..4 = GPIOA..GPIOE)
 * -------------------------------------------------------------------------- */

/**
 * @brief Reserve one GPIO pin for a driver.
 * @param gpio GPIO number.
 * @param label Owner name; must point to storage that stays valid until release.
 * @return 0 on success, -1 on error.
 */
int gpio_request(unsigned int gpio, const char *label)
{
    unsigned int port;

    port = gpio / GPIO_PER_PORT;
    if ((port >= HAL_GPIO_PORT_COUNT) || (label == NULL)) {
        return -1;
    }

    return (im_gpio_request_pin((im_gpio_port_t)(port + 1U),
                                (uint8_t)(gpio % GPIO_PER_PORT),
                                label) == IM_OK) ? 0 : -1;
}

/**
 * @brief Release a GPIO pin reservation.
 * @param gpio GPIO number.
 */
void gpio_release(int gpio)
{
    unsigned int port;

    port = gpio / GPIO_PER_PORT;
    if (port >= HAL_GPIO_PORT_COUNT) {
        return;
    }

    (void)im_gpio_release_pin((im_gpio_port_t)(port + 1U),
                              (uint8_t)(gpio % GPIO_PER_PORT));
}

/**
 * @brief Configure one GPIO pin.
 * @param gpio GPIO number.
 * @param func Pin mode: GPIO_INPUT, GPIO_OUTPUT0 or GPIO_OUTPUT1
 *             (hal_gpio_mode_t values).
 */
void gpio_set_func(int gpio, int func)
{
    unsigned int     port;
    uint32_t         pin_mask;
    hal_gpio_init_t  init;

    if (gpio_decode(gpio, &port, &pin_mask) != 0) {
        return;
    }

    hal_gpio_struct_init(&init);
    init.gpiox    = (gpio_regs_t *)gpio_ports[port];
    init.pin_mask = pin_mask;
    init.mode     = (hal_gpio_mode_t)func;
    (void)hal_gpio_init(&init);
}

/* --------------------------------------------------------------------------
 *  High-resolution timer compatibility (used by vendor workqueue layer)
 * -------------------------------------------------------------------------- */

int hrtimer_start(struct hrtimer *timer, uint64_t expires)
{
    bool was_queued;
    error_code_t status;

    if (timer == NULL)
        return -1;

    os_hrtimer_core_init();
    was_queued = os_hrtimer_is_queued((os_hrtimer_t *)timer);
    status = os_hrtimer_start((os_hrtimer_t *)timer, expires);
    if (status != IM_OK)
        return -1;
    return was_queued ? 1 : 0;
}

int hrtimer_cancel(struct hrtimer *timer)
{
    bool was_queued;
    error_code_t status;

    if (timer == NULL)
        return 0;

    was_queued = os_hrtimer_is_queued((os_hrtimer_t *)timer);
    status = os_hrtimer_cancel((os_hrtimer_t *)timer);
    if (status != IM_OK)
        return -1;
    return was_queued ? 1 : 0;
}

/* --------------------------------------------------------------------------
 *  lwIP IPv6 output stub (only when lwIP is built without IPv6)
 * -------------------------------------------------------------------------- */

/*
 * The precompiled SKW libraries reference ethip6_output.  When lwIP is built
 * with LWIP_IPV6 the real symbol comes from lwip/core/ipv6/ethip6.c, so this
 * fallback is compiled in only for IPv4-only builds to satisfy the linker.
 */
#if !LWIP_IPV6
err_t ethip6_output(struct netif *netif, struct pbuf *q,
                    const void *ip6addr)
{
    (void)netif;
    (void)q;
    (void)ip6addr;
    return ERR_IF;
}
#endif

/* --------------------------------------------------------------------------
 *  Additional SDIO wrappers
 * -------------------------------------------------------------------------- */

int sdio_set_block_size(struct sdio_func *func, unsigned int blksz)
{
    return (int)msc_sdio_set_block_size(func, (uint32_t)blksz);
}

int sdio_claim_irq(struct sdio_func *func,
                   void (*irq_handle)(struct sdio_func *func))
{
    return msc_sdio_claim_irq(func, irq_handle);
}

int sdio_enable_func(struct sdio_func *func)
{
    return (int)msc_sdio_enable_func(func);
}

int sdio_disable_func(struct sdio_func *func)
{
    return (int)msc_sdio_disable_func(func);
}

int sdio_readsb(struct sdio_func *func, void *dst, unsigned int addr,
                unsigned int count)
{
    return (int)msc_sdio_readsb(func, dst, (uint32_t)addr, (uint32_t)count);
}

int sdio_writesb(struct sdio_func *func, unsigned int addr,
                 const void *src, unsigned int count)
{
    return (int)msc_sdio_writesb(func, (uint32_t)addr, src, (uint32_t)count);
}

/* --------------------------------------------------------------------------
 *  udelay / mdelay — microsecond and millisecond delay
 * -------------------------------------------------------------------------- */

#include "im_time.h"

void udelay(unsigned int usec)
{
    sys_time_delay_us((uint32_t)usec);
}

void mdelay(unsigned int msec)
{
    sys_time_delay_ms((uint32_t)msec);
}

/* --------------------------------------------------------------------------
 *  gpio_set_value — GPIO output control
 * -------------------------------------------------------------------------- */

void gpio_set_value(unsigned int gpio, int value)
{
    unsigned int          port;
    uint32_t              pin_mask;

    if (gpio_decode(gpio, &port, &pin_mask) != 0) {
        return;
    }

    if (value != 0) {
        hal_gpio_write_pin(gpio_ports[port], pin_mask, HAL_GPIO_PIN_SET);
    } else {
        hal_gpio_write_pin(gpio_ports[port], pin_mask, HAL_GPIO_PIN_RESET);
    }
}

/* --------------------------------------------------------------------------
 *  FreeRTOS Timer API compat (older API surface not in freertos_timer.c)
 * -------------------------------------------------------------------------- */

#include "timers.h"

#ifdef xTimerGenericCommand
#undef xTimerGenericCommand
#endif
BaseType_t xTimerGenericCommand(TimerHandle_t xTimer,
                                const BaseType_t xCommandID,
                                const TickType_t xOptionalValue,
                                BaseType_t *pxHigherPriorityTaskWoken,
                                const TickType_t xTicksToWait)
{
    if (xCommandID >= tmrFIRST_FROM_ISR_COMMAND) {
        return xTimerGenericCommandFromISR(xTimer, xCommandID,
                                           xOptionalValue,
                                           pxHigherPriorityTaskWoken,
                                           xTicksToWait);
    }

    return xTimerGenericCommandFromTask(xTimer, xCommandID,
                                        xOptionalValue,
                                        pxHigherPriorityTaskWoken,
                                        xTicksToWait);
}

/* --------------------------------------------------------------------------
 *  Legacy shell callback compatibility
 * -------------------------------------------------------------------------- */

/**
 * @brief Satisfy the legacy memory-info callback referenced by libskw_sdio.a.
 */
struct cmd_arg;

void cmd_func_free(struct cmd_arg *arg, int argc, char **argv)
{
    (void)arg;
    (void)argc;
    (void)argv;
}

/* --------------------------------------------------------------------------
 *  SDIO block I/O (CMD53)
 * -------------------------------------------------------------------------- */

int sdio_memcpy_fromio(struct sdio_func *func, void *dst,
                       unsigned int addr, unsigned int count)
{
    return (int)msc_sdio_memcpy_fromio(func, dst, (uint32_t)addr,
                                       (uint32_t)count);
}

int sdio_memcpy_toio(struct sdio_func *func, unsigned int addr,
                     void *src, unsigned int count)
{
    return (int)msc_sdio_memcpy_toio(func, (uint32_t)addr, src,
                                     (uint32_t)count);
}

/* --------------------------------------------------------------------------
 *  hrtimer_init — high-resolution timer init stub
 * -------------------------------------------------------------------------- */

void hrtimer_init(struct hrtimer *timer,
                  void (*function)(struct hrtimer *))
{
    if (timer != NULL) {
        os_hrtimer_core_init();
        (void)os_hrtimer_init((os_hrtimer_t *)timer,
                              (os_hrtimer_callback_t)function);
    }
}
