/*
 * aic_wifi_api.h — AIC8800 WiFi API shim
 *
 * In the original AIC RTOS SDK, this header declared the WiFi API functions
 * and types.
 *
 * This shim simply includes the release headers so that source files using
 * #include "aic_wifi_api.h" compile correctly.
 */
#ifndef _AIC_WIFI_API_H_
#define _AIC_WIFI_API_H_

#include "wifi_api.h"
#include "wifi_def.h"

#endif /* _AIC_WIFI_API_H_ */
