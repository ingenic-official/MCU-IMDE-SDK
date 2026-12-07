#include "im_shell_internal.h"

#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "im_check.h"
#include "im_log.h"
#include "os/os.h"

#if defined(CONFIG_MIDDLEWARE_SHELL_IO_MUX)
#include "im_shell_io_mux.h"
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_IO_TELNET)
#include "im_shell_io_telnet.h"
#endif

#if defined(CONFIG_OS_BACKEND_FREERTOS)
#include "FreeRTOS.h"
#include "semphr.h"
#endif

#if defined(CONFIG_DFS)
#include <dfs.h>
#include <dfs_posix.h>
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_TASK)
#include "os/thread.h"
#endif

typedef enum {
    IM_SHELL_INPUT_NORMAL = 0,
    IM_SHELL_INPUT_ESC,
    IM_SHELL_INPUT_CSI,
    IM_SHELL_INPUT_CSI_PARAM,
    IM_SHELL_INPUT_CSI_IGNORE,
} im_shell_input_state_t;

typedef struct {
    bool is_initialized;
    bool is_running;
    volatile bool stop_requested;
    bool last_was_cr;
    im_shell_input_state_t input_state;
    uint32_t csi_param;
    const im_shell_io_t *io;
    const char *prompt;
    uint32_t idle_delay_ms;
    char line[CONFIG_MIDDLEWARE_SHELL_LINE_SIZE];
    uint32_t line_len;
    uint32_t cursor_pos;
#if CONFIG_MIDDLEWARE_SHELL_HISTORY_DEPTH > 0
    char history[CONFIG_MIDDLEWARE_SHELL_HISTORY_DEPTH][CONFIG_MIDDLEWARE_SHELL_LINE_SIZE];
    char saved_line[CONFIG_MIDDLEWARE_SHELL_LINE_SIZE];
    uint32_t history_count;
    uint32_t history_browse_index;
    bool history_browse_active;
#endif
#if defined(CONFIG_MIDDLEWARE_SHELL_TASK)
    thread_ptr_t thread;
#endif
} im_shell_context_t;

static im_shell_context_t s_shell_context;

static struct {
    im_shell_foreground_op_t operation;
    volatile bool active;
    volatile bool cancel_requested;
    bool cancel_dispatched;
} s_shell_foreground;

static struct {
    im_shell_background_op_t operation;
    volatile bool active;
    volatile bool cancel_requested;
    bool cancel_dispatched;
} s_shell_background;

#if defined(CONFIG_OS_BACKEND_FREERTOS)
/* A report can contain many formatted writes. Recursive locking lets callers
 * optionally hold the lock for a complete report while im_shell_printf() keeps
 * using the same output path. */
static StaticSemaphore_t s_shell_output_mutex_buffer;
static SemaphoreHandle_t s_shell_output_mutex;
#endif

error_code_t im_shell_foreground_start(const im_shell_foreground_op_t *operation)
{
    if ((operation == NULL) ||
        ((operation->poll == NULL) && (operation->cancel == NULL))) {
        return IM_ERR_INVALID_PARAM;
    }
    if (s_shell_foreground.active) {
        return IM_ERR_BUSY;
    }

    s_shell_foreground.operation = *operation;
    s_shell_foreground.cancel_requested = false;
    s_shell_foreground.cancel_dispatched = false;
    s_shell_foreground.active = true;
    return IM_OK;
}

void im_shell_foreground_poll(void)
{
    if (s_shell_foreground.active &&
        (s_shell_foreground.operation.poll != NULL)) {
        s_shell_foreground.operation.poll(
            s_shell_foreground.operation.user_ctx);
    }
}

void im_shell_foreground_cancel(void)
{
    if (!s_shell_foreground.active) {
        return;
    }

    s_shell_foreground.cancel_requested = true;
    if (!s_shell_foreground.cancel_dispatched) {
        s_shell_foreground.cancel_dispatched = true;
        if (s_shell_foreground.operation.cancel != NULL) {
            s_shell_foreground.operation.cancel(
                s_shell_foreground.operation.user_ctx);
        }
    }
}

void im_shell_foreground_finish(void)
{
    s_shell_foreground.active = false;
    s_shell_foreground.cancel_requested = false;
    s_shell_foreground.cancel_dispatched = false;
}

bool im_shell_foreground_active(void)
{
    return s_shell_foreground.active;
}

bool im_shell_cancel_requested(void)
{
    return s_shell_foreground.cancel_requested;
}

