#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#ifndef NO_QSTR
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"
#include <dfs_posix.h>
#endif

#include "py/compile.h"
#include "py/lexer.h"
#include "py/mperrno.h"
#include "py/runtime.h"
#include "mpctl.h"

typedef struct {
    uint32_t id;
    char operation[8];
    char app_id[MPCTL_ID_SIZE];
    char path[MPCTL_PATH_SIZE];
} mpctl_request_t;

static StaticQueue_t g_queue_control;
static uint8_t g_queue_storage[MPCTL_QUEUE_DEPTH * sizeof(mpctl_request_t)];
static QueueHandle_t g_queue;
static char g_root[MPCTL_PATH_SIZE];
static bool g_ready;
static uint32_t g_request_id;
static micropython_app_status_t g_status[MPCTL_MAX_APPS];

static bool name_char(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '_' || c == '-';
}

static bool valid_id(const char *id)
{
    size_t len = id ? strlen(id) : 0;
    if (!len || len >= MPCTL_ID_SIZE) {
        return false;
    }
    for (size_t i = 0; i < len; ++i) {
        if (!name_char(id[i])) {
            return false;
        }
    }
    return true;
}

/* V1 loads direct .py children only: no traversal, packages or extra roots. */
static bool valid_path(const char *path)
{
    size_t root_len = strlen(g_root);
    size_t len = path ? strlen(path) : 0;
    if (!root_len || len >= MPCTL_PATH_SIZE || len <= root_len + 4 ||
        strncmp(path, g_root, root_len) || path[root_len] != '/' ||
        strcmp(path + len - 3, ".py")) {
        return false;
    }
    for (size_t i = root_len + 1; i < len; ++i) {
        if (!name_char(path[i]) && path[i] != '.') {
            return false;
        }
    }
    return true;
}

void micropython_control_init(const char *root)
{
    if (!g_queue) {
        g_queue = xQueueCreateStatic(MPCTL_QUEUE_DEPTH, sizeof(mpctl_request_t),
            g_queue_storage, &g_queue_control);
    }
    taskENTER_CRITICAL();
    g_ready = false;
    xQueueReset(g_queue);
    memset(g_status, 0, sizeof(g_status));
    snprintf(g_root, sizeof(g_root), "%s", root);
    taskEXIT_CRITICAL();
}

void micropython_control_shutdown(void)
{
    taskENTER_CRITICAL();
    g_ready = false;
    taskEXIT_CRITICAL();
}

int micropython_app_submit(const char *operation, const char *app_id,
    const char *path, uint32_t *request_id)
{
    mpctl_request_t request = {0};
    if (!operation || !valid_id(app_id) || !request_id ||
        (strcmp(operation, "START") && strcmp(operation, "STOP") &&
         strcmp(operation, "REPLACE"))) {
        return -MP_EINVAL;
    }
    bool stop = strcmp(operation, "STOP") == 0;
    taskENTER_CRITICAL();
    if (!g_ready) {
        taskEXIT_CRITICAL();
        return -MP_EBUSY;
    }
    if (!stop && !valid_path(path)) {
        taskEXIT_CRITICAL();
        return -MP_EINVAL;
    }
    request.id = ++g_request_id;
    if (!request.id) {
        request.id = ++g_request_id;
    }
    strcpy(request.operation, operation);
    strcpy(request.app_id, app_id);
    if (!stop) {
        strcpy(request.path, path);
    }
    BaseType_t sent = xQueueSend(g_queue, &request, 0);
    taskEXIT_CRITICAL();
    if (sent != pdPASS) {
        return -MP_EAGAIN;
    }
    *request_id = request.id;
    return 0;
}

size_t micropython_app_status(micropython_app_status_t *out, size_t capacity,
    bool *ready)
{
    size_t count = 0;
    taskENTER_CRITICAL();
    *ready = g_ready;
    for (size_t i = 0; i < MPCTL_MAX_APPS && count < capacity; ++i) {
        if (g_status[i].app_id[0]) {
            out[count++] = g_status[i];
        }
    }
    taskEXIT_CRITICAL();
    return count;
}

static mp_obj_t mpctl_recv(void)
{
    mpctl_request_t request;
    if (!g_queue || xQueueReceive(g_queue, &request, 0) != pdPASS) {
        return mp_const_none;
    }
    mp_obj_t fields[] = {
        mp_obj_new_int_from_uint(request.id),
        mp_obj_new_str_from_cstr(request.operation),
        mp_obj_new_str_from_cstr(request.app_id),
        mp_obj_new_str_from_cstr(request.path),
    };
    return mp_obj_new_tuple(4, fields);
}
static MP_DEFINE_CONST_FUN_OBJ_0(mpctl_recv_obj, mpctl_recv);

static mp_obj_t mpctl_config(void)
{
    mp_obj_t fields[] = {mp_obj_new_str_from_cstr(g_root),
        MP_OBJ_NEW_SMALL_INT(10), MP_OBJ_NEW_SMALL_INT(1000),
        MP_OBJ_NEW_SMALL_INT(MPCTL_MAX_APPS)};
    return mp_obj_new_tuple(4, fields);
}
static MP_DEFINE_CONST_FUN_OBJ_0(mpctl_config_obj, mpctl_config);

