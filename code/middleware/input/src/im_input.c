/**
 * @file im_input.c
 * @brief Chip-independent input event framework implementation.
 */
#include "im_input.h"

#include <stdlib.h>
#include <string.h>

#include "critical_thread_cond.h"
#include "im_time.h"
#include "lib/im_list.h"
#include "os/os.h"

struct im_input_device {
    struct list_head link;
    critical_thread_cond_t wait;
    char *name;
    im_input_event_t *events;
    uint32_t event_capacity;
    uint32_t write_index;
    uint32_t open_count;
    bool is_registered;
    bool is_freed;
};

struct im_input_handle {
    im_input_device_t *device;
    uint32_t read_index;
    bool read_in_progress;
};

static LIST_HEAD(s_input_device_list);
static struct mutex s_input_list_lock =
    __MUTEX_INITIALIZER(s_input_list_lock);

static im_input_device_t *im_input_find_device(const char *name)
{
    struct list_head *pos;
    im_input_device_t *device;

    if (name == NULL) {
        return NULL;
    }

    list_for_each(pos, &s_input_device_list) {
        device = container_of(pos, im_input_device_t, link);
        if (device->is_registered &&
            (strcmp(name, device->name) == 0)) {
            return device;
        }
    }

    return NULL;
}

/*
 * The FIFO keeps the last event_capacity events globally. A reader cursor
 * may fall behind the global write cursor; clamp such cursors before reading
 * so a lagging reader cannot consume a slot that was already overwritten.
 */
static uint32_t im_input_reader_clamp(im_input_device_t *device,
                                      uint32_t read_index)
{
    if (device->write_index > device->event_capacity) {
        uint32_t oldest_index =
            device->write_index - device->event_capacity;

        if (read_index < oldest_index) {
            return oldest_index;
        }
    }

    return read_index;
}

error_code_t im_input_device_register(im_input_device_t **device_out,
                                      const char *name,
                                      uint32_t event_capacity)
{
    im_input_device_t *device;
    size_t name_len;
    error_code_t ret = IM_OK;

    if ((device_out == NULL) || (name == NULL) || (name[0] == '\0')) {
        return IM_ERR_INVALID_PARAM;
    }

    if (event_capacity == 0U) {
        event_capacity = IM_INPUT_DEFAULT_EVENT_CAPACITY;
    }

    name_len = strlen(name) + 1U;
    device = (im_input_device_t *)malloc(sizeof(*device) +
                                         (sizeof(im_input_event_t) *
                                          event_capacity) +
                                         name_len);
    if (device == NULL) {
        return IM_ERR_NO_MEMORY;
    }

    memset(device, 0, sizeof(*device));
    device->events = (im_input_event_t *)(device + 1);
    device->name = (char *)(device->events + event_capacity);
    device->event_capacity = event_capacity;
    device->write_index = 0U;
    device->open_count = 0U;
    device->is_registered = false;
    device->is_freed = false;
    strcpy(device->name, name);

    os_critical_thread_cond_init(&device->wait);

    os_mutex_lock(&s_input_list_lock);
    if (im_input_find_device(name) != NULL) {
        ret = IM_ERR_ALREADY_EXISTS;
    } else {
        list_add_tail(&device->link, &s_input_device_list);
        device->is_registered = true;
        *device_out = device;
    }
    os_mutex_unlock(&s_input_list_lock);

    if (ret != IM_OK) {
        os_critical_thread_cond_uninit(&device->wait);
        free(device);
    }

    return ret;
}

