#include <stdint.h>
#include <stdio.h>
#include <sys/stat.h>

#include "os/os.h"
#include "tnpu_base.h"
#include "dfs.h"
#include "dfs_posix.h"
#include "board_msc.h"
#include "im_msc_device.h"

#define FACE_SAMPLE_SD_WAIT_STEP_MS 200U

#ifndef FACE_SAMPLE_RGB_INPUT_DIR
#define FACE_SAMPLE_RGB_INPUT_DIR FACE_SAMPLE_ROOT "/input/rgb"
#endif

#ifndef FACE_SAMPLE_IR_INPUT_DIR
#define FACE_SAMPLE_IR_INPUT_DIR FACE_SAMPLE_ROOT "/input/ir"
#endif

#ifndef FACE_SAMPLE_REQUIRE_IR_INPUT
#define FACE_SAMPLE_REQUIRE_IR_INPUT 1
#endif

void ivs_facerec(void);

/*
 * URANUS public static libraries still reference the legacy msleep symbol.
 * Keep that ABI dependency scoped to this sample while all sample sources use
 * the current os_msleep() API.
 */
__attribute__((weak)) void msleep(unsigned int msec)
{
    os_msleep(msec);
}

static int sample_sd_assets_ready(void)
{
    DIR *dir;
    struct stat file_stat;

    dir = opendir(FACE_SAMPLE_RGB_INPUT_DIR);
    if (dir == NULL) {
        return -1;
    }
    closedir(dir);

#if FACE_SAMPLE_REQUIRE_IR_INPUT
    dir = opendir(FACE_SAMPLE_IR_INPUT_DIR);
    if (dir == NULL) {
        return -1;
    }
    closedir(dir);
#endif

    if (stat(FACE_SAMPLE_FACE_LIB_PATH, &file_stat) != 0 ||
        !S_ISREG(file_stat.st_mode)) {
        return -1;
    }
    return 0;
}

static int sample_sd_mount(void)
{
    uint32_t waited_ms = 0U;
    int ret;

    ret = board_msc_register_devices();
    if (ret != 0) {
        printf("[face-sample] MSC device registration failed, ret=%d\n", ret);
        return -1;
    }

    ret = im_msc_device_start(FACE_SAMPLE_SD_CONTROLLER);
    if (ret != 0) {
        printf("[face-sample] MSC%u start failed, ret=%d\n",
               (unsigned int)FACE_SAMPLE_SD_CONTROLLER, ret);
        return -1;
    }

    while (sample_sd_assets_ready() != 0) {
        if (waited_ms >= FACE_SAMPLE_SD_TIMEOUT_MS) {
            printf("[face-sample] SD assets not ready under %s after %u ms\n",
                   FACE_SAMPLE_ROOT, (unsigned int)waited_ms);
            return -1;
        }
        os_msleep(FACE_SAMPLE_SD_WAIT_STEP_MS);
        waited_ms += FACE_SAMPLE_SD_WAIT_STEP_MS;
    }

    printf("[face-sample] SD assets ready under %s after %u ms\n",
           FACE_SAMPLE_ROOT, (unsigned int)waited_ms);
    return 0;
}

static void face_sample_thread(void *arg)
{
    (void)arg;
    ivs_facerec();
}

int main(void)
{
    thread_ptr_t face_thread;

    if (tnpu_init() != 0) {
        printf("[face-sample] tnpu_init failed\n");
        return -1;
    }

    if (sample_sd_mount() != 0) {
        printf("[face-sample] SD-card setup failed\n");
        return -1;
    }

    face_thread = os_thread_create("face-sample", FACE_SAMPLE_THREAD_STACK,
                                   face_sample_thread, NULL);
    if (face_thread == NULL) {
        printf("[face-sample] os_thread_create failed\n");
        return -1;
    }

    if (os_thread_join(face_thread, NULL) != 0) {
        printf("[face-sample] os_thread_join failed\n");
        return -1;
    }

    return 0;
}
