/**
 * @file sc035_RAW10_640_480_MIPI_ISP0_dmsc_Y.c
 * @brief Minimal SC035HGS streaming example (MIPI -> CIM0 -> VIC0 -> ISP0),
 *        with DMSC producing NV12.
 *
 * Data path:
 *
 *     SC035HGS --MIPI RAW10--> CIM0 (D-PHY RX -> CSI) --> VIC0 --> ISP0
 *              --> DMSC0 (RAW -> YUV420) --> WDMA0 --> NV12 frame buffer
 *
 * CIM0/CIM1 are the two camera interfaces exposed by the chip; whether each
 * is wired to MIPI or DVP is a board design decision. On this board SC035 is
 * connected to CIM0 over MIPI, and the 24 MHz MCLK also comes from CIM0
 * (mclk_index = 0). There is only one CSI instance.
 *
 * Companion of gc0308_YUV422_640_480_DVP_ISP1.c: same flow, the differences
 * are the front end (DVP/CIM1/ISP1 vs MIPI/CIM0/ISP0) and whether DMSC is in
 * the path (section 6.1).
 *
 * "dmsc_Y" in the file name: "dmsc" is what this example does -- WDMA takes
 * the DMSC output, so the frame is NV12. "Y" is how the frame can be used --
 * reading the first uv_data_offset bytes of the NV12 frame gives a grayscale
 * image. Both downstream uses are in
 * docs/sdk/api/vic/middleware.html sections 12.8 / 12.9.
 *
 * index 0 is used because this board wires its MIPI interface to CIM0, which
 * maps to ISP0; see section 3.1 for the index mapping.
 *
 * RAW10 is selected at build time by CONFIG_DEVICE_SENSOR_SC035_MIPI_RAW10;
 * camera_example_sc035_defconfig sets it and example/CMakeLists.txt asserts
 * that it is set.
 *
 * Build (from the SDK root):
 *
 *     tools/imde/bin/imde use-defconfig camera_example_sc035_defconfig
 *     tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/camera/example configure
 *     tools/imde/bin/imde build
 *
 * Flash build/artifacts/spl_with_zero.bin, console at 115200. Full details in
 * docs/sdk/api/vic/middleware.html sections 9.5 (board wiring) and
 * 12.4-12.7 (walkthrough and expected log).
 */
#include <stdint.h>

#include <bsp/board_camera.h>
#include <im_camera_vic.h>
#include <im_error.h>
#include <im_log.h>
#include <sensor_sc035_mipi.h>

/* Camera index: CIM0 -> ISP0 (section 3.1). */
#define EXAMPLE_CAMERA_INDEX      0U

/* Stop after this many frames; about 10 s at nominal 30 fps. */
#define EXAMPLE_FRAME_COUNT       300U

/* Timeout for waiting on one frame. */
#define EXAMPLE_FRAME_TIMEOUT_MS  1000U

/* Give up after this many consecutive empty waits (section 12.7, rule 2). */
#define EXAMPLE_MAX_MISS_STREAK   10U

/* Log progress every N frames. */
#define EXAMPLE_LOG_EVERY_N       30U

