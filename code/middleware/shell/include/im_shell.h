/**
 * @file im_shell.h
 * @brief Middleware shell interfaces.
 */
#ifndef IM_SHELL_H
#define IM_SHELL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Shell byte-stream IO adapter.
 */
typedef struct {
    /** Read one byte from the shell input stream. */
    error_code_t (*read_byte)(uint8_t *data_out, void *user_ctx);
    /** Write bytes to the shell output stream. */
    error_code_t (*write)(const uint8_t *data, size_t data_len, void *user_ctx);
    /** User context passed to read_byte and write. */
    void *user_ctx;
} im_shell_io_t;

/**
 * @brief Shell configuration object.
 */
typedef struct {
    /** Optional IO adapter. NULL selects the default console adapter when enabled. */
    const im_shell_io_t *io;
    /** Optional prompt string. NULL selects the default prompt. */
    const char *prompt;
    /** Idle delay in milliseconds used by the shell task when no byte is ready. */
    uint32_t idle_delay_ms;
} im_shell_config_t;

/**
 * @brief Shell command callback.
 * @param argc Argument count, including argv[0] as the command name.
 * @param argv Argument vector. Entries are valid only during the callback.
 * @param user_ctx User context from the command descriptor.
 * @return 0 on success, otherwise command-specific error value.
 * @note The callback runs in shell task context when task mode is enabled, or
 *       in the caller context of im_shell_poll()/im_shell_process_byte().
 */
typedef int (*im_shell_command_func_t)(int argc, char *argv[], void *user_ctx);

/**
 * @brief Shell command descriptor.
 */
typedef struct {
    /** Command name. The string storage must remain valid after registration. */
    const char *name;
    /** Short usage string. It may be NULL and must remain valid when non-NULL. */
    const char *usage;
    /** Help text. It may be NULL and must remain valid when non-NULL. */
    const char *help;
    /** Command handler. */
    im_shell_command_func_t handler;
    /** User context passed to the handler. */
    void *user_ctx;
} im_shell_command_t;

/**
 * @brief Cooperative foreground operation callbacks.
 *
 * A foreground operation occupies the shell UI while it is active. The shell
 * invokes poll from its own loop and invokes cancel once after Ctrl+C. The
 * operation must release its resources and call im_shell_foreground_finish()
 * when it has completed or accepted cancellation.
 */
typedef void (*im_shell_foreground_poll_func_t)(void *user_ctx);
typedef void (*im_shell_foreground_cancel_func_t)(void *user_ctx);

typedef struct {
    /** Optional periodic callback, invoked from the shell loop. */
    im_shell_foreground_poll_func_t poll;
    /** Optional cancellation callback, invoked from the shell context. */
    im_shell_foreground_cancel_func_t cancel;
    /** Context passed to both callbacks. */
    void *user_ctx;
} im_shell_foreground_op_t;

/**
 * @brief Background operation cancellation callback.
 *
 * A background operation does not own the shell input line. It may continue
 * while the user enters and executes other commands. Ctrl+C requests its
 * cancellation through this callback.
 */
typedef void (*im_shell_background_cancel_func_t)(void *user_ctx);

typedef struct {
    /** Optional cancellation callback. */
    im_shell_background_cancel_func_t cancel;
    /** Context passed to the cancellation callback. */
    void *user_ctx;
} im_shell_background_op_t;

/**
 * @brief Initialize the shell singleton.
 * @param config Optional configuration object. NULL selects defaults.
 * @return IM_OK on success, otherwise an error code.
 * @note The default IO uses driver_console when CONFIG_MIDDLEWARE_SHELL_CONSOLE_IO
 *       is enabled. The configured IO callbacks must remain valid until deinit.
 */
error_code_t im_shell_init(const im_shell_config_t *config);

/**
 * @brief Start the shell service.
 * @return IM_OK on success, otherwise an error code.
 * @note With CONFIG_MIDDLEWARE_SHELL_TASK enabled this creates a shell thread.
 *       Otherwise it only prints the prompt and the caller must use im_shell_poll().
 */