static mp_obj_t mpctl_report(size_t n_args, const mp_obj_t *args)
{
    uint32_t id = (uint32_t)mp_obj_get_int_truncated(args[0]);
    const char *app = mp_obj_str_get_str(args[1]);
    const char *state = mp_obj_str_get_str(args[2]);
    const char *detail = n_args == 4 ? mp_obj_str_get_str(args[3]) : "";
    if (!app[0]) {
        taskENTER_CRITICAL();
        g_ready = strcmp(state, "READY") == 0;
        taskEXIT_CRITICAL();
    } else {
        bool active = !strcmp(state, "STARTING") || !strcmp(state, "RUNNING") ||
            !strcmp(state, "STOPPING") || !strcmp(state, "STOP_TIMEOUT") ||
            !strcmp(state, "CLEANUP_FAILED");
        taskENTER_CRITICAL();
        micropython_app_status_t *slot = NULL;
        for (size_t i = 0; i < MPCTL_MAX_APPS; ++i) {
            if (!strcmp(g_status[i].app_id, app)) {
                slot = &g_status[i];
                break;
            }
            if (!g_status[i].active && (!slot || !g_status[i].app_id[0])) {
                slot = &g_status[i];
            }
        }
        if (slot) {
            if (strcmp(slot->app_id, app)) {
                memset(slot, 0, sizeof(*slot));
                snprintf(slot->app_id, sizeof(slot->app_id), "%s", app);
            }
            if (id) {
                slot->request_id = id;
                snprintf(slot->result, sizeof(slot->result), "%s", state);
            } else {
                slot->active = active;
                snprintf(slot->state, sizeof(slot->state), "%s", state);
            }
            snprintf(slot->detail, sizeof(slot->detail), "%s", detail);
        }
        taskEXIT_CRITICAL();
    }
    printf("mpctl: request=%lu app=%s state=%s %s\n",
        (unsigned long)id, app, state, detail);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(mpctl_report_obj, 3, 4, mpctl_report);

static mp_obj_t mpctl_load(mp_obj_t path_obj, mp_obj_t app_obj)
{
    size_t path_len, app_len;
    const char *path = mp_obj_str_get_data(path_obj, &path_len);
    const char *app = mp_obj_str_get_data(app_obj, &app_len);
    if (!valid_path(path) || !valid_id(app) ||
        path_len != strlen(path) || app_len != strlen(app)) {
        mp_raise_ValueError(MP_ERROR_TEXT("invalid app or script path"));
    }
    struct stat st;
    if (stat(path, &st) < 0 || !S_ISREG(st.st_mode)) {
        mp_raise_OSError(MP_ENOENT);
    }
    if (st.st_size <= 0 || st.st_size > CONFIG_MICROPYTHON_SCRIPT_MAX_SIZE) {
        mp_raise_OSError(MP_EFBIG);
    }

    /* Snapshot before executing. No C-owned file survives a Python exception. */
    vstr_t source;
    vstr_init_len(&source, st.st_size);
    int fd = open(path, O_RDONLY, 0);
    struct stat opened;
    bool ok = fd >= 0 && fstat(fd, &opened) == 0 &&
        S_ISREG(opened.st_mode) && opened.st_size == st.st_size;
    size_t offset = 0;
    while (ok && offset < source.len) {
        int n = read(fd, source.buf + offset, source.len - offset);
        if (n <= 0) {
            ok = false;
        } else {
            offset += n;
        }
    }
    char extra;
    if (ok) {
        ok = read(fd, &extra, 1) == 0;
    }
    if (fd >= 0 && close(fd) < 0) {
        ok = false;
    }
    if (!ok) {
        vstr_clear(&source);
        mp_raise_OSError(MP_EIO);
    }

    /* Keep the dictionary in the port's scanned C stack until installed as globals. */
    volatile mp_obj_t space = mp_obj_new_dict(0);
    mp_obj_dict_store(space, MP_OBJ_NEW_QSTR(MP_QSTR___name__), app_obj);
    mp_obj_dict_store(space, MP_OBJ_NEW_QSTR(MP_QSTR___file__), path_obj);
    mp_lexer_t *lexer = mp_lexer_new_from_str_len(qstr_from_str(path),
        source.buf, source.len, source.alloc);
    /* The lexer owns the GC buffer from here, including on parse errors. */
    mp_parse_compile_execute(lexer, MP_PARSE_FILE_INPUT,
        MP_OBJ_TO_PTR(space), MP_OBJ_TO_PTR(space));
    return space;
}
static MP_DEFINE_CONST_FUN_OBJ_2(mpctl_load_obj, mpctl_load);

static const mp_rom_map_elem_t mpctl_globals_table[] = {
    {MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_mpctl)},
    {MP_ROM_QSTR(MP_QSTR_recv), MP_ROM_PTR(&mpctl_recv_obj)},
    {MP_ROM_QSTR(MP_QSTR_load), MP_ROM_PTR(&mpctl_load_obj)},
    {MP_ROM_QSTR(MP_QSTR_report), MP_ROM_PTR(&mpctl_report_obj)},
    {MP_ROM_QSTR(MP_QSTR_config), MP_ROM_PTR(&mpctl_config_obj)},
};
static MP_DEFINE_CONST_DICT(mpctl_globals, mpctl_globals_table);
const mp_obj_module_t mp_module_mpctl = {
    .base = {&mp_type_module},
    .globals = (mp_obj_dict_t *)&mpctl_globals,
};
MP_REGISTER_MODULE(MP_QSTR_mpctl, mp_module_mpctl);
