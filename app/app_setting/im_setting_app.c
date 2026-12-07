/**
 * @file im_setting_app.c
 * @brief Application-level start-up for the settings pages.
 */

#include "im_setting_app.h"

#include "im_config.h"

#ifdef CONFIG_APPLICATION_SERVICES_WIFI
#include "im_setting_wifi.h"
#endif
#ifdef CONFIG_APPLICATION_SERVICES_BLE
#include "im_setting_ble.h"
#endif
#ifdef CONFIG_APPLICATION_SERVICES_TIME
#include "im_setting_time.h"
#endif

void im_setting_app_init(void)
{
    /* The Wi-Fi driver registers the BLE backend, so the network layers come
     * up before the settings services. Classic Bluetooth lives in its own
     * application and brings the transport up when entered. */
#ifdef CONFIG_APPLICATION_SERVICES_WIFI
    im_setting_wifi_init();
#endif

#ifdef CONFIG_APPLICATION_SERVICES_BLE
    im_setting_ble_init();
#endif

#ifdef CONFIG_APPLICATION_SERVICES_TIME
    im_setting_time_init();
#endif

}