error_code_t im_shell_start(void);

/**
 * @brief Stop the shell service.
 * @return IM_OK on success, otherwise an error code.
 * @note The current implementation requests the shell task to exit; resources are
 *       reclaimed by the OS when the task returns.
 */
error_code_t im_shell_stop(void);

/**
 * @brief Poll shell input once.
 * @return IM_OK on success, otherwise an error code.
 * @note This API is intended for baremetal or cooperative polling mode. It does
 *       not block when no input byte is ready.
 */
error_code_t im_shell_poll(void);

/**
 * @brief Feed one received byte into the shell parser.
 * @param data Input byte.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_shell_process_byte(uint8_t data);

/**
 * @brief Register one shell command.
 * @param command Command descriptor. It must not be NULL.
 * @return IM_OK on success, otherwise an error code.
 * @note The descriptor is copied into shell-owned dynamic memory, but pointer
 *       fields inside the descriptor are not deep-copied. Keep name, usage,
 *       help, and user_ctx storage valid while the command is registered.
 * @note The command list is not internally locked. Register commands during
 *       shell initialization, or serialize this call externally with command
 *       execution, completion/help enumeration, and unregister operations.
 */
error_code_t im_shell_register_command(const im_shell_command_t *command);

/**
 * @brief Unregister one shell command by name.
 * @param name Command name. It must not be NULL, empty, or contain spaces.
 * @return IM_OK on success, otherwise an error code.
 * @note This frees only the shell-owned command node. The descriptor pointer
 *       fields are caller-owned and are not freed.
 * @note The command list is not internally locked. Unregister commands before
 *       shell start, after shell stop, or serialize this call externally with
 *       command registration, execution, and completion/help enumeration.
 */
error_code_t im_shell_unregister_command(const char *name);

/**
 * @brief Start one cooperative foreground operation.
 * @param operation Operation descriptor. It is copied by the shell.
 * @return IM_OK on success, IM_ERR_BUSY if another operation is active, or
 *         IM_ERR_INVALID_PARAM for an invalid descriptor.
 */
error_code_t im_shell_foreground_start(const im_shell_foreground_op_t *operation);

/** @brief Poll the active foreground operation once. */
void im_shell_foreground_poll(void);

/** @brief Request cancellation of the active foreground operation. */
void im_shell_foreground_cancel(void);

/** @brief Mark the active foreground operation complete. */
void im_shell_foreground_finish(void);

/** @brief Return true while a foreground operation owns the shell UI. */
bool im_shell_foreground_active(void);

/** @brief Return true after cancellation was requested for the operation. */
bool im_shell_cancel_requested(void);

/**
 * @brief Register one background operation for Ctrl+C cancellation.
 * @param operation Operation descriptor. It is copied by the shell.
 * @return IM_OK on success, IM_ERR_BUSY if another operation is active, or
 *         IM_ERR_INVALID_PARAM for an invalid descriptor.
 */
error_code_t im_shell_background_start(const im_shell_background_op_t *operation);

/** @brief Request cancellation of the active background operation. */
void im_shell_background_cancel(void);

/** @brief Mark the active background operation complete. */
void im_shell_background_finish(void);

/** @brief Return true while a background operation is active. */
bool im_shell_background_active(void);

/**
 * @brief Customer shell extension hook.
 * @return IM_OK on success, otherwise an error code.
 * @note The SDK provides a weak default implementation that does nothing.
 *       Customers can define this function in their own module and call
 *       im_shell_register_command() there.
 *       The hook runs during im_shell_init() after built-in commands register.
 *       It is the recommended place for static custom command registration.
 */
error_code_t im_shell_custom_commands_register(void);

/**
 * @brief Print formatted text through the shell output path.
 * @param fmt printf-style format string. It must not be NULL.
 * @return Number of formatted characters on success, or a negative value.
 */
int im_shell_printf(const char *fmt, ...);

#ifdef __cplusplus
}
#endif

#endif /* IM_SHELL_H */