int sc035_RAW10_640_480_MIPI_ISP0_dmsc_Y_run(void)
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
     * caller does not manage their lifetime. */
    sc035_mipi_get_sensor_ops(&sensor_ops);

    ret = board_sc035_mipi_configure(&sensor_port);
    if (ret != IM_OK) {
        IM_LOGE("SC035 MIPI example: board configure failed ret=%d", (int)ret);
        return 1;
    }

    /* Already registered is not an error; camera_detect() still works. */
    ret = camera_register_device(EXAMPLE_CAMERA_INDEX, &sensor_ops, &sensor_port);
    if ((ret != IM_OK) && (ret != IM_ERR_ALREADY_REGISTERED)) {
        IM_LOGE("SC035 MIPI example: register failed ret=%d", (int)ret);
        return 1;
    }

    /* detect() only looks up a handle by index, it does not probe hardware,
     * so register must come first (section 5.2). */
    camera = camera_detect(EXAMPLE_CAMERA_INDEX);
    if (camera == NULL) {
        IM_LOGE("SC035 MIPI example: camera %u not found",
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
        IM_LOGE("SC035 MIPI example: camera open failed ret=%d", (int)ret);
        return 1;
    }

    /* ---- 3. Select the output format: NV12 is what puts DMSC in the path
     *         (sections 5.4, 6.2, 6.4) --------------------------------------
     * RAW input allows only RAW10 (pass-through, DMSC bypassed) or NV12
     * (DMSC does RAW -> YUV420); anything else returns IM_ERR_UNSUPPORTED.
     * Must be called after open() and before start(). */
    ret = camera_set_format(camera, CAMERA_PIXEL_FORMAT_NV12);
    if (ret != IM_OK) {
        IM_LOGE("SC035 MIPI example: set format failed ret=%d", (int)ret);
        return 1;
    }

    /* ---- 4. Read back the effective geometry (sections 4.5, 6.5) ----------
     * NV12: line = width, uv_data_offset = width * height (size of the Y
     * plane), size = width * height * 3 / 2. */
    ret = camera_get_status(camera, &status);
    if (ret != IM_OK) {
        IM_LOGE("SC035 MIPI example: get status failed ret=%d", (int)ret);
        return 1;
    }
    IM_LOGI("SC035 MIPI example: status %ux%u fmt=%u line=%u uv=%u size=%u frames=%u",
            (unsigned int)status.width,
            (unsigned int)status.height,
            (unsigned int)status.pixel_format,
            (unsigned int)status.line_length,
            (unsigned int)status.uv_data_offset,
            (unsigned int)status.frame_size,
            (unsigned int)status.frame_count);

    /* ---- 5. Start streaming (section 5.5) ---------------------------------
     * On the MIPI path, CSI and D-PHY RX are configured and the lanes are
     * settled before VIC and the sensor start. Frames start landing in the
     * frame buffers once this returns. */
    ret = camera_start(camera);
    if (ret != IM_OK) {
        IM_LOGE("SC035 MIPI example: camera start failed ret=%d", (int)ret);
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
                IM_LOGE("SC035 MIPI example: no frame for %u tries, giving up",
                        (unsigned int)EXAMPLE_MAX_MISS_STREAK);
                break;
            }
            continue;
        }
        miss_streak = 0U;

        /* ---------- The frame is consumed here; this example drops it ------
         *
         * `frame` holds one 640x480 NV12 frame, status.frame_size bytes long:
         * the first status.uv_data_offset bytes are the Y plane, followed by
         * the interleaved UV plane. The middleware has already invalidated
         * the cache for this buffer, so the CPU can read it directly
         * (section 7.5).
         *
         * "Taking Y" means using only the first uv_data_offset bytes as a
         * grayscale image; for color, use the UV plane as well. Any
         * processing must finish before camera_put_frame() (section 12.7,
         * rule 3). The two downstream uses are in
         * docs/sdk/api/vic/middleware.html sections 12.8 / 12.9. */
        (void)camera_put_frame(camera, frame);

        frame_count++;
        if ((frame_count % EXAMPLE_LOG_EVERY_N) == 0U) {
            IM_LOGI("SC035 MIPI example: frames=%u",
                    (unsigned int)frame_count);
        }
    }

    /* ---- 7. Clean up (sections 5.6, 5.7) ---------------------------------- */
    if (camera_stop(camera) != IM_OK) {
        IM_LOGE("SC035 MIPI example: camera stop failed");
    }
    camera_close(camera);

    IM_LOGI("SC035 MIPI example: done frames=%u timeouts=%u",
            (unsigned int)frame_count,
            (unsigned int)miss_total);
    return 0;
}
