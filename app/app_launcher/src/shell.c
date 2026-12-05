/**
 * @file shell.c
 * @brief Application shell hook: collect the commands of every enabled app.
 */
#include "im_config.h"

#include "im_error.h"
#include "im_shell.h"

#if defined(CONFIG_APPLICATION_MICROPYTHON)
#include "micropython_app.h"
#endif

#if defined(CONFIG_APP_FACE)
#include "face_shell.h"
#endif

/**
 * @brief Collect the shell commands of every enabled application.
 *
 * The SDK calls this hook once while the shell service starts and allows only
 * one provider per image, so the application layer owns it; a new application
 * adds its registration here instead of claiming the hook itself.
 *
 * @return IM_OK on success, otherwise the first registration error.
 */
error_code_t im_shell_custom_commands_register(void)
{
    error_code_t ret = IM_OK;

#if defined(CONFIG_APPLICATION_MICROPYTHON)
    ret = micropython_shell_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_APP_FACE)
    ret = im_face_shell_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

    return ret;
}
