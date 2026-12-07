/**
 * @file im_mtd_nand_device.c
 * @brief DFS MTD-class devices backed by SPI NAND partitions.
 */
#include <im_mtd_nand_device.h>

#include <im_check.h>
#include <im_log.h>

#include <stdlib.h>

static int im_mtd_nand_device_init(device_t dev)
{
    (void)dev;

    return 0;
}

static int im_mtd_nand_device_open(device_t dev, uint16_t oflag)
{
    (void)dev;
    (void)oflag;

    return 0;
}

static int im_mtd_nand_device_close(device_t dev)
{
    (void)dev;

    return 0;
}

static error_code_t im_mtd_nand_device_read(device_t dev,
                                         uint64_t pos,
                                         void *buffer,
                                         uint32_t size,
                                         uint32_t *read_count_out)
{
    (void)dev;
    (void)pos;
    (void)buffer;
    (void)size;
    if (read_count_out != NULL) {
        *read_count_out = 0U;
    }

    return IM_ERR_UNSUPPORTED;
}

static error_code_t im_mtd_nand_device_write(device_t dev,
                                          uint64_t pos,
                                          const void *buffer,
                                          uint32_t size,
                                          uint32_t *write_count_out)
{
    (void)dev;
    (void)pos;
    (void)buffer;
    (void)size;
    if (write_count_out != NULL) {
        *write_count_out = 0U;
    }

    return IM_ERR_UNSUPPORTED;
}

static int im_mtd_nand_device_control(device_t dev, uint8_t cmd, void *args)
{
    (void)dev;
    (void)cmd;
    (void)args;

    return 0;
}

error_code_t im_mtd_nand_device_register(const char *name,
                                        im_mtd_t *mtd,
                                        uint32_t partition_index)
{
    im_mtd_nand_device_t *mtd_dev;
    error_code_t ret;

    if ((name == NULL) || (mtd == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (im_mtd_get_state(mtd) != IM_MTD_STATE_READY) {
        return IM_ERR_NOT_READY;
    }
    if (mtd->type != IM_MTD_TYPE_NAND) {
        return IM_ERR_INVALID_STATE;
    }
    if (partition_index >= mtd->partition_count) {
        return IM_ERR_INVALID_PARAM;
    }

    mtd_dev = (im_mtd_nand_device_t *)malloc(sizeof(*mtd_dev));
    if (mtd_dev == NULL) {
        return IM_ERR_NO_MEMORY;
    }

    mtd_dev->mtd = mtd;
    mtd_dev->partition_index = partition_index;
    mtd_dev->parent.name = name;
    mtd_dev->parent.type = Device_Class_MTD;
    mtd_dev->parent.init = im_mtd_nand_device_init;
    mtd_dev->parent.open = im_mtd_nand_device_open;
    mtd_dev->parent.read = im_mtd_nand_device_read;
    mtd_dev->parent.write = im_mtd_nand_device_write;
    mtd_dev->parent.close = im_mtd_nand_device_close;
    mtd_dev->parent.control = im_mtd_nand_device_control;
    /* YAFFS mounts through this device but performs all data transfers via
     * the MTD raw surface, so read()/write() are intentionally unsupported. */
    mtd_dev->parent.flag = IM_DEVICE_FLAG_RDWR | IM_DEVICE_FLAG_STANDALONE;
    mtd_dev->parent.user_data = NULL;

    ret = device_register(&mtd_dev->parent);
    if (ret != IM_OK) {
        free(mtd_dev);
    }

    return (ret == IM_OK) ? IM_OK : (error_code_t)ret;
}

error_code_t im_mtd_nand_device_unregister(const char *name)
{
    device_t dev;

    if (name == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    dev = device_find(name);
    if (dev == NULL) {
        IM_LOGW("mtd nand device %s not found", name);
        return IM_ERR_NOT_FOUND;
    }

    device_unregister(dev);
    free(dev);

    return IM_OK;
}

/* The rollback set is a bit per partition index, so a device that another
 * caller registered before this one is never mistaken for ours. */
_Static_assert(IM_MTD_PARTITION_MAX <= 16U,
               "rollback bitmap must hold one bit per partition");

static void im_mtd_nand_devices_rollback(im_mtd_t *mtd, uint16_t created)
{
    uint32_t index;

    for (index = 0U; index < mtd->partition_count; index++) {
        if ((created & (uint16_t)(1U << index)) == 0U) {
            continue;
        }

        (void)im_mtd_nand_device_unregister(mtd->partition[index].name);
    }
}

error_code_t im_mtd_nand_devices_register(im_mtd_t *mtd)
{
    error_code_t ret = IM_OK;
    uint16_t created = 0U;
    uint32_t index;

    IM_PARAM_CHECK(mtd != NULL);

    if (mtd->state != IM_MTD_STATE_READY) {
        return IM_ERR_NOT_READY;
    }

    for (index = 0U; index < mtd->partition_count; index++) {
        if (device_find(mtd->partition[index].name) != NULL) {
            continue;
        }

        ret = im_mtd_nand_device_register(mtd->partition[index].name,
                                          mtd, index);
        if (ret != IM_OK) {
            break;
        }
        created |= (uint16_t)(1U << index);
    }

    if (ret != IM_OK) {
        im_mtd_nand_devices_rollback(mtd, created);
    }

    return ret;
}
