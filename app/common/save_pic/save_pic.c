/**
 * save_pic.c - common raw frame save module
 */
#include <stdio.h>
#include <dfs_posix.h>
#include "im_time.h"
#include "im_log.h"
#include "save_pic.h"

#define SAVE_PIC_DIR "/mscblk1p0"  /* SD card mount point */

/**
 * Save one raw frame to a .raw file on the SD card.
 */
void im_save_pic_save_raw(const char *name, const void *data, size_t size, int w, int h)
{
    uint32_t timestamp;
    char file_path[128];
    int fd;
    int write_len;
    int close_ret;

    if (name == NULL || data == NULL || size == 0U || w <= 0 || h <= 0) {
        IM_LOGE("[SAVE] invalid frame: name=%s data=%p size=%zu w=%d h=%d\n",
                     name != NULL ? name : "NULL",
                     data,
                     size,
                     w,
                     h);
        return;
    }

    if (access(SAVE_PIC_DIR, F_OK) != 0) {
        IM_LOGE("[SAVE] %s failed: SD card not mounted\n", name);
        return;
    }

    timestamp = sys_time_get_us() / 1000;
    snprintf(file_path, sizeof(file_path), "%s/%s_W%d_H%d_S%zu_%lu.raw",
             SAVE_PIC_DIR, name, w, h, size, (unsigned long)timestamp);

    fd = open(file_path, O_CREAT | O_RDWR | O_TRUNC, 0);
    if (fd < 0) {
        IM_LOGE("[SAVE] %s failed: open %s fail\n", name, file_path);
        return;
    }

    write_len = write(fd, data, size);
    if (write_len < 0 || (size_t)write_len != size) {
        IM_LOGE("[SAVE] %s failed: write %s ret=%d expect=%zu\n",
                     name,
                     file_path,
                     write_len,
                     size);
        close(fd);
        return;
    }

    close_ret = close(fd);
    if (close_ret != 0) {
        IM_LOGE("[SAVE] %s failed: close %s ret=%d\n",
                     name,
                     file_path,
                     close_ret);
        return;
    }

    IM_LOGI("[SAVE] %s saved: %s (W=%d,H=%d,size=%zu)\n",
                name, file_path, w, h, size);
}
