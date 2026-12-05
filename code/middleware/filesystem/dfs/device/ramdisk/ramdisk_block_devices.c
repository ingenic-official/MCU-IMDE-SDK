#include <dfs_device.h>
#include <ramdisk_device_driver.h>

/*
 * Generic Device Interface
 */
static int _block_device_init(device_t dev)
{
    (void)dev;

    return 0;
}

static int _block_device_open(device_t dev, uint16_t oflag)
{
    (void)dev;
    (void)oflag;

    return 0;
}

static int _block_device_close(device_t dev)
{
    (void)dev;

    return 0;
}

static error_code_t _block_device_read(device_t dev, uint64_t pos, void *buffer,
                                       uint32_t size, uint32_t *read_count_out)
{
    (void)dev;
    (void)pos;
    (void)buffer;

    *read_count_out = size;
    return IM_OK;
}

static error_code_t _block_device_write(device_t dev, uint64_t pos,
                                        const void *buffer, uint32_t size,
                                        uint32_t *write_count_out)
{
    (void)dev;
    (void)pos;
    (void)buffer;

    *write_count_out = size;
    return IM_OK;
}

static int _block_device_control(device_t dev, uint8_t cmd, void *args)
{
    (void)dev;
    (void)cmd;
    (void)args;

    return 0;
}

static bool ramdisk_block_device_has_ops(const ramdisk_block_device_t *device)
{
    return (device != NULL) &&
           (device->ops != NULL) &&
           (device->ops->read != NULL) &&
           (device->ops->write != NULL) &&
           (device->ops->erase_block != NULL);
}


long ramdisk_block_register_device(const char *name, ramdisk_block_device_t *device)
{
    device_t dev;

    dev = (device_t)device;
    if ((name == NULL) || !ramdisk_block_device_has_ops(device)) {
        return -IM_ERR_INVALID_PARAM;
    }

    /* set device class and generic device interface */
    dev->name        = name;
    dev->type        = Device_Class_Block;

    dev->init        = _block_device_init;
    dev->open        = _block_device_open;
    dev->read        = _block_device_read;
    dev->write       = _block_device_write;
    dev->close       = _block_device_close;
    dev->control     = _block_device_control;

    dev->flag        = IM_DEVICE_FLAG_RDWR | IM_DEVICE_FLAG_STANDALONE;

    /* register to device system */
    return device_register(dev);
}

long ramdisk_block_unregister_device(ramdisk_block_device_t *device)
{
    device_t dev;

    dev = (device_t)device;
    if (dev == NULL) {
        return -IM_ERR_INVALID_PARAM;
    }

    /* unregister to device system */
    return device_unregister(dev);
}
