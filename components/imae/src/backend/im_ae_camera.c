/*
 * AE camera backend.
 *
 * See im_ae_camera.h for the contract. The hardware path owns an AE middleware unit, which
 * holds the sensor callbacks and applies the result for it; the software path has no such
 * unit and drives the sensor callbacks of its own device directly. Both paths end in the same
 * set_exposure / set_gain pair.
 *
 * Dependency layer: common service (module-internal). Reaches the middleware layer through
 * im_camera_ae.h and im_camera_device.h; those includes must stay confined to the backend.
 * Threading: not thread-safe. Callers must serialize calls per AE context.
 * Modification notes: the controller index of each path is fixed in this file and nowhere
 * else. The unit is created here and never elsewhere: im_camera_ae_init() accepts one
 * instance and rejects a second with IM_ERR_BUSY.
 */
#include "im_camera_ae.h"
#include "im_camera_device.h"

#include <stddef.h>
#include <string.h>

#include "im_log.h"

#include "backend/im_ae_camera.h"

/* The hardware path meters with the AE unit fed by controller 0; the software path drives
 * the sensor of controller 1. The two paths never fight over the same exposure registers. */
#define IM_AE_HW_CAMERA_INDEX 0
#define IM_AE_SOFT_CAMERA_INDEX 1

/* AE middleware unit of the hardware path, created on the first use. */
static struct im_camera_ae *s_ae_unit;

/* Resolve the camera device one AE path runs on. */
static camera_device_t *im_ae_camera_of_path(im_ae_path_t path)
{
    return camera_detect((path == IM_AE_PATH_HW) ? IM_AE_HW_CAMERA_INDEX :
                                                    IM_AE_SOFT_CAMERA_INDEX);
}

bool im_ae_camera_raw_size(im_ae_path_t path, unsigned int *width, unsigned int *height)
{
    camera_device_t *device;
    camera_status_t status;
    error_code_t ret;

    if (width == NULL || height == NULL) {
        return false;
    }

    device = im_ae_camera_of_path(path);
    if (device == NULL) {
        return false;
    }

    /* The status carries the geometry the device was configured with, which is the sensor
     * frame the metering-window registers address. */
    ret = camera_get_status(device, &status);
    if (ret != IM_OK || status.width == 0U || status.height == 0U) {
        return false;
    }

    *width = status.width;
    *height = status.height;
    return true;
}

bool im_ae_camera_frame_rate(im_ae_path_t path, unsigned int *fps)
{
    camera_device_t *device;
    uint32_t live = 0U;
    error_code_t ret;

    if (fps == NULL) {
        return false;
    }

    device = im_ae_camera_of_path(path);
    if (device == NULL) {
        return false;
    }

    /* The device reports the rate it is running at. This SDK exposes no nominal rate of its
     * own, so a device that does not implement the query has no frame rate to offer. */
    ret = camera_get_fps(device, &live);
    if (ret != IM_OK || live == 0U || live > IM_AE_FRAME_RATE_MAX) {
        return false;
    }

    *fps = (unsigned int)live;
    return true;
}

struct im_camera_ae *im_ae_camera_ae_unit(void)
{
    camera_device_t *device;
    im_camera_ae_config_t config;
    error_code_t ret;

    if (s_ae_unit != NULL) {
        return s_ae_unit;
    }

    device = im_ae_camera_of_path(IM_AE_PATH_HW);
    if (device == NULL) {
        return NULL;
    }

    /* The unit applies every result through the callbacks of the hardware path's device,
     * so they are captured here and never replaced. */
    im_camera_ae_config_struct_init(&config);
    config.instance = IM_CAMERA_AE_INSTANCE_0;
    config.sensor = device->sensor;

    ret = im_camera_ae_init(&s_ae_unit, &config);
    if (ret != IM_OK) {
        IM_LOGE("[IM_AE] ae unit init failed ret:%d", (int)ret);
        s_ae_unit = NULL;
        return NULL;
    }

    return s_ae_unit;
}

static camera_device_t *im_ae_camera_resolve(im_ae_path_t path, void *handle)
{
    if (handle != NULL) {
        return (camera_device_t *)handle;
    }

    return im_ae_camera_of_path(path);
}

/*
 * Hardware path: hand the triple to the middleware unit. It delivers the exposure and the
 * analog gain; digital gain has no callback in this SDK, so this backend does not apply it.
 */
