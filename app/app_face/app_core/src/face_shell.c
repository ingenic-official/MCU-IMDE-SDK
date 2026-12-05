/**
 * @file face_shell.c
 * @brief Face app shell commands: frame capture arming.
 */
#include "face_shell.h"

#include "im_shell.h"
#include "face_data.h"
#include "face_ir_data.h"

/** Arm capture of the next face RGB frame and report the command result. */
static int face_shell_save_rgb_pic(int argc, char *argv[], void *user_ctx)
{
    (void)argc;
    (void)argv;
    (void)user_ctx;

    im_face_set_save_pic();
    im_shell_printf("Enable capture: face_rgb SDK input\r\n");

    return 0;
}

/** Arm capture of the next face IR frame and report the command result. */
static int face_shell_save_ir_pic(int argc, char *argv[], void *user_ctx)
{
    (void)argc;
    (void)argv;
    (void)user_ctx;

    im_face_ir_set_save_pic();
    im_shell_printf("Enable capture: face_ir SDK input\r\n");

    return 0;
}

static const im_shell_command_t s_face_shell_commands[] = {
    {
        .name = "save_face_rgb_pic",
        .usage = "save_face_rgb_pic",
        .help = "save next face_rgb SDK input frame",
        .handler = face_shell_save_rgb_pic,
        .user_ctx = NULL,
    },
    {
        .name = "save_face_ir_pic",
        .usage = "save_face_ir_pic",
        .help = "save next face_ir SDK input frame",
        .handler = face_shell_save_ir_pic,
        .user_ctx = NULL,
    },
};

error_code_t im_face_shell_register(void)
{
    error_code_t ret;
    size_t index;

    for (index = 0U; index < (sizeof(s_face_shell_commands) / sizeof(s_face_shell_commands[0]));
         index++) {
        ret = im_shell_register_command(&s_face_shell_commands[index]);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}
