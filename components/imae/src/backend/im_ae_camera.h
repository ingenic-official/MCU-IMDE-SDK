/*
 * AE camera backend: everything AE writes into the camera.
 *
 * One of the two backend roles. It owns the exposure actuator (program an exposure triple
 * into the sensor), the metering-window registers of the ISP, and the camera device lookup
 * both AE paths need. The statistics side lives in im_ae_hw_stat.h; the split follows the two
 * halves the camera middleware has to provide, and these files are the only places that
 * include the IM camera headers.
 *
 * Dependency layer: common service (module-internal). The implementation reaches the camera
 * middleware through im_camera_ae.h and im_camera_device.h; those includes must stay
 * confined to the backend files.
 * Threading: not thread-safe. Callers must serialize calls per AE context.
 * Modification notes: the controller index behind each path is fixed in the implementation
 * file and nowhere else.
 */
#ifndef IM_AE_CAMERA_H
#define IM_AE_CAMERA_H

#include <stdbool.h>

#include "im_ae_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct im_camera_ae;

/* Highest frame rate the deflicker thresholds accept. A sensor reporting above it means the
 * query returned something other than a frame rate, which is rejected rather than used. */
#define IM_AE_FRAME_RATE_MAX 240U

/**
 * @brief Read the raw frame geometry of one AE path
 * @param path AE path of the instance
 * @param width Receives the raw frame width in pixels
 * @param height Receives the raw frame height in pixels
 * @return true when the geometry was read, false while that controller is not configured.
 * @note The geometry is the sensor frame as the camera delivers it, which is the coordinate
 *       system of the metering-window registers; a caller mapping a rotated frame to that
 *       window needs it to swap the axes.
 * @note The width and height are written only on success, so the caller keeps its own values
 *       when the controller is not up yet.
 */
bool im_ae_camera_raw_size(im_ae_path_t path, unsigned int *width, unsigned int *height);

/**
 * @brief Read the frame rate one AE path is running at
 * @param path AE path of the instance
 * @param fps Receives the frame rate in frames per second
 * @return true when a plausible rate was read, false while that controller is not configured.
 * @note The rate is read from the camera device, which reports what the detector is actually
 *       running at; this SDK exposes no nominal rate of its own, so a device without the
 *       query has no rate to offer. A value outside 1..IM_AE_FRAME_RATE_MAX is rejected
 *       rather than passed on, because the deflicker thresholds derived from it would be
 *       meaningless.
 * @note The value is written only on success, so the caller keeps what it had otherwise.
 */
bool im_ae_camera_frame_rate(im_ae_path_t path, unsigned int *fps);

/**
 * @brief Resolve the AE middleware unit the hardware path is bound to
 * @return Unit handle, or NULL while the hardware path's camera is not up.
 * @note The unit is created on the first call and owned by the camera backend, so the
 *       statistics backend reads it through this accessor instead of initialising its own.
 */
struct im_camera_ae *im_ae_camera_ae_unit(void);

/**
 * @brief Program one exposure triple into the sensor
 * @param path AE path of the instance, which selects the controller when handle is NULL
 * @param handle Camera handle of the context; NULL falls back to the path's controller
 * @param result IM_AE_RESULT_SIZE entries: exp_t, ag, dg, stable flag
 * @return 0 on success, a negative value or the driver status on failure.
 * @note result[3] is the algorithm's stable flag and is passed through unchanged: the
 *       driver skips the register write while it is non-zero, and the software path has
 *       always relied on that skip. A caller that must write regardless supplies 0, which
 *       is what the power-on table carries. The array is copied, so the caller keeps its
 *       own storage.
 * @note A driver failure is returned to the caller and not logged here: the caller knows
 *       the inputs the write was computed from and logs them together with the status.
 */
int im_ae_camera_apply(im_ae_path_t path, void *handle,
                       const unsigned int result[IM_AE_RESULT_SIZE]);

/**
 * @brief Program a fixed exposure triple into the sensor, bypassing the AE algorithm
 * @param path AE path of the instance, which selects the controller when handle is NULL
 * @param handle Camera handle of the context; NULL falls back to the path's controller
 * @param reg IM_AE_RESULT_SIZE entries: exp_t, ag, dg, stable flag
 * @return 0 on success, a negative value or the driver status on failure.
 * @note The stable flag is forced to 0 regardless of what reg carries: the driver silently
 *       skips the register write while it is non-zero, and a fixed exposure must land.
 *       The array is copied, so the caller keeps its own storage.
 * @note A driver failure is returned to the caller and not logged here: the caller knows
 *       which instance and which triple were being written.
 */
int im_ae_camera_set_exposure(im_ae_path_t path, void *handle,
                              const unsigned int reg[IM_AE_RESULT_SIZE]);

/**
 * @brief Program a fixed exposure triple into the sensor of one bound context
 * @param handle Camera handle of the context; NULL is rejected
 * @param reg IM_AE_RESULT_SIZE entries: exp_t, ag, dg, stable flag
 * @return 0 on success, a negative value when handle or reg is NULL, the driver status on
 *         failure.
 * @note The software path is addressed through the handle alone, so a caller that already
 *       holds one needs no path: this is the form the power-on write uses, where the
 *       context has been initialized but no frame has run yet.
 * @note The stable flag is forced to 0 regardless of what reg carries, for the reason
 *       documented on im_ae_camera_set_exposure().
 */
int im_ae_camera_write_exposure(void *handle, const unsigned int reg[IM_AE_RESULT_SIZE]);

/**
 * @brief Select or clear the metering window of the ISP
 * @param handle Camera handle of the context; NULL is rejected
 * @param enable True to select the window, false to clear it
 * @param x1 Left edge in raw sensor coordinates
 * @param y1 Top edge in raw sensor coordinates
 * @param x2 Right edge in raw sensor coordinates
 * @param y2 Bottom edge in raw sensor coordinates
 * @return 0 on success and a non-zero driver status on failure.
 * @note Geometry is passed through unchanged; validating and mapping it is the caller's
 *       job. Coordinates are not read when enable is false.
 */
int im_ae_camera_set_roi(void *handle, bool enable, int x1, int y1, int x2, int y2);

#ifdef __cplusplus
}
#endif

#endif /* IM_AE_CAMERA_H */
