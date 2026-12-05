#include "im_vf_internal.h"

#include <dfs_posix.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>

typedef struct {
    struct mutex lock;
    bool lock_inited;
    bool pending;
    uint8_t camera_id;
    im_vf_frame_type_t frame_type;
    char path[96];
} im_vf_debug_state_t;

static im_vf_debug_state_t g_debug;

static void im_vf_debug_lock_once(void)
{
    if (!g_debug.lock_inited) {
        os_mutex_init(&g_debug.lock);
        strncpy(g_debug.path, IM_VF_CFG_DEBUG_PATH, sizeof(g_debug.path) - 1);
        g_debug.lock_inited = true;
    }
}

int im_vf_debug_capture_once(uint8_t camera_id, im_vf_frame_type_t frame_type)
{
    if (camera_id >= IM_VF_CFG_MAX_CAMERAS) {
        return IM_VF_ERR_INVALID_ARG;
    }

    im_vf_debug_lock_once();
    os_mutex_lock(&g_debug.lock);
    g_debug.camera_id = camera_id;
    g_debug.frame_type = frame_type;
    g_debug.pending = true;
    os_mutex_unlock(&g_debug.lock);

    return IM_VF_OK;
}

int im_vf_debug_set_path(const char *path)
{
    if (path == NULL || path[0] == '\0') {
        return IM_VF_ERR_INVALID_ARG;
    }

    im_vf_debug_lock_once();
    os_mutex_lock(&g_debug.lock);
    memset(g_debug.path, 0, sizeof(g_debug.path));
    strncpy(g_debug.path, path, sizeof(g_debug.path) - 1);
    os_mutex_unlock(&g_debug.lock);

    return IM_VF_OK;
}

bool im_vf_debug_should_capture(uint8_t camera_id, im_vf_frame_type_t type)
{
    bool match;

    im_vf_debug_lock_once();
    os_mutex_lock(&g_debug.lock);
    match = g_debug.pending &&
            g_debug.camera_id == camera_id &&
            g_debug.frame_type == type;
    if (match) {
        g_debug.pending = false;
    }
    os_mutex_unlock(&g_debug.lock);

    return match;
}

int im_vf_debug_save_frame(const im_vf_frame_t *frame, const char *stage)
{
    char filename[160];
    char path[96];
    uint32_t bytes;
    int fd;
    int written;

    if (frame == NULL || frame->image.vaddr[0] == NULL || stage == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    im_vf_debug_lock_once();
    os_mutex_lock(&g_debug.lock);
    strncpy(path, g_debug.path, sizeof(path) - 1);
    path[sizeof(path) - 1] = '\0';
    os_mutex_unlock(&g_debug.lock);

    bytes = frame->image.data_size;
    if (bytes == 0) {
        bytes = im_vf_img_calc_size(frame->image.format, frame->image.width, frame->image.height,
                                      frame->image.stride[0]);
    }
    if (bytes == 0) {
        return IM_VF_ERR_INVALID_ARG;
    }

    snprintf(filename, sizeof(filename),
             "%s/imvf_cam%u_%s_f%u_%ux%u_%s.raw",
             path, (unsigned int)frame->camera_id, stage,
             (unsigned int)frame->image.frame_id, (unsigned int)frame->image.width,
             (unsigned int)frame->image.height, im_vf_format_name(frame->image.format));

    fd = open(filename, O_CREAT | O_WRONLY | O_TRUNC, 0666);
    if (fd < 0) {
        IM_LOGE("im_vf debug: open failed path=%s errno=%d", filename, errno);
        return IM_VF_ERR_DRIVER;
    }

    written = write(fd, frame->image.vaddr[0], bytes);
    if (written != (int)bytes) {
        IM_LOGE("im_vf debug: write failed path=%s expected=%u written=%d errno=%d",
                filename, (unsigned)bytes, written, written < 0 ? errno : 0);
    }
    int ret = close(fd);
    if (ret != 0) {
        IM_LOGE("im_vf debug: close failed path=%s errno=%d", filename, errno);
    }

    return written == (int)bytes ? IM_VF_OK : IM_VF_ERR_DRIVER;
}