static int im_ae_camera_apply_hw(const unsigned int result[IM_AE_RESULT_SIZE])
{
    struct im_camera_ae *unit = im_ae_camera_ae_unit();

    if (unit == NULL) {
        IM_LOGW("[IM_AE] camera: ae unit not up, exposure not applied");
        return -1;
    }

    /* The middleware has no "unsettled" gate of its own, so the stable flag is checked here:
     * without it the sensor would be reprogrammed on frames the algorithm never decided. */
    if (result[3] != 0U) {
        return 0;
    }

    return (int)im_camera_ae_apply_result(unit, result);
}

/* Software path: no AE unit exists for the software controller, so the device callbacks are
 * called directly. force bypasses the stable-flag check, which a fixed exposure needs. */
static int im_ae_camera_apply_sw(camera_device_t *device,
                                 const unsigned int result[IM_AE_RESULT_SIZE], bool force)
{
    error_code_t ret;

    if (!force && result[3] != 0U) {
        return 0;
    }

    if (device->sensor.set_exposure != NULL) {
        ret = device->sensor.set_exposure(device->sensor.user_ctx, result[0]);
        if (ret != IM_OK) {
            return (int)ret;
        }
    }

    if (device->sensor.set_gain != NULL) {
        ret = device->sensor.set_gain(device->sensor.user_ctx, result[1]);
        if (ret != IM_OK) {
            return (int)ret;
        }
    }

    return 0;
}

int im_ae_camera_apply(im_ae_path_t path, void *handle,
                       const unsigned int result[IM_AE_RESULT_SIZE])
{
    camera_device_t *device;

    if (result == NULL) {
        return -1;
    }

    if (path == IM_AE_PATH_HW) {
        return im_ae_camera_apply_hw(result);
    }

    device = im_ae_camera_resolve(path, handle);
    if (device == NULL) {
        IM_LOGW("[IM_AE] camera: device not found, path=%d exposure not applied", (int)path);
        return -1;
    }

    return im_ae_camera_apply_sw(device, result, false);
}

int im_ae_camera_set_exposure(im_ae_path_t path, void *handle,
                              const unsigned int reg[IM_AE_RESULT_SIZE])
{
    unsigned int forced[IM_AE_RESULT_SIZE];
    camera_device_t *device;

    if (reg == NULL) {
        return -1;
    }

    memcpy(forced, reg, sizeof(forced));
    /* A fixed exposure has to land regardless of what the algorithm reported, so the
     * stable flag is cleared here rather than at every caller. */
    forced[3] = 0U;

    if (path == IM_AE_PATH_HW) {
        return im_ae_camera_apply_hw(forced);
    }

    device = im_ae_camera_resolve(path, handle);
    if (device == NULL) {
        return -1;
    }

    return im_ae_camera_apply_sw(device, forced, true);
}

int im_ae_camera_write_exposure(void *handle, const unsigned int reg[IM_AE_RESULT_SIZE])
{
    unsigned int forced[IM_AE_RESULT_SIZE];

    if (handle == NULL || reg == NULL) {
        return -1;
    }

    memcpy(forced, reg, sizeof(forced));
    /* A fixed exposure has to land regardless of what the algorithm reported, so the
     * stable flag is cleared here rather than at every caller. */
    forced[3] = 0U;

    return im_ae_camera_apply_sw((camera_device_t *)handle, forced, true);
}

int im_ae_camera_set_roi(void *handle, bool enable, int x1, int y1, int x2, int y2)
{
    struct im_camera_ae *unit;
    error_code_t ret;

    /* The window lives in the AE unit, not in the device handle, but the contract still
     * rejects a call that has no bound context. */
    if (handle == NULL) {
        return -1;
    }

    unit = im_ae_camera_ae_unit();
    if (unit == NULL) {
        return -1;
    }

    /* The middleware takes the horizontal pair before the vertical pair, while this
     * interface keeps the rectangle corners in the order the callers use. */
    ret = im_camera_ae_set_spec_area(unit, enable, (uint32_t)x1, (uint32_t)x2, (uint32_t)y1,
                                     (uint32_t)y2);
    if (ret != IM_OK) {
        IM_LOGE("[IM_AE] set roi failed ret:%d roi:%u(%d,%d)-(%d,%d)", (int)ret, enable ? 1U : 0U, x1, y1, x2, y2);
    }

    return (int)ret;
}
