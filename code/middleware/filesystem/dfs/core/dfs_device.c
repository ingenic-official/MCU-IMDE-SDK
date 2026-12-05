#include <string.h>

#include "im_check.h"
#include "im_log.h"
#include "os/os.h"

#include "dfs_device.h"

static struct list_head dev_list;
static struct mutex dev_list_lock;

void dfs_device_init(void)
{
    INIT_LIST_HEAD(&dev_list);
    os_mutex_init(&dev_list_lock);
}

struct list_head *get_device_list(void)
{
    return &dev_list;
}

static device_t device_find_locked(const char *name)
{
    struct device *dev = NULL;
    struct list_head *pos;

    if (name == NULL) {
        return NULL;
    }

    list_for_each(pos, &dev_list) {
        dev = list_entry(pos, struct device, link);
        if (strcmp(name, dev->name) == 0) {
            break;
        }

        dev = NULL;
    }

    return dev;
}

device_t device_find(const char *name)
{
    device_t dev;

    if (name == NULL) {
        return NULL;
    }

    os_mutex_lock(&dev_list_lock);
    dev = device_find_locked(name);
    os_mutex_unlock(&dev_list_lock);

    return dev;
}

int device_register(device_t dev)
{
    if ((dev == NULL) || (dev->name == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    os_mutex_lock(&dev_list_lock);

    if (device_find_locked(dev->name) != NULL) {
        os_mutex_unlock(&dev_list_lock);
        IM_LOGW("device %s already exists, skip registration", dev->name);
        return IM_ERR_ALREADY_EXISTS;
    }

    dev->ref_count = 0;
    list_add_tail(&dev->link, &dev_list);

    os_mutex_unlock(&dev_list_lock);

    return IM_OK;
}

int device_unregister(device_t dev)
{
    if ((dev == NULL) || (dev->name == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    os_mutex_lock(&dev_list_lock);

    if (device_find_locked(dev->name) != dev) {
        IM_LOGE("device is not registered");
        os_mutex_unlock(&dev_list_lock);
        return IM_ERR_NOT_FOUND;
    }

    if (dev->ref_count) {
        IM_LOGW("device is still opened while unregister");
    }

    list_del(&dev->link);

    os_mutex_unlock(&dev_list_lock);

    return IM_OK;
}

error_code_t device_ref_count_get(device_t dev, uint32_t *count_out)
{
    if (dev == NULL || count_out == NULL)
        return IM_ERR_INVALID_PARAM;
    os_mutex_lock(&dev_list_lock);
    *count_out = dev->ref_count;
    os_mutex_unlock(&dev_list_lock);
    return IM_OK;
}

int device_open(device_t dev, uint16_t oflag)
{
    int ret = IM_OK;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    os_mutex_lock(&dev_list_lock);

    if (dev->ref_count++ == 0) {
        ret = dev->open(dev, oflag);
    }

    if (ret != IM_OK) {
        dev->ref_count--;
    }

    os_mutex_unlock(&dev_list_lock);

    return ret;
}

int device_close(device_t dev)
{
    int ret = IM_OK;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    os_mutex_lock(&dev_list_lock);

    if (dev->ref_count == 0U) {
        os_mutex_unlock(&dev_list_lock);
        return IM_ERR_INVALID_PARAM;
    }

    if (--dev->ref_count == 0) {
        ret = dev->close(dev);
    }

    os_mutex_unlock(&dev_list_lock);

    return ret;
}

error_code_t device_read(device_t dev, uint64_t pos, void *buffer,
                         uint32_t size, uint32_t *read_count_out)
{
    if ((dev == NULL) || (read_count_out == NULL) ||
        ((buffer == NULL) && (size != 0U))) {
        return IM_ERR_INVALID_PARAM;
    }

    *read_count_out = 0U;

    if (!dev->ref_count) {
        return IM_ERR_INVALID_PARAM;
    }

    if (dev->read) {
        return dev->read(dev, pos, buffer, size, read_count_out);
    } else {
        return IM_ERR_NO_DEVICE;
    }
}

error_code_t device_write(device_t dev, uint64_t pos, const void *buffer,
                          uint32_t size, uint32_t *write_count_out)
{
    if ((dev == NULL) || (write_count_out == NULL) ||
        ((buffer == NULL) && (size != 0U))) {
        return IM_ERR_INVALID_PARAM;
    }

    *write_count_out = 0U;

    if (!dev->ref_count) {
        return IM_ERR_INVALID_PARAM;
    }

    if (dev->write) {
        return dev->write(dev, pos, buffer, size, write_count_out);
    } else {
        return IM_ERR_NO_DEVICE;
    }
}

int  device_control(device_t dev, uint8_t cmd, void *arg)
{
    if (dev == NULL) {
        return -IM_ERR_INVALID_PARAM;
    }

    if (!dev->ref_count) {
        return -IM_ERR_INVALID_PARAM;
    }

    if (dev->control) {
        return dev->control(dev, cmd, arg);
    } else {
        return -IM_ERR_NO_DEVICE;
    }
}
