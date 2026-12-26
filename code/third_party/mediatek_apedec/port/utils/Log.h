/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MEDIATEK_APEDEC_PORT_UTILS_LOG_H
#define MEDIATEK_APEDEC_PORT_UTILS_LOG_H

#include "im_log.h"

#include <string.h>

/* The upstream decoder uses ALOGE for these normal silence paths. */
static inline bool mediatek_apedec_is_silence_log(const char *format)
{
    return strcmp(format, "pure silence mono\n") == 0 ||
           strcmp(format, "pure silence stereo\n") == 0;
}

#define ALOGE(format, ...)                                   \
    do {                                                     \
        if (!mediatek_apedec_is_silence_log(format)) {       \
            IM_LOGE(format, ##__VA_ARGS__);                  \
        }                                                    \
    } while (0)
#define ALOGD(...) ((void)0)
#define ALOGV(...) ((void)0)

#endif /* MEDIATEK_APEDEC_PORT_UTILS_LOG_H */
