/**
 * @file face_shell.h
 * @brief Shell commands owned by the face app.
 */
#ifndef FACE_SHELL_H
#define FACE_SHELL_H

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Register the face app shell commands.
 *
 * The application shell hook owns command registration; this entry only adds
 * the face commands, so other apps can be registered the same way.
 *
 * @return IM_OK on success, otherwise the first registration error.
 * @note Call once while the shell service starts, before commands are executed.
 */
error_code_t im_face_shell_register(void);

#ifdef __cplusplus
}
#endif

#endif /* FACE_SHELL_H */
