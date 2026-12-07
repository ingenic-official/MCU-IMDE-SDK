#ifndef IM_SHELL_INTERNAL_H
#define IM_SHELL_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "im_config.h"
#include "im_shell.h"

#ifndef CONFIG_MIDDLEWARE_SHELL_LINE_SIZE
#define CONFIG_MIDDLEWARE_SHELL_LINE_SIZE 128
#endif

#ifndef CONFIG_MIDDLEWARE_SHELL_ARG_MAX
#define CONFIG_MIDDLEWARE_SHELL_ARG_MAX 16
#endif

#ifndef CONFIG_MIDDLEWARE_SHELL_HISTORY_DEPTH
#define CONFIG_MIDDLEWARE_SHELL_HISTORY_DEPTH 8
#endif

#ifndef CONFIG_MIDDLEWARE_SHELL_OUTPUT_BUFFER_SIZE
#define CONFIG_MIDDLEWARE_SHELL_OUTPUT_BUFFER_SIZE 256
#endif

#ifndef CONFIG_MIDDLEWARE_SHELL_IDLE_DELAY_MS
#define CONFIG_MIDDLEWARE_SHELL_IDLE_DELAY_MS 10
#endif

#ifndef CONFIG_MIDDLEWARE_SHELL_TASK_STACK_SIZE
#define CONFIG_MIDDLEWARE_SHELL_TASK_STACK_SIZE 4096
#endif

#define IM_SHELL_DEFAULT_PROMPT "$ "

error_code_t im_shell_write(const uint8_t *data, size_t data_len);
error_code_t im_shell_write_string(const char *string);
void im_shell_output_lock(void);
void im_shell_output_unlock(void);
error_code_t im_shell_execute_line(char *line);
bool im_shell_string_starts_with(const char *string, const char *prefix);

/*
 * Command table enumeration is not internally locked. Callers must not use
 * these helpers concurrently with command registration or unregistration.
 */
uint32_t im_shell_command_get_count(void);
const im_shell_command_t *im_shell_command_get(uint32_t index);

uint32_t im_shell_history_get_count(void);
const char *im_shell_history_get(uint32_t index);

error_code_t im_shell_register_builtin_commands(void);

#if defined(CONFIG_MIDDLEWARE_SHELL_CONSOLE_IO)
const im_shell_io_t *im_shell_console_io_get(void);
#endif

#endif /* IM_SHELL_INTERNAL_H */
