#ifndef __DRIVER_WIFI_LOG_H__
#define __DRIVER_WIFI_LOG_H__

extern volatile int skw_wifi_log_enabled;

static inline int wifi_log_is_enabled(void)
{
    return skw_wifi_log_enabled;
}

void wifi_log_set_enable(int enable);
int wifi_log_get_enable(void);

#endif
