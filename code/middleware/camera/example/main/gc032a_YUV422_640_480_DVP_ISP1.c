/**
 * @file gc032a_YUV422_640_480_DVP_ISP1.c
 * @brief Minimal GC032A streaming example (DVP -> CIM1 -> VIC1 -> ISP1).
 *
 * Data path:
 *
 *     GC032A --DVP YUV422--> CIM1 --> VIC1 --> ISP1 (DMSC1 bypassed)
 *            --> WDMA1 --> frame buffer
 *
 * Every frame is dropped; the example only proves the capture path is
 * producing frames. For the two ways to consume a frame (JPEGE -> USB UVC,
 * fb -> DPU display) see docs/api/g32s10/middleware/vic_mid_api.md
 * sections 12.8 / 12.9.
 *
 * index 1 is used because the G32S103 gimbal board wires its only DVP
 * socket to CIM1, and index also selects the CIM/ISP/VIC instance
 * (section 3.1).
 *
 * Build (from the SDK root):
 *
 *     tools/imde/bin/imde use-defconfig camera_example_gc032a_defconfig
 *     tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/camera/example configure
 *     tools/imde/bin/imde build
 *
 * Flash build/artifacts/spl_with_zero.bin, console at 115200. Full details in
 * vic_mid_api.md sections 9.5 (board wiring) and 12.4-12.7 (walkthrough and
 * expected log).
 */
#include <stdint.h>

#include "board_camera.h"
#include <im_camera_vic.h>
#include <im_error.h>
#include <im_log.h>
#include <sensor_gc032a.h>

/* Camera index: CIM1 -> ISP1 (section 3.1). */
#define EXAMPLE_CAMERA_INDEX      1U

/* Stop after this many frames; about 10 s at 30 fps. */
#define EXAMPLE_FRAME_COUNT       300U

/* Timeout for waiting on one frame. */
#define EXAMPLE_FRAME_TIMEOUT_MS  1000U

/* Give up after this many consecutive empty waits (section 12.7, rule 2). */
#define EXAMPLE_MAX_MISS_STREAK   10U

/* Log progress every N frames. */
#define EXAMPLE_LOG_EVERY_N       30U