error_code_t im_input_device_unregister(im_input_device_t *device)
{
    bool free_device = false;

    if (device == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    os_mutex_lock(&s_input_list_lock);
    if (!device->is_registered) {
        os_mutex_unlock(&s_input_list_lock);
        return IM_ERR_NOT_READY;
    }

    list_del(&device->link);

    /*
     * Flip the registered flag and decide deferred/free ownership inside one
     * critical section so an in-flight im_input_event_report() either sees
     * is_registered and finishes before this point, or observes NO_DEVICE and
     * never touches the object again.
     */
    os_enter_critical();
    device->is_registered = false;
    device->is_freed = true;
    if (device->open_count == 0U) {
        free_device = true;
    }
    os_critical_thread_cond_broadcast(&device->wait);
    os_exit_critical();

    os_mutex_unlock(&s_input_list_lock);

    if (free_device) {
        os_critical_thread_cond_uninit(&device->wait);
        free(device);
    }

    return IM_OK;
}

error_code_t im_input_event_report(im_input_device_t *device,
                                   const im_input_event_t *event)
{
    uint32_t write_index;
    im_input_event_t *slot;

    if ((device == NULL) || (event == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    os_enter_critical();

    if (!device->is_registered) {
        os_exit_critical();
        return IM_ERR_NO_DEVICE;
    }

    write_index = device->write_index;
    slot = &device->events[write_index % device->event_capacity];
    memcpy(slot, event, sizeof(*slot));
    slot->timestamp_us = sys_time_get_us();
    device->write_index = write_index + 1U;

    os_critical_thread_cond_broadcast(&device->wait);

    os_exit_critical();

    return IM_OK;
}

im_input_handle_t *im_input_open(const char *name)
{
    im_input_handle_t *handle;
    im_input_device_t *device;

    if (name == NULL) {
        return NULL;
    }

    os_mutex_lock(&s_input_list_lock);
    device = im_input_find_device(name);
    if (device == NULL) {
        os_mutex_unlock(&s_input_list_lock);
        return NULL;
    }

    handle = (im_input_handle_t *)malloc(sizeof(*handle));
    if (handle == NULL) {
        os_mutex_unlock(&s_input_list_lock);
        return NULL;
    }

    memset(handle, 0, sizeof(*handle));
    handle->device = device;

    os_enter_critical();
    handle->read_index = device->write_index;
    device->open_count++;
    os_exit_critical();

    os_mutex_unlock(&s_input_list_lock);
    return handle;
}

error_code_t im_input_read(im_input_handle_t *handle,
                           im_input_event_t *event_out,
                           uint32_t timeout_ms)
{
    im_input_device_t *device;
    uint32_t read_index;
    error_code_t ret = IM_OK;

    if ((handle == NULL) || (event_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    device = handle->device;

    os_enter_critical();

    if (handle->read_in_progress) {
        os_exit_critical();
        return IM_ERR_BUSY;
    }
    handle->read_in_progress = true;

    if (!device->is_registered) {
        ret = IM_ERR_NO_DEVICE;
        goto out;
    }

    read_index = im_input_reader_clamp(device, handle->read_index);

    if (read_index == device->write_index) {
        if (timeout_ms == 0U) {
            ret = IM_ERR_TIMEOUT;
            goto out;
        }

        if (timeout_ms == IM_INPUT_TIMEOUT_INFINITE) {
            os_critical_thread_cond_wait(&device->wait);
        } else if (os_critical_thread_cond_wait_timeout(&device->wait,
                                                     timeout_ms) != 0) {
            ret = IM_ERR_TIMEOUT;
            goto out;
        }

        if (!device->is_registered) {
            ret = IM_ERR_NO_DEVICE;
            goto out;
        }

        read_index = im_input_reader_clamp(device, handle->read_index);
        if (read_index == device->write_index) {
            ret = IM_ERR_TIMEOUT;
            goto out;
        }
    }

    memcpy(event_out, &device->events[read_index % device->event_capacity], sizeof(*event_out));
    handle->read_index = read_index + 1U;

out:
    handle->read_in_progress = false;
    os_exit_critical();
    return ret;
}

error_code_t im_input_close(im_input_handle_t *handle)
{
    im_input_device_t *device;
    bool free_device = false;

    if (handle == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    device = handle->device;

    os_enter_critical();
    if (handle->read_in_progress) {
        os_exit_critical();
        return IM_ERR_BUSY;
    }

    if (device->open_count == 0U) {
        os_exit_critical();
        return IM_ERR_NOT_READY;
    }

    device->open_count--;
    if (!device->is_registered && device->is_freed &&
        (device->open_count == 0U)) {
        free_device = true;
    }
    os_exit_critical();

    free(handle);

    if (free_device) {
        os_critical_thread_cond_uninit(&device->wait);
        free(device);
    }

    return IM_OK;
}
