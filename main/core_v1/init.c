/*
 * Core V1 firmware initialization.
 */

#include "init.h"

#include <stdint.h>

#include "driver_console.h"
#include "im_config.h"

#if defined(CONFIG_G32S10_V1_BOOT_V0)
#include "hal_v0_boot.h"
#endif
#include "im_error.h"
#include "im_log.h"
#include "im_time.h"
#include "im_irq.h"
#include "irqflags.h"
#include "os/os.h"
#include "v1_cpu.h"

#if defined(CONFIG_BSP_PINMUX)
#include "bsp_pinmux.h"
#endif

#if defined(CONFIG_DRIVER_CPM)
#include "hal_cpm.h"
#endif

#if defined(CONFIG_DFS)
#include "filesystem_init.h"
#endif

#if defined(CONFIG_MIDDLEWARE_SFC)
#include "board_sfc.h"
#endif

#if defined(CONFIG_OS_BACKEND_FREERTOS)
#define CORE_V1_MAIN_THREAD_STACK_SIZE 4096U
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL)
#include "im_shell.h"
#endif

#if defined(CONFIG_DRIVER_HRTIMER)
#include "im_hrtimer.h"
#endif

extern int main(void);

static void core_v1_wait_forever(void)
{
    for (;;) {
        v1_cpu_wfi();
    }
}

static void core_v1_idle_loop(void)
{
    for (;;) {
#if defined(CONFIG_MIDDLEWARE_SHELL) && !defined(CONFIG_MIDDLEWARE_SHELL_TASK)
        (void)im_shell_poll();
        sys_time_delay_ms(CONFIG_MIDDLEWARE_SHELL_IDLE_DELAY_MS);
#else
        v1_cpu_wfi();
#endif
    }
}

static error_code_t core_v1_early_init(void)
{
    error_code_t ret;

    ret = sys_irq_init();
    if (ret != IM_OK) {
        return ret;
    }

    ret = sys_time_init();
    if (ret != IM_OK) {
        return ret;
    }

#if defined(CONFIG_DRIVER_CPM)
    ret = hal_cpm_init();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_BSP_PINMUX)
    ret = bsp_pinmux_init();
    if (ret != IM_OK) {
        return ret;
    }
#endif

    ret = driver_console_init();
    if (ret != IM_OK) {
        return ret;
    }

#if defined(CONFIG_MIDDLEWARE_SFC)
    /* Registration only copies the board description and initializes the
     * lifecycle mutex; the SFC hardware is not touched before the scheduler
     * and file-system services are up. A failure here is a build/board error
     * and cannot recover at runtime. */
    ret = board_sfc_register_devices();
    if (ret != IM_OK) {
        IM_LOGE("board SFC registration failed ret=%d", (int)ret);
        return ret;
    }
#endif

#if defined(CONFIG_DRIVER_HRTIMER)
    os_hrtimer_core_init();
#endif

    return IM_OK;
}

static void core_v1_driver_init(void)
{
#if defined(CONFIG_G32S10_V1_BOOT_V0)
    error_code_t ret;
    hal_v0_boot_status_t v0_status = {0};

#if defined(CONFIG_DRIVER_CPM)
    /* Calibrate the internal ROSC2 before V0 is released, so both cores run
     * off a trimmed LP clock. This is deliberately not inside hal_cpm_init():
     * that runs before bsp_pinmux_init()/driver_console_init(), where a
     * failure could not be reported at all. The clock table's ROSC2 rate is a
     * nominal constant fixed by FSEL, so calibrating after it was built does
     * not leave a stale frequency behind. */
    ret = hal_cpm_rosc2_trim();
    if (ret != IM_OK) {
        IM_LOGW("rosc2 trim failed ret=%d (LP-domain clock may be off)",
                (int)ret);
    }
#endif

    ret = hal_v0_boot_start_embedded(CONFIG_G32S10_V1_BOOT_V0_TIMEOUT_MS, &v0_status);
    if (ret != IM_OK) {
        IM_LOGE("V0 boot failed ret=%d marker=0x%08lx magic=0x%08lx state=0x%08lx heartbeat=0x%08lx",
                (int)ret,
                (unsigned long)v0_status.marker_addr,
                (unsigned long)v0_status.magic,
                (unsigned long)v0_status.state,
                (unsigned long)v0_status.heartbeat);
        return;
    }

    IM_LOGI("V0 boot ok marker=0x%08lx magic=0x%08lx state=0x%08lx heartbeat=0x%08lx",
            (unsigned long)v0_status.marker_addr,
            (unsigned long)v0_status.magic,
            (unsigned long)v0_status.state,
            (unsigned long)v0_status.heartbeat);

#endif
}

#if defined(CONFIG_MIDDLEWARE_SHELL)
static void core_v1_shell_service_init(void)
{
    error_code_t ret;

    ret = im_shell_init(NULL);
    if (ret != IM_OK) {
        IM_LOGE("shell init failed ret=%d", (int)ret);
        return;
    }

    ret = im_shell_start();
    if (ret != IM_OK) {
        IM_LOGE("shell start failed ret=%d", (int)ret);
        return;
    }
}
#endif

#if defined(CONFIG_OS_BACKEND_FREERTOS)
static void core_v1_os_start(void)
{
    if (os_is_running()) {
        return;
    }

    IM_LOGI("start FreeRTOS scheduler");
    os_start_scheduler();
    IM_LOGE("FreeRTOS scheduler returned");
}
#endif

#if defined(CONFIG_OS_BACKEND_FREERTOS)
static void core_v1_main_thread_entry(void *data)
{
    (void)data;

    (void)main();
}

static error_code_t core_v1_main_thread_start(void)
{
    thread_ptr_t thread;

    thread = os_thread_create("main",
                           CORE_V1_MAIN_THREAD_STACK_SIZE,
                           core_v1_main_thread_entry,
                           NULL);
    if (thread == NULL) {
        return IM_ERR_NOT_READY;
    }

    return IM_OK;
}
#endif

static void core_v1_service_init(void)
{
#if defined(CONFIG_DFS) || defined(CONFIG_OS_BACKEND_FREERTOS)
    error_code_t ret = IM_OK;
#endif

    IM_LOGI("payload entered");

#if defined(CONFIG_DFS)
    ret = file_system_init();
    if (ret != IM_OK) {
        IM_LOGE("file system init failed ret=%d", (int)ret);
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL)
    core_v1_shell_service_init();
#endif

#if defined(CONFIG_OS_BACKEND_FREERTOS)
    ret = core_v1_main_thread_start();
    if (ret != IM_OK) {
        IM_LOGE("main thread start failed ret=%d", (int)ret);
        core_v1_wait_forever();
    }

    core_v1_os_start();
#else
    (void)main();
#endif
}

void core_v1_init(void)
{
    error_code_t ret;

    ret = core_v1_early_init();
    if (ret != IM_OK) {
        IM_LOGE("core_v1 early init failed ret=%d", (int)ret);
        core_v1_wait_forever();
    }

    core_v1_driver_init();
#if !defined(CONFIG_OS_BACKEND_FREERTOS)
    local_irq_enable();
#endif
    core_v1_service_init();
    core_v1_idle_loop();
}
