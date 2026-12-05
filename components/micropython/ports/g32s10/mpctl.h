#ifndef MICROPY_G32S10_MPCTL_H
#define MICROPY_G32S10_MPCTL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MPCTL_MAX_APPS 4
#define MPCTL_QUEUE_DEPTH 8
#define MPCTL_ID_SIZE 32
#define MPCTL_PATH_SIZE 256

typedef struct {
    uint32_t request_id;
    char app_id[MPCTL_ID_SIZE];
    char state[24];
    char result[24];
    char detail[80];
    bool active;
} micropython_app_status_t;

/* Task-context APIs. Strings are copied; success means queued, not running. */
int micropython_app_submit(const char *operation, const char *app_id,
    const char *path, uint32_t *request_id);
size_t micropython_app_status(micropython_app_status_t *out, size_t capacity,
    bool *ready);

/* Called only by the VM owner, before startup and after complete shutdown. */
void micropython_control_init(const char *root);
void micropython_control_shutdown(void);

#endif
