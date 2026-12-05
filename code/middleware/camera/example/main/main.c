/**
 * @file main.c
 * @brief Firmware entry for the camera streaming examples: runs the one
 *        example selected by the defconfig.
 *
 * This directory holds two side-by-side examples. They are identical
 * section by section; only "which front end" and "whether DMSC is in the
 * path" differ:
 *
 *     gc0308_YUV422_640_480_DVP_ISP1.c        DVP  / CIM1 / ISP1, DMSC bypassed
 *     sc035_RAW10_640_480_MIPI_ISP0_dmsc_Y.c  MIPI / CIM0 / ISP0, DMSC -> NV12
 *
 * Only one of them is built and run at a time, chosen by the defconfig
 * (camera_example_gc0308_defconfig = GC0308, camera_example_sc035_defconfig
 * = SC035); main/CMakeLists.txt picks the source file using the same config
 * symbol. This file only follows that choice and does not change the
 * behavior of either example.
 *
 * Each example prefixes its own log lines (`GC0308 DVP example: ` /
 * `SC035 MIPI example: `), including the exit line, so the start/exit pair
 * has the same shape for both.
 */

#include <im_config.h>

#include <im_log.h>

/* The only exported symbol of each example; neither has a header, so they
 * are declared here. */
#if defined(CONFIG_DEVICE_SENSOR_SC035_MIPI)
int sc035_RAW10_640_480_MIPI_ISP0_dmsc_Y_run(void);
#else
int gc0308_YUV422_640_480_DVP_ISP1_run(void);
#endif

int main(void)
{
    int ret;

    IM_LOGI("-------------start------------------");

#if defined(CONFIG_DEVICE_SENSOR_SC035_MIPI)
    ret = sc035_RAW10_640_480_MIPI_ISP0_dmsc_Y_run();
    IM_LOGI("SC035 MIPI example: "
            "-------------exit------------------- ret=%d", (int)ret);
#else
    ret = gc0308_YUV422_640_480_DVP_ISP1_run();
    IM_LOGI("GC0308 DVP example: "
            "-------------exit------------------- ret=%d", (int)ret);
#endif
    return ret;
}
