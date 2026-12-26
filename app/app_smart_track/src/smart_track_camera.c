/**
 * @file smart_track_camera.c
 * @brief Bind the product's DVP camera to the BSP camera port.
 */
#include "smart_track_camera.h"

#include <stddef.h>
#include <stdint.h>

#include "im_config.h"
#include "im_log.h"
#include "im_camera_sensor.h"
#include "im_camera_vic.h"
#include "board_camera.h"

error_code_t smart_track_camera_register(void)
{
    const uint32_t camera_index = BOARD_CAMERA_INDEX_CIM1;
    camera_sensor_ops_t sensor_ops;
    camera_sensor_port_config_t port_config;
    error_code_t ret;

    if (camera_detect(camera_index) != NULL) {
        return IM_OK;
    }

    ret = board_camera_get_sensor_ops(camera_index, &sensor_ops);
    if (ret != IM_OK) {
        IM_LOGE("smart_track: camera %u sensor ops failed ret=%d",
                (unsigned)camera_index, (int)ret);
        return ret;
    }

    ret = board_camera_configure(camera_index, &port_config);
    if (ret != IM_OK) {
        IM_LOGE("smart_track: camera %u port setup failed ret=%d",
                (unsigned)camera_index, (int)ret);
        return ret;
    }

    ret = camera_register_device(camera_index, &sensor_ops, &port_config);
    if ((ret != IM_OK) && (ret != IM_ERR_ALREADY_REGISTERED)) {
        IM_LOGE("smart_track: camera %u registration failed ret=%d",
                (unsigned)camera_index, (int)ret);
        return ret;
    }

    return IM_OK;
}
