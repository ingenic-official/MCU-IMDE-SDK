#include "im_config.h"
#include "im_shell.h"
#include "im_vf_config.h"
#include "im_vf_debug.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

static int im_vf_shell_parse_camera_id(const char *text, uint8_t *camera_id)
{
    char *end;
    long value;

    if (text == NULL || camera_id == NULL || text[0] == '\0') {
        return IM_VF_ERR_INVALID_ARG;
    }

    errno = 0;
    value = strtol(text, &end, 10);
    if (errno == ERANGE || end == text || *end != '\0' || value < 0 ||
        value >= IM_VF_CFG_MAX_CAMERAS) {
        return IM_VF_ERR_INVALID_ARG;
    }

    *camera_id = (uint8_t)value;
    return IM_VF_OK;
}

static int im_vf_shell_parse_stage(const char *text,
                                 im_vf_frame_type_t *frame_type)
{
    if (text == NULL || frame_type == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    if (strcmp(text, "raw") == 0) {
        *frame_type = IM_VF_FRAME_CAM_RAW;
    } else if (strcmp(text, "i2d") == 0) {
        *frame_type = IM_VF_FRAME_I2D;
    } else if (strcmp(text, "scaled") == 0) {
        *frame_type = IM_VF_FRAME_SCALED;
    } else if (strcmp(text, "display") == 0) {
        *frame_type = IM_VF_FRAME_DISPLAY;
    } else {
        return IM_VF_ERR_INVALID_ARG;
    }

    return IM_VF_OK;
}

static void im_vf_shell_snap_usage(const char *command)
{
    im_shell_printf("Usage: %s <camera_id> <raw|i2d|scaled|display> "
                    "[directory]\r\n",
                    command != NULL ? command : "imvf_snap");
}

static int im_vf_shell_snap_handler(int argc, char *argv[], void *user_ctx)
{
    uint8_t camera_id;
    im_vf_frame_type_t frame_type;
    int ret;

    (void)user_ctx;

    if (argc < 3 || argc > 4) {
        im_vf_shell_snap_usage(argc > 0 ? argv[0] : "imvf_snap");
        return IM_VF_ERR_INVALID_ARG;
    }

    ret = im_vf_shell_parse_camera_id(argv[1], &camera_id);
    if (ret != IM_VF_OK) {
        im_shell_printf("imvf_snap: invalid camera_id '%s' (max=%u)\r\n",
                        argv[1], (unsigned int)(IM_VF_CFG_MAX_CAMERAS - 1U));
        im_vf_shell_snap_usage(argv[0]);
        return ret;
    }

    ret = im_vf_shell_parse_stage(argv[2], &frame_type);
    if (ret != IM_VF_OK) {
        im_shell_printf("imvf_snap: invalid stage '%s'\r\n", argv[2]);
        im_vf_shell_snap_usage(argv[0]);
        return ret;
    }

    if (argc == 4) {
        ret = im_vf_debug_set_path(argv[3]);
        if (ret != IM_VF_OK) {
            im_shell_printf("imvf_snap: set directory '%s' failed ret=%d\r\n",
                            argv[3], ret);
            return ret;
        }
    }

    ret = im_vf_debug_capture_once(camera_id, frame_type);
    if (ret != IM_VF_OK) {
        im_shell_printf("imvf_snap: request failed ret=%d\r\n", ret);
        return ret;
    }

    im_shell_printf("imvf_snap: pending cam=%u stage=%s; waiting for a running "
                    "im_vf graph frame\r\n",
                    (unsigned int)camera_id, im_vf_frame_type_name(frame_type));
    return IM_VF_OK;
}

static const im_shell_command_t s_imvf_snap_command = {
    .name = "imvf_snap",
    .usage = "imvf_snap <camera_id> <raw|i2d|scaled|display> [directory]",
    .help = "capture one im_vf frame to SD card",
    .handler = im_vf_shell_snap_handler,
    .user_ctx = NULL,
};

/* Called by the shared shell extension hook before the shell starts. */
error_code_t im_vf_shell_register(void)
{
    return im_shell_register_command(&s_imvf_snap_command);
}
