/**
 * @file lv_port_lvgl_mutex.c
 * @brief LVGL-wide mutex shared by the 8.x and 9.x ports.
 */
#include <stdbool.h>

#include <os/os.h>

#include "lv_port_lvgl_mutex.h"

static struct mutex s_lvgl_mutex;
static bool s_ready = false;

void lv_port_lvgl_mutex_init(void)
{
    if (s_ready) {
        return;
    }

    os_mutex_init(&s_lvgl_mutex);
    s_ready = true;
}

void lv_port_lvgl_mutex_lock(void)
{
    if (s_ready) {
        os_mutex_lock(&s_lvgl_mutex);
    }
}

void lv_port_lvgl_mutex_unlock(void)
{
    if (s_ready) {
        os_mutex_unlock(&s_lvgl_mutex);
    }
}

int lv_port_lvgl_mutex_lock_until(uint64_t deadline_us)
{
    if (!s_ready || lv_port_lvgl_mutex_is_owner()) {
        return -1;
    }

    return os_mutex_lock_until(&s_lvgl_mutex, deadline_us);
}

bool lv_port_lvgl_mutex_is_owner(void)
{
    /* The OS backend maintains these fields; this is not an ownership fence. */
    return s_ready && s_lvgl_mutex.count &&
        s_lvgl_mutex.thread == os_thread_get_current();
}