error_code_t im_shell_background_start(const im_shell_background_op_t *operation)
{
    if ((operation == NULL) || (operation->cancel == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (s_shell_background.active) {
        return IM_ERR_BUSY;
    }

    s_shell_background.operation = *operation;
    s_shell_background.cancel_requested = false;
    s_shell_background.cancel_dispatched = false;
    s_shell_background.active = true;
    return IM_OK;
}

void im_shell_background_cancel(void)
{
    if (!s_shell_background.active) {
        return;
    }

    s_shell_background.cancel_requested = true;
    if (!s_shell_background.cancel_dispatched) {
        s_shell_background.cancel_dispatched = true;
        s_shell_background.operation.cancel(s_shell_background.operation.user_ctx);
    }
}

void im_shell_background_finish(void)
{
    s_shell_background.active = false;
    s_shell_background.cancel_requested = false;
    s_shell_background.cancel_dispatched = false;
}

bool im_shell_background_active(void)
{
    return s_shell_background.active;
}

void im_shell_output_lock(void)
{
#if defined(CONFIG_OS_BACKEND_FREERTOS)
    if (s_shell_output_mutex == NULL) {
        s_shell_output_mutex = xSemaphoreCreateRecursiveMutexStatic(
            &s_shell_output_mutex_buffer);
    }
    if (s_shell_output_mutex != NULL) {
        (void)xSemaphoreTakeRecursive(s_shell_output_mutex, portMAX_DELAY);
    }
#endif
}

void im_shell_output_unlock(void)
{
#if defined(CONFIG_OS_BACKEND_FREERTOS)
    if (s_shell_output_mutex != NULL) {
        (void)xSemaphoreGiveRecursive(s_shell_output_mutex);
    }
#endif
}

static const im_shell_io_t *im_shell_default_io_get(void)
{
#if defined(CONFIG_MIDDLEWARE_SHELL_IO_MUX)
    return im_shell_io_mux_get();
#elif defined(CONFIG_MIDDLEWARE_SHELL_CONSOLE_IO)
    return im_shell_console_io_get();
#else
    return NULL;
#endif
}

static void im_shell_history_browse_cancel(void)
{
#if CONFIG_MIDDLEWARE_SHELL_HISTORY_DEPTH > 0
    s_shell_context.history_browse_active = false;
    s_shell_context.history_browse_index = 0U;
    s_shell_context.saved_line[0] = '\0';
#endif
}

static void im_shell_reset_line(void)
{
    s_shell_context.line_len = 0U;
    s_shell_context.cursor_pos = 0U;
    s_shell_context.line[0] = '\0';
    s_shell_context.input_state = IM_SHELL_INPUT_NORMAL;
    s_shell_context.csi_param = 0U;
    im_shell_history_browse_cancel();
}

static error_code_t im_shell_print_prompt(void)
{
    if (im_shell_foreground_active()) {
        return IM_OK;
    }
#if defined(CONFIG_DFS) && defined(DFS_USING_WORKDIR)
    char cwd[DFS_PATH_MAX];
    error_code_t ret;

    if (getcwd(cwd, sizeof(cwd)) != NULL) {
        ret = im_shell_write_string(cwd);
        if (ret != IM_OK) {
            return ret;
        }

        ret = im_shell_write_string(" ");
        if (ret != IM_OK) {
            return ret;
        }
    }
#endif

    return im_shell_write_string(s_shell_context.prompt);
}

static error_code_t im_shell_clear_visible_line(void)
{
    uint32_t index;
    error_code_t ret;

    for (index = s_shell_context.cursor_pos;
         index < s_shell_context.line_len;
         index++) {
        ret = im_shell_write_string("\x1b[C");
        if (ret != IM_OK) {
            return ret;
        }
    }
    s_shell_context.cursor_pos = s_shell_context.line_len;

    for (index = 0U; index < s_shell_context.cursor_pos; index++) {
        ret = im_shell_write_string("\b \b");
        if (ret != IM_OK) {
            return ret;
        }
    }

    s_shell_context.cursor_pos = 0U;
    return IM_OK;
}

static error_code_t im_shell_move_cursor_left(uint32_t count)
{
    uint32_t index;

    for (index = 0U; index < count; index++) {
        error_code_t ret;

        ret = im_shell_write_string("\b");
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}

static error_code_t im_shell_move_cursor_right(uint32_t count)
{
    uint32_t index;

    for (index = 0U; index < count; index++) {
        error_code_t ret;

        ret = im_shell_write_string("\x1b[C");
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}

static error_code_t im_shell_move_cursor_to_end(void)
{
    uint32_t move_count;
    error_code_t ret;

    if (s_shell_context.cursor_pos >= s_shell_context.line_len) {
        return IM_OK;
    }

    move_count = s_shell_context.line_len - s_shell_context.cursor_pos;
    ret = im_shell_move_cursor_right(move_count);
    if (ret != IM_OK) {
        return ret;
    }

    s_shell_context.cursor_pos = s_shell_context.line_len;
    return IM_OK;
}

static error_code_t im_shell_redraw_from_cursor(uint32_t old_tail_len)
{
    uint32_t new_tail_len;
    uint32_t cursor_pos;
    uint32_t index;
    error_code_t ret;

    cursor_pos = s_shell_context.cursor_pos;
    new_tail_len = s_shell_context.line_len - cursor_pos;

    ret = im_shell_write((const uint8_t *)&s_shell_context.line[cursor_pos],
                         new_tail_len);
    if (ret != IM_OK) {
        return ret;
    }

    if (old_tail_len > new_tail_len) {
        for (index = 0U; index < (old_tail_len - new_tail_len); index++) {
            ret = im_shell_write_string(" ");
            if (ret != IM_OK) {
                return ret;
            }
        }
    }

    return im_shell_move_cursor_left(new_tail_len +
                                     ((old_tail_len > new_tail_len) ?
                                      (old_tail_len - new_tail_len) : 0U));
}

static error_code_t im_shell_replace_line(const char *line)
{
    uint32_t line_len;
    error_code_t ret;

    if (line == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    line_len = (uint32_t)strlen(line);
    if (line_len >= CONFIG_MIDDLEWARE_SHELL_LINE_SIZE) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = im_shell_clear_visible_line();
    if (ret != IM_OK) {
        return ret;
    }

    (void)memcpy(s_shell_context.line, line, line_len);
    s_shell_context.line[line_len] = '\0';
    s_shell_context.line_len = line_len;
    s_shell_context.cursor_pos = line_len;

    return im_shell_write((const uint8_t *)s_shell_context.line,
                          s_shell_context.line_len);
}

#if CONFIG_MIDDLEWARE_SHELL_HISTORY_DEPTH > 0
static void im_shell_history_save_current_line(void)
{
    (void)memcpy(s_shell_context.saved_line,
                 s_shell_context.line,
                 s_shell_context.line_len);
    s_shell_context.saved_line[s_shell_context.line_len] = '\0';
}

static error_code_t im_shell_handle_history_up(void)
{
    if (s_shell_context.history_count == 0U) {
        return im_shell_write_string("\a");
    }

    if (!s_shell_context.history_browse_active) {
        im_shell_history_save_current_line();
        s_shell_context.history_browse_active = true;
        s_shell_context.history_browse_index = s_shell_context.history_count - 1U;
    } else if (s_shell_context.history_browse_index > 0U) {
        s_shell_context.history_browse_index--;
    } else {
        return im_shell_write_string("\a");
    }

    return im_shell_replace_line(
        s_shell_context.history[s_shell_context.history_browse_index]);
}

static error_code_t im_shell_handle_history_down(void)
{
    if (!s_shell_context.history_browse_active) {
        return im_shell_write_string("\a");
    }

    if ((s_shell_context.history_browse_index + 1U) <
        s_shell_context.history_count) {
        s_shell_context.history_browse_index++;
        return im_shell_replace_line(
            s_shell_context.history[s_shell_context.history_browse_index]);
    }

    s_shell_context.history_browse_active = false;
    return im_shell_replace_line(s_shell_context.saved_line);
}
#else
static error_code_t im_shell_handle_history_up(void)
{
    return im_shell_write_string("\a");
}

static error_code_t im_shell_handle_history_down(void)
{
    return im_shell_write_string("\a");
}
#endif

static void im_shell_history_add(const char *line)
{
#if CONFIG_MIDDLEWARE_SHELL_HISTORY_DEPTH > 0
    uint32_t index;

    if ((line == NULL) || (line[0] == '\0')) {
        return;
    }

    if (s_shell_context.history_count > 0U) {
        index = s_shell_context.history_count - 1U;
        if (strcmp(s_shell_context.history[index], line) == 0) {
            return;
        }
    }

    if (s_shell_context.history_count < CONFIG_MIDDLEWARE_SHELL_HISTORY_DEPTH) {
        index = s_shell_context.history_count;
        s_shell_context.history_count++;
    } else {
        uint32_t move_index;

        for (move_index = 1U;
             move_index < CONFIG_MIDDLEWARE_SHELL_HISTORY_DEPTH;
             move_index++) {
            (void)strncpy(s_shell_context.history[move_index - 1U],
                          s_shell_context.history[move_index],
                          CONFIG_MIDDLEWARE_SHELL_LINE_SIZE);
            s_shell_context.history[move_index - 1U]
                [CONFIG_MIDDLEWARE_SHELL_LINE_SIZE - 1U] = '\0';
        }
        index = CONFIG_MIDDLEWARE_SHELL_HISTORY_DEPTH - 1U;
    }

    (void)strncpy(s_shell_context.history[index],
                  line,
                  CONFIG_MIDDLEWARE_SHELL_LINE_SIZE - 1U);
    s_shell_context.history[index][CONFIG_MIDDLEWARE_SHELL_LINE_SIZE - 1U] = '\0';
#else
    (void)line;
#endif
}

static error_code_t im_shell_handle_enter(void)
{
    error_code_t ret;

    s_shell_context.line[s_shell_context.line_len] = '\0';
    ret = im_shell_move_cursor_to_end();
    if (ret != IM_OK) {
        return ret;
    }
    (void)im_shell_write_string("\r\n");

    if (s_shell_context.line_len > 0U) {
        im_shell_history_add(s_shell_context.line);
        ret = im_shell_execute_line(s_shell_context.line);
        if ((ret != IM_OK) && (ret != IM_ERR_UNSUPPORTED)) {
            im_shell_reset_line();
            (void)im_shell_print_prompt();
            return ret;
        }
    }

    im_shell_reset_line();
    return im_shell_print_prompt();
}

static error_code_t im_shell_handle_backspace(void)
{
    uint32_t old_tail_len;
    uint32_t move_len;
    error_code_t ret;

    if (s_shell_context.cursor_pos == 0U) {
        return IM_OK;
    }

    im_shell_history_browse_cancel();
    old_tail_len = s_shell_context.line_len - s_shell_context.cursor_pos;
    move_len = s_shell_context.line_len - s_shell_context.cursor_pos;

    if (move_len > 0U) {
        (void)memmove(&s_shell_context.line[s_shell_context.cursor_pos - 1U],
                      &s_shell_context.line[s_shell_context.cursor_pos],
                      move_len);
    }

    s_shell_context.line_len--;
    s_shell_context.cursor_pos--;
    s_shell_context.line[s_shell_context.line_len] = '\0';

    ret = im_shell_write_string("\b");
    if (ret != IM_OK) {
        return ret;
    }

    return im_shell_redraw_from_cursor(old_tail_len + 1U);
}

static error_code_t im_shell_handle_delete(void)
{
    uint32_t old_tail_len;
    uint32_t move_len;

    if (s_shell_context.cursor_pos >= s_shell_context.line_len) {
        return IM_OK;
    }

    im_shell_history_browse_cancel();
    old_tail_len = s_shell_context.line_len - s_shell_context.cursor_pos;
    move_len = old_tail_len - 1U;

    if (move_len > 0U) {
        (void)memmove(&s_shell_context.line[s_shell_context.cursor_pos],
                      &s_shell_context.line[s_shell_context.cursor_pos + 1U],
                      move_len);
    }

    s_shell_context.line_len--;
    s_shell_context.line[s_shell_context.line_len] = '\0';

    return im_shell_redraw_from_cursor(old_tail_len);
}

static bool im_shell_is_space(char ch)
{
    return (ch == ' ') || (ch == '\t');
}

static uint32_t im_shell_string_len(const char *string)
{
    return (uint32_t)strlen(string);
}

static uint32_t im_shell_common_prefix_len(const char *left, const char *right)
{
    uint32_t len;

    len = 0U;
    while ((left[len] != '\0') && (left[len] == right[len])) {
        len++;
    }

    return len;
}

static error_code_t im_shell_append_text_len(const char *text, uint32_t text_len)
{
    if ((text == NULL) && (text_len != 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    if (text_len == 0U) {
        return IM_OK;
    }

    if (text_len > ((CONFIG_MIDDLEWARE_SHELL_LINE_SIZE - 1U) -
                    s_shell_context.line_len)) {
        return im_shell_write_string("\a");
    }

    im_shell_history_browse_cancel();
    if (s_shell_context.cursor_pos < s_shell_context.line_len) {
        uint32_t old_tail_len;
        error_code_t ret;

        old_tail_len = s_shell_context.line_len - s_shell_context.cursor_pos;
        (void)memmove(&s_shell_context.line[s_shell_context.cursor_pos + text_len],
                      &s_shell_context.line[s_shell_context.cursor_pos],
                      old_tail_len);
        (void)memcpy(&s_shell_context.line[s_shell_context.cursor_pos],
                     text,
                     text_len);
        s_shell_context.line_len += text_len;
        s_shell_context.line[s_shell_context.line_len] = '\0';

        ret = im_shell_write((const uint8_t *)text, text_len);
        if (ret != IM_OK) {
            return ret;
        }
        s_shell_context.cursor_pos += text_len;

        return im_shell_redraw_from_cursor(old_tail_len);
    }

    (void)memcpy(&s_shell_context.line[s_shell_context.cursor_pos],
                 text,
                 text_len);
    s_shell_context.line_len += text_len;
    s_shell_context.cursor_pos += text_len;
    s_shell_context.line[s_shell_context.line_len] = '\0';

    return im_shell_write((const uint8_t *)text, text_len);
}

static error_code_t im_shell_append_text(const char *text)
{
    if (text == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    return im_shell_append_text_len(text, im_shell_string_len(text));
}

static error_code_t im_shell_restore_current_line(void)
{
    error_code_t ret;

    ret = im_shell_print_prompt();
    if (ret != IM_OK) {
        return ret;
    }

    return im_shell_write((const uint8_t *)s_shell_context.line,
                          s_shell_context.line_len);
}

#if defined(CONFIG_DFS)
static bool im_shell_char_needs_quotes(char ch)
{
    return (ch == ' ') || (ch == '\'') || (ch == '"') || (ch == '\t');
}

static bool im_shell_name_needs_quotes(const char *name)
{
    const char *cursor;

    cursor = name;
    while (*cursor != '\0') {
        if (im_shell_char_needs_quotes(*cursor)) {
            return true;
        }
        cursor++;
    }

    return false;
}

static error_code_t im_shell_print_completion_name(const char *name,
                                                   bool is_directory)
{
    error_code_t ret;

    if (im_shell_name_needs_quotes(name)) {
        ret = im_shell_write_string("'");
        if (ret != IM_OK) {
            return ret;
        }
        ret = im_shell_write_string(name);
        if (ret != IM_OK) {
            return ret;
        }
        ret = im_shell_write_string("'");
    } else {
        ret = im_shell_write_string(name);
    }
    if (ret != IM_OK) {
        return ret;
    }

    if (is_directory) {
        return im_shell_write_string("/");
    }

    return IM_OK;
}

static uint32_t im_shell_last_argument_start_get(void)
{
    uint32_t index;

    index = s_shell_context.cursor_pos;
    while ((index > 0U) &&
           !im_shell_is_space(s_shell_context.line[index - 1U])) {
        index--;
    }

    return index;
}

static error_code_t im_shell_split_path_token(const char *token,
                                              char *directory,
                                              size_t directory_size,
                                              const char **name_prefix_out)
{
    const char *last_slash;
    size_t directory_len;

    if ((token == NULL) || (directory == NULL) ||
        (directory_size == 0U) || (name_prefix_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    last_slash = strrchr(token, '/');
    if (last_slash == NULL) {
        directory[0] = '.';
        directory[1] = '\0';
        *name_prefix_out = token;
        return IM_OK;
    }

    directory_len = (size_t)(last_slash - token);
    if (directory_len == 0U) {
        directory_len = 1U;
    }
    if (directory_len >= directory_size) {
        return IM_ERR_INVALID_PARAM;
    }

    (void)memcpy(directory, token, directory_len);
    directory[directory_len] = '\0';
    *name_prefix_out = last_slash + 1;

    return IM_OK;
}

static error_code_t im_shell_build_completion_path(const char *directory,
                                                   const char *name,
                                                   char *path,
                                                   size_t path_size)
{
    int len;

    if ((strcmp(directory, ".") == 0) || (directory[0] == '\0')) {
        len = snprintf(path, path_size, "%s", name);
    } else if (strcmp(directory, "/") == 0) {
        len = snprintf(path, path_size, "/%s", name);
    } else {
        len = snprintf(path, path_size, "%s/%s", directory, name);
    }

    if ((len < 0) || ((size_t)len >= path_size)) {
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

static bool im_shell_completion_entry_is_directory(const char *directory,
                                                   const char *name)
{
    char path[DFS_PATH_MAX];
    struct stat stat_buf;

    if (im_shell_build_completion_path(directory,
                                       name,
                                       path,
                                       sizeof(path)) != IM_OK) {
        return false;
    }

    if (stat(path, &stat_buf) < 0) {
        return false;
    }

    return S_ISDIR(stat_buf.st_mode);
}

static error_code_t im_shell_print_path_completion_matches(const char *directory,
                                                           const char *prefix)
{
    struct dirent *entry;
    DIR *dir;
    bool printed;
    error_code_t ret;

    dir = opendir(directory);
    if (dir == NULL) {
        return im_shell_write_string("\a");
    }

    ret = im_shell_write_string("\r\n");
    if (ret != IM_OK) {
        (void)closedir(dir);
        return ret;
    }

    printed = false;
    while ((entry = readdir(dir)) != NULL) {
        bool is_directory;

        if (!im_shell_string_starts_with(entry->d_name, prefix)) {
            continue;
        }

        if (printed) {
            ret = im_shell_write_string(" ");
            if (ret != IM_OK) {
                (void)closedir(dir);
                return ret;
            }
        }

        is_directory = im_shell_completion_entry_is_directory(directory,
                                                             entry->d_name);
        ret = im_shell_print_completion_name(entry->d_name, is_directory);
        if (ret != IM_OK) {
            (void)closedir(dir);
            return ret;
        }
        printed = true;
    }

    (void)closedir(dir);
    if (printed) {
        ret = im_shell_write_string("\r\n");
        if (ret != IM_OK) {
            return ret;
        }
    }

    return im_shell_restore_current_line();
}

static error_code_t im_shell_handle_path_tab(void)
{
    struct dirent *entry;
    const char *name_prefix;
    DIR *dir;
    bool first_match_is_directory;
    uint32_t argument_start;
    uint32_t token_len;
    uint32_t prefix_len;
    uint32_t common_len;
    uint32_t match_count;
    char token[CONFIG_MIDDLEWARE_SHELL_LINE_SIZE];
    char directory[DFS_PATH_MAX];
    char first_match[DFS_PATH_MAX];

    if ((s_shell_context.cursor_pos > 0U) &&
        im_shell_is_space(s_shell_context.line[s_shell_context.cursor_pos - 1U])) {
        token[0] = '\0';
        argument_start = s_shell_context.cursor_pos;
    } else {
        argument_start = im_shell_last_argument_start_get();
        token_len = s_shell_context.cursor_pos - argument_start;
        (void)memcpy(token, &s_shell_context.line[argument_start], token_len);
        token[token_len] = '\0';
    }

    if (im_shell_split_path_token(token,
                                  directory,
                                  sizeof(directory),
                                  &name_prefix) != IM_OK) {
        return im_shell_write_string("\a");
    }

    dir = opendir(directory);
    if (dir == NULL) {
        return im_shell_write_string("\a");
    }

    first_match[0] = '\0';
    first_match_is_directory = false;
    prefix_len = im_shell_string_len(name_prefix);
    common_len = 0U;
    match_count = 0U;

    while ((entry = readdir(dir)) != NULL) {
        if (!im_shell_string_starts_with(entry->d_name, name_prefix)) {
            continue;
        }

        if (first_match[0] == '\0') {
            (void)strncpy(first_match, entry->d_name, sizeof(first_match) - 1U);
            first_match[sizeof(first_match) - 1U] = '\0';
            first_match_is_directory =
                im_shell_completion_entry_is_directory(directory,
                                                       entry->d_name);
            common_len = im_shell_string_len(entry->d_name);
        } else {
            uint32_t current_common_len;

            current_common_len = im_shell_common_prefix_len(first_match,
                                                           entry->d_name);
            if (current_common_len < common_len) {
                common_len = current_common_len;
            }
        }
        match_count++;
    }

    (void)closedir(dir);

    if (match_count == 0U) {
        return im_shell_write_string("\a");
    }

    if ((match_count == 1U) && (first_match[0] != '\0')) {
        error_code_t ret;

        ret = im_shell_append_text_len(&first_match[prefix_len],
                                       im_shell_string_len(first_match) -
                                       prefix_len);
        if (ret != IM_OK) {
            return ret;
        }
        return im_shell_append_text(first_match_is_directory ? "/" : " ");
    }

    if ((first_match[0] != '\0') && (common_len > prefix_len)) {
        return im_shell_append_text_len(&first_match[prefix_len],
                                        common_len - prefix_len);
    }

    return im_shell_print_path_completion_matches(directory, name_prefix);
}
#else
static error_code_t im_shell_handle_path_tab(void)
{
    return IM_OK;
}
#endif

static bool im_shell_line_has_arguments(uint32_t command_start)
{
    uint32_t index;

    for (index = command_start; index < s_shell_context.cursor_pos; index++) {
        if (im_shell_is_space(s_shell_context.line[index])) {
            return true;
        }
    }

    return false;
}

static uint32_t im_shell_command_start_get(void)
{
    uint32_t index;

    index = 0U;
    while ((index < s_shell_context.cursor_pos) &&
           im_shell_is_space(s_shell_context.line[index])) {
        index++;
    }

    return index;
}

static error_code_t im_shell_print_completion_matches(const char *prefix)
{
    uint32_t index;
    uint32_t count;
    bool printed;
    error_code_t ret;

    ret = im_shell_write_string("\r\n");
    if (ret != IM_OK) {
        return ret;
    }

    printed = false;
    count = im_shell_command_get_count();
    for (index = 0U; index < count; index++) {
        const im_shell_command_t *command;

        command = im_shell_command_get(index);
        if ((command != NULL) &&
            im_shell_string_starts_with(command->name, prefix)) {
            if (printed) {
                ret = im_shell_write_string(" ");
                if (ret != IM_OK) {
                    return ret;
                }
            }

            ret = im_shell_write_string(command->name);
            if (ret != IM_OK) {
                return ret;
            }
            printed = true;
        }
    }

    if (printed) {
        ret = im_shell_write_string("\r\n");
        if (ret != IM_OK) {
            return ret;
        }
    }

    return im_shell_restore_current_line();
}

static error_code_t im_shell_handle_tab(void)
{
    const im_shell_command_t *first_match;
    uint32_t command_start;
    uint32_t prefix_len;
    uint32_t common_len;
    uint32_t match_count;
    uint32_t index;
    uint32_t command_count;
    char prefix[CONFIG_MIDDLEWARE_SHELL_LINE_SIZE];

    if (s_shell_context.cursor_pos != s_shell_context.line_len) {
        return im_shell_write_string("\a");
    }

    command_start = im_shell_command_start_get();
    if (im_shell_line_has_arguments(command_start)) {
        return im_shell_handle_path_tab();
    }

    prefix_len = s_shell_context.cursor_pos - command_start;
    (void)memcpy(prefix, &s_shell_context.line[command_start], prefix_len);
    prefix[prefix_len] = '\0';

    first_match = NULL;
    common_len = 0U;
    match_count = 0U;
    command_count = im_shell_command_get_count();

    for (index = 0U; index < command_count; index++) {
        const im_shell_command_t *command;

        command = im_shell_command_get(index);
        if ((command == NULL) ||
            !im_shell_string_starts_with(command->name, prefix)) {
            continue;
        }

        if (first_match == NULL) {
            first_match = command;
            common_len = im_shell_string_len(command->name);
        } else {
            uint32_t current_common_len;

            current_common_len = im_shell_common_prefix_len(first_match->name,
                                                           command->name);
            if (current_common_len < common_len) {
                common_len = current_common_len;
            }
        }
        match_count++;
    }

    if (match_count == 0U) {
        return im_shell_write_string("\a");
    }

    if ((match_count == 1U) && (first_match != NULL)) {
        error_code_t ret;

        ret = im_shell_append_text(&first_match->name[prefix_len]);
        if (ret != IM_OK) {
            return ret;
        }
        return im_shell_append_text(" ");
    }

    if ((first_match != NULL) && (common_len > prefix_len)) {
        return im_shell_append_text_len(&first_match->name[prefix_len],
                                        common_len - prefix_len);
    }

    return im_shell_print_completion_matches(prefix);
}

static error_code_t im_shell_handle_normal_byte(uint8_t data)
{
    char echo;

    if ((data < 0x20U) || (data >= 0x7FU)) {
        return IM_OK;
    }

    echo = (char)data;
    return im_shell_append_text_len(&echo, 1U);
}

static error_code_t im_shell_handle_cursor_left(void)
{
    if (s_shell_context.cursor_pos == 0U) {
        return im_shell_write_string("\a");
    }

    s_shell_context.cursor_pos--;
    return im_shell_move_cursor_left(1U);
}

static error_code_t im_shell_handle_cursor_right(void)
{
    if (s_shell_context.cursor_pos >= s_shell_context.line_len) {
        return im_shell_write_string("\a");
    }

    s_shell_context.cursor_pos++;
    return im_shell_move_cursor_right(1U);
}

static error_code_t im_shell_poll_once(bool *processed_out)
{
    uint8_t data;
    error_code_t ret;
    bool foreground_was_active;

    *processed_out = false;
    foreground_was_active = im_shell_foreground_active();

    ret = s_shell_context.io->read_byte(&data, s_shell_context.io->user_ctx);
    if (ret == IM_OK) {
        *processed_out = true;
        ret = im_shell_process_byte(data);
    } else if (ret == IM_ERR_NOT_READY) {
        ret = IM_OK;
    }
    if (ret != IM_OK) {
        im_shell_foreground_cancel();
        return ret;
    }

    im_shell_foreground_poll();
    if (foreground_was_active && !im_shell_foreground_active() &&
        (!*processed_out || (data != 0x03U))) {
        im_shell_reset_line();
        return im_shell_print_prompt();
    }
    return IM_OK;
}

#if defined(CONFIG_MIDDLEWARE_SHELL_TASK)
static void im_shell_task_entry(void *data)
{
    (void)data;

    (void)im_shell_print_prompt();

    while (!s_shell_context.stop_requested) {
        bool processed;
        error_code_t ret;

        ret = im_shell_poll_once(&processed);
        if (ret != IM_OK) {
            (void)im_shell_write_string("\r\nshell io error\r\n");
            break;
        }

        if (!processed) {
            os_msleep(s_shell_context.idle_delay_ms);
        }
    }

    im_shell_foreground_cancel();
    im_shell_background_cancel();
    s_shell_context.is_running = false;
    s_shell_context.thread = NULL;
}
#endif

error_code_t im_shell_write(const uint8_t *data, size_t data_len)
{
    error_code_t ret;

    if ((data == NULL) && (data_len != 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    if (data_len == 0U) {
        return IM_OK;
    }

    if ((s_shell_context.io == NULL) || (s_shell_context.io->write == NULL)) {
        return IM_ERR_NOT_READY;
    }

    im_shell_output_lock();
    ret = s_shell_context.io->write(data, data_len, s_shell_context.io->user_ctx);
    im_shell_output_unlock();
    return ret;
}

error_code_t im_shell_write_string(const char *string)
{
    if (string == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    return im_shell_write((const uint8_t *)string, strlen(string));
}

error_code_t im_shell_init(const im_shell_config_t *config)
{
    const im_shell_io_t *io;
    error_code_t ret;

    if (s_shell_context.is_initialized) {
        return IM_OK;
    }

    io = (config != NULL) ? config->io : NULL;
    if (io == NULL) {
        io = im_shell_default_io_get();
    }

    if ((io == NULL) || (io->read_byte == NULL) || (io->write == NULL)) {
        return IM_ERR_NOT_READY;
    }

#if defined(CONFIG_OS_BACKEND_FREERTOS)
    s_shell_output_mutex = xSemaphoreCreateRecursiveMutexStatic(
        &s_shell_output_mutex_buffer);
    if (s_shell_output_mutex == NULL) {
        return IM_ERR_NOT_READY;
    }
#endif

    s_shell_context.io = io;
    s_shell_context.prompt = ((config != NULL) && (config->prompt != NULL)) ?
                             config->prompt : IM_SHELL_DEFAULT_PROMPT;
    s_shell_context.idle_delay_ms = ((config != NULL) &&
                                     (config->idle_delay_ms != 0U)) ?
                                    config->idle_delay_ms :
                                    CONFIG_MIDDLEWARE_SHELL_IDLE_DELAY_MS;
    im_shell_reset_line();

    ret = im_shell_register_builtin_commands();
    if (ret != IM_OK) {
        return ret;
    }

#if defined(CONFIG_MIDDLEWARE_SHELL_IO_TELNET)
    /* Register the shell as the consumer of the telnet middleware. This is pure
       configuration: whether (and when) the telnet server listens is decided by
       the network layer, see CONFIG_MIDDLEWARE_NET_LWIP_TELNET_AUTOSTART.

       A failure here leaves the console shell fully usable, so im_shell_init()
       still succeeds: the shell service is up and only the telnet backend is
       missing. Callers that must tell the two states apart use
       im_shell_io_telnet_available() after this function returned IM_OK. */
    ret = im_shell_io_telnet_setup();
    if (ret != IM_OK) {
        IM_LOGW("shell: telnet backend unavailable (%d)", (int)ret);
    }
#endif

    s_shell_context.is_initialized = true;
    return IM_OK;
}

error_code_t im_shell_start(void)
{
    error_code_t ret;

    if (!s_shell_context.is_initialized) {
        ret = im_shell_init(NULL);
        if (ret != IM_OK) {
            return ret;
        }
    }

    if (s_shell_context.is_running) {
        return IM_OK;
    }

    s_shell_context.stop_requested = false;
    s_shell_context.is_running = true;

#if defined(CONFIG_MIDDLEWARE_SHELL_TASK)
    s_shell_context.thread = os_thread_create("im_shell",
                                           CONFIG_MIDDLEWARE_SHELL_TASK_STACK_SIZE,
                                           im_shell_task_entry,
                                           NULL);
    if (s_shell_context.thread == NULL) {
        s_shell_context.is_running = false;
        return IM_ERR_NOT_READY;
    }
#else
    ret = im_shell_print_prompt();
    if (ret != IM_OK) {
        s_shell_context.is_running = false;
        return ret;
    }
#endif

    return IM_OK;
}

error_code_t im_shell_stop(void)
{
    if (!s_shell_context.is_initialized) {
        return IM_ERR_NOT_READY;
    }

    if (!s_shell_context.is_running) {
        return IM_OK;
    }

    im_shell_foreground_cancel();
    im_shell_background_cancel();
    s_shell_context.stop_requested = true;
#if !defined(CONFIG_MIDDLEWARE_SHELL_TASK)
    s_shell_context.is_running = false;
#endif

    return IM_OK;
}

error_code_t im_shell_poll(void)
{
    bool processed;

    if (!s_shell_context.is_initialized) {
        return IM_ERR_NOT_READY;
    }

    return im_shell_poll_once(&processed);
}

error_code_t im_shell_process_byte(uint8_t data)
{
    if (!s_shell_context.is_initialized) {
        return IM_ERR_NOT_READY;
    }

    /* Keep Ctrl+C available while a foreground operation owns the shell. */
    if (data == 0x03U) {
        s_shell_context.input_state = IM_SHELL_INPUT_NORMAL;
        s_shell_context.csi_param = 0U;
    }
    if (im_shell_foreground_active() && (data != 0x03U)) {
        return IM_OK;
    }

    if (s_shell_context.input_state == IM_SHELL_INPUT_ESC) {
        if (data == '[') {
            s_shell_context.input_state = IM_SHELL_INPUT_CSI;
            s_shell_context.csi_param = 0U;
        } else {
            s_shell_context.input_state = IM_SHELL_INPUT_NORMAL;
        }
        return IM_OK;
    }

    if (s_shell_context.input_state == IM_SHELL_INPUT_CSI) {
        s_shell_context.input_state = IM_SHELL_INPUT_NORMAL;
        if ((data >= '0') && (data <= '9')) {
            s_shell_context.csi_param = (uint32_t)(data - '0');
            s_shell_context.input_state = IM_SHELL_INPUT_CSI_PARAM;
            return IM_OK;
        }
        if (data == 'A') {
            return im_shell_handle_history_up();
        }
        if (data == 'B') {
            return im_shell_handle_history_down();
        }
        if (data == 'C') {
            return im_shell_handle_cursor_right();
        }
        if (data == 'D') {
            return im_shell_handle_cursor_left();
        }
        return IM_OK;
    }

    if (s_shell_context.input_state == IM_SHELL_INPUT_CSI_PARAM) {
        if ((data >= '0') && (data <= '9')) {
            s_shell_context.csi_param =
                (s_shell_context.csi_param * 10U) + (uint32_t)(data - '0');
            return IM_OK;
        }
        if (data == ';') {
            s_shell_context.input_state = IM_SHELL_INPUT_CSI_IGNORE;
            s_shell_context.csi_param = 0U;
            return IM_OK;
        }
        if (data == '~') {
            uint32_t csi_param;

            csi_param = s_shell_context.csi_param;
            s_shell_context.input_state = IM_SHELL_INPUT_NORMAL;
            s_shell_context.csi_param = 0U;
            if (csi_param == 3U) {
                return im_shell_handle_delete();
            }
            return IM_OK;
        }

        s_shell_context.input_state = IM_SHELL_INPUT_NORMAL;
        s_shell_context.csi_param = 0U;
        return IM_OK;
    }

    if (s_shell_context.input_state == IM_SHELL_INPUT_CSI_IGNORE) {
        if ((data >= '@') && (data <= '~')) {
            s_shell_context.input_state = IM_SHELL_INPUT_NORMAL;
        }
        return IM_OK;
    }

    if (data == 0x1BU) {
        s_shell_context.input_state = IM_SHELL_INPUT_ESC;
        return IM_OK;
    }

    if ((data == '\n') && s_shell_context.last_was_cr) {
        s_shell_context.last_was_cr = false;
        return IM_OK;
    }

    if ((data != '\r') && (data != '\n')) {
        s_shell_context.last_was_cr = false;
    }

    if (data == 0x03U) {
        im_shell_foreground_cancel();
        im_shell_background_cancel();
        (void)im_shell_move_cursor_to_end();
        im_shell_reset_line();
        s_shell_context.last_was_cr = false;
        (void)im_shell_write_string("^C\r\n");
        return im_shell_print_prompt();
    }
    if ((data == 0x08U) || (data == 0x7FU)) {
        return im_shell_handle_backspace();
    }

    if (data == '\t') {
        return im_shell_handle_tab();
    }

    if ((data == '\r') || (data == '\n')) {
        s_shell_context.last_was_cr = (data == '\r');
        return im_shell_handle_enter();
    }

    return im_shell_handle_normal_byte(data);
}

uint32_t im_shell_history_get_count(void)
{
#if CONFIG_MIDDLEWARE_SHELL_HISTORY_DEPTH > 0
    return s_shell_context.history_count;
#else
    return 0U;
#endif
}

const char *im_shell_history_get(uint32_t index)
{
#if CONFIG_MIDDLEWARE_SHELL_HISTORY_DEPTH > 0
    if (index >= s_shell_context.history_count) {
        return NULL;
    }

    return s_shell_context.history[index];
#else
    (void)index;
    return NULL;
#endif
}

int im_shell_printf(const char *fmt, ...)
{
    char buffer[CONFIG_MIDDLEWARE_SHELL_OUTPUT_BUFFER_SIZE];
    va_list args;
    int len;

    if (fmt == NULL) {
        return -1;
    }

    va_start(args, fmt);
    len = vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);

    if (len < 0) {
        return len;
    }

    if ((size_t)len >= sizeof(buffer)) {
        len = (int)(sizeof(buffer) - 1U);
    }

    if (im_shell_write((const uint8_t *)buffer, (size_t)len) != IM_OK) {
        return -1;
    }

    return len;
}