int gc032a_YUV422_640_480_DVP_ISP1_run(void)
{
    camera_sensor_ops_t sensor_ops;
    camera_sensor_port_config_t sensor_port;
    camera_device_t *camera;
    camera_status_t status;
    error_code_t ret;
    uint32_t frame_count = 0U;

    /* miss_streak: consecutive empty waits, cleared as soon as a frame
     * arrives; reaching the limit means the path is down.
     * miss_total: total empty waits, only reported in the final log line. */
    uint32_t miss_streak = 0U;
    uint32_t miss_total = 0U;

    /* ---- 1. Prepare the driver ops and the board wiring (9.5, 5.1) --------
     * Both are read-only descriptions; the middleware keeps copies, so the
     * caller does not manage their lifetime. The instance index is the camera
     * index so two GC032A sensors can coexist on boards with two sockets. */
    ret = gc032a_dvp_get_sensor_ops(EXAMPLE_CAMERA_INDEX, &sensor_ops);
    if (ret != IM_OK) {
        IM_LOGE("GC032A DVP example: get sensor ops failed ret=%d", (int)ret);
        return 1;
    }

    ret = board_camera_configure(EXAMPLE_CAMERA_INDEX, &sensor_port);
    if (ret != IM_OK) {
        IM_LOGE("GC032A DVP example: board configure failed ret=%d", (int)ret);
        return 1;
    }

    /* Already registered is not an error; camera_detect() still works. */
    ret = camera_register_device(EXAMPLE_CAMERA_INDEX, &sensor_ops, &sensor_port);
    if ((ret != IM_OK) && (ret != IM_ERR_ALREADY_REGISTERED)) {
        IM_LOGE("GC032A DVP example: register failed ret=%d", (int)ret);
        return 1;
    }

    /* detect() only looks up a handle by index, it does not probe hardware,
     * so register must come first (section 5.2). */
    camera = camera_detect(EXAMPLE_CAMERA_INDEX);
    if (camera == NULL) {
        IM_LOGE("GC032A DVP example: camera %u not found",
                (unsigned int)EXAMPLE_CAMERA_INDEX);
        return 1;
    }

    /* ---- 2. Open the camera (section 5.3) ---------------------------------
     * Enables the ISP clock, powers the sensor and writes its init table,
     * configures the path and allocates the frame buffers.
     * Do NOT call camera_close() on failure: the ISP clock is shared by both
     * ISPs, and closing once also shuts down the other path. */
    ret = camera_open(camera);
    if (ret != IM_OK) {
        IM_LOGE("GC032A DVP example: camera open failed ret=%d", (int)ret);
        return 1;
    }

    /* ---- 3. Select the output format (sections 5.4, 6.2) ------------------
     * The driver defaults to NV12; ask for YUV422 so the DVP data is passed
     * through unchanged and DMSC stays bypassed. Must be called after open()
     * and before start(). */
    ret = camera_set_format(camera, CAMERA_PIXEL_FORMAT_YUV422);
    if (ret != IM_OK) {
        IM_LOGE("GC032A DVP example: set format failed ret=%d", (int)ret);
        return 1;
    }

    /* ---- 4. Read back the effective geometry (sections 4.5, 6.5) ----------
     * Packed YUV422: line = width * 2, uv offset = 0, size = line * height. */
    ret = camera_get_status(camera, &status);
    if (ret != IM_OK) {
        IM_LOGE("GC032A DVP example: get status failed ret=%d", (int)ret);
        return 1;
    }
    IM_LOGI("GC032A DVP example: status %ux%u fmt=%u line=%u uv=%u size=%u frames=%u",
            (unsigned int)status.width,
            (unsigned int)status.height,
            (unsigned int)status.pixel_format,
            (unsigned int)status.line_length,
            (unsigned int)status.uv_data_offset,
            (unsigned int)status.frame_size,
            (unsigned int)status.frame_count);

    /* ---- 5. Start streaming (section 5.5) ---------------------------------
     * Frames start landing in the frame buffers once this returns. */
    ret = camera_start(camera);
    if (ret != IM_OK) {
        IM_LOGE("GC032A DVP example: camera start failed ret=%d", (int)ret);
        return 1;
    }

    /* ---- 6. Frame loop: wait one, return one ------------------------------
     * An empty wait does not mean the path is broken; give up only after
     * consecutive misses (section 12.7, rule 2). */
    while (frame_count < EXAMPLE_FRAME_COUNT) {
        void *frame = camera_wait_frame(camera, EXAMPLE_FRAME_TIMEOUT_MS);

        if (frame == NULL) {
            miss_streak++;
            miss_total++;
            if (miss_streak >= EXAMPLE_MAX_MISS_STREAK) {
                IM_LOGE("GC032A DVP example: no frame for %u tries, giving up",
                        (unsigned int)EXAMPLE_MAX_MISS_STREAK);
                break;
            }
            continue;
        }
        miss_streak = 0U;

        /* ---------- The frame is consumed here; this example drops it ------
         *
         * `frame` holds one 640x480 packed YUV422 frame, status.frame_size
         * bytes long. The middleware has already invalidated the cache for
         * this buffer, so the CPU can read it directly (section 7.5).
         * Any processing (encoding, display) must finish before
         * camera_put_frame() (section 12.7, rule 3).
         *
         * The two downstream uses are in vic_mid_api.md sections 12.8 / 12.9,
         * together with notes such as the 3-frame pool and why a frame must
         * not be returned while the display may still be scanning it. */
        (void)camera_put_frame(camera, frame);

        frame_count++;
        if ((frame_count % EXAMPLE_LOG_EVERY_N) == 0U) {
            IM_LOGI("GC032A DVP example: frames=%u",
                    (unsigned int)frame_count);
        }
    }

    /* ---- 7. Clean up (sections 5.6, 5.7) ---------------------------------- */
    if (camera_stop(camera) != IM_OK) {
        IM_LOGE("GC032A DVP example: camera stop failed");
    }
    camera_close(camera);

    IM_LOGI("GC032A DVP example: done frames=%u timeouts=%u",
            (unsigned int)frame_count,
            (unsigned int)miss_total);
    return 0;
}
