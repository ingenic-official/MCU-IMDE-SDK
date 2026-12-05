/**
 * @file im_mtd_block.c
 * @brief NOR block-device surface of the MTD layer.
 */
#include "im_mtd_block.h"

#include "im_check.h"
#include "im_sfc_nor.h"

error_code_t im_mtd_block_attach(im_mtd_t *mtd, im_sfc_nor_t *nor)
{
    uint32_t chip_size;
    uint32_t erase_size;
    uint32_t index;
    uint32_t src_count;
    error_code_t ret;

    IM_PARAM_CHECK(mtd != NULL);
    IM_PARAM_CHECK(nor != NULL);

    if (mtd->state != IM_MTD_STATE_UNINITIALIZED) {
        return IM_ERR_ALREADY_EXISTS;
    }
    switch (nor->state) {
    case IM_SFC_NOR_STATE_READY:
        break;
    case IM_SFC_NOR_STATE_UNINITIALIZED:
        return IM_ERR_NOT_READY;
    case IM_SFC_NOR_STATE_ERROR:
        return IM_ERR_INVALID_STATE;
    default:
        return IM_ERR_BUSY;
    }

    chip_size = nor->flash_info.chip_size;
    erase_size = nor->flash_info.erase_size;
    if (erase_size == 0U) {
        return IM_ERR_INVALID_PARAM;
    }

    os_mutex_init(&mtd->lock);
    os_mutex_lock(&mtd->lock);

    mtd->type = IM_MTD_TYPE_NOR;
    mtd->device.nor = nor;
    mtd->partition_count = 0U;

    src_count = nor->partitions.num_partition_info;
    if (src_count > IM_SFC_NOR_PARTITION_MAX) {
        src_count = IM_SFC_NOR_PARTITION_MAX;
    }
    for (index = 0U; index < src_count; index++) {
        ret = im_mtd_partition_add(mtd, chip_size, erase_size,
                                   nor->partitions.partition[index].name,
                                   nor->partitions.partition[index].offset,
                                   nor->partitions.partition[index].size);
        if (ret != IM_OK) {
            os_mutex_unlock(&mtd->lock);
            os_mutex_uninit(&mtd->lock);
            return ret;
        }
    }

    mtd->state = IM_MTD_STATE_READY;
    os_mutex_unlock(&mtd->lock);

    return IM_OK;
}

static error_code_t im_mtd_block_range_check(const im_mtd_partition_t *part,
                                             uint32_t sector,
                                             uint32_t sector_count)
{
    IM_PARAM_CHECK(part != NULL);
    IM_PARAM_CHECK(part->mtd != NULL);

    if (part->mtd->state != IM_MTD_STATE_READY) {
        return IM_ERR_NOT_READY;
    }
    if (sector_count == 0U) {
        return IM_ERR_INVALID_PARAM;
    }
    if (((uint64_t)sector + sector_count) > part->sector_count) {
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

error_code_t im_mtd_block_read(const im_mtd_partition_t *part,
                               uint32_t sector,
                               void *buffer,
                               uint32_t sector_count,
                               uint32_t *count_out)
{
    im_sfc_nor_t *nor;
    error_code_t ret;

    ret = im_mtd_block_range_check(part, sector, sector_count);
    if (ret != IM_OK) {
        return ret;
    }
    IM_PARAM_CHECK(buffer != NULL);
    IM_PARAM_CHECK(count_out != NULL);

    nor = part->mtd->device.nor;
    ret = im_sfc_nor_read(nor,
                          part->offset + (sector * part->sector_size),
                          sector_count * part->sector_size,
                          (uint8_t *)buffer,
                          0U);
    *count_out = (ret == IM_OK) ? sector_count : 0U;

    return ret;
}

error_code_t im_mtd_block_write(const im_mtd_partition_t *part,
                                uint32_t sector,
                                const void *buffer,
                                uint32_t sector_count,
                                uint32_t *count_out)
{
    const uint8_t *src = buffer;
    im_sfc_nor_t *nor;
    error_code_t ret;
    uint32_t index;

    ret = im_mtd_block_range_check(part, sector, sector_count);
    if (ret != IM_OK) {
        return ret;
    }
    IM_PARAM_CHECK(buffer != NULL);
    IM_PARAM_CHECK(count_out != NULL);

    nor = part->mtd->device.nor;
    for (index = 0U; index < sector_count; index++) {
        uint32_t address = part->offset + ((sector + index) * part->sector_size);

        ret = im_sfc_nor_erase(nor, address, part->sector_size, 0U);
        if (ret != IM_OK) {
            *count_out = index;

            return ret;
        }

        ret = im_sfc_nor_write(nor,
                               address,
                               part->sector_size,
                               src + (index * part->sector_size),
                               0U);
        if (ret != IM_OK) {
            *count_out = index;

            return ret;
        }
    }

    *count_out = sector_count;

    return IM_OK;
}

error_code_t im_mtd_block_erase(const im_mtd_partition_t *part,
                                uint32_t sector,
                                uint32_t sector_count)
{
    error_code_t ret;

    ret = im_mtd_block_range_check(part, sector, sector_count);
    if (ret != IM_OK) {
        return ret;
    }

    return im_sfc_nor_erase(part->mtd->device.nor,
                            part->offset + (sector * part->sector_size),
                            sector_count * part->sector_size,
                            0U);
}

error_code_t im_mtd_block_sync(const im_mtd_partition_t *part)
{
    IM_PARAM_CHECK(part != NULL);

    return IM_OK;
}

error_code_t im_mtd_block_get_geometry(const im_mtd_partition_t *part,
                                        im_mtd_geometry_t *geometry_out)
{
    IM_PARAM_CHECK(part != NULL);
    IM_PARAM_CHECK(geometry_out != NULL);

    geometry_out->bytes_per_sector = part->sector_size;
    geometry_out->sector_count = part->sector_count;
    geometry_out->block_size = part->sector_size;

    return IM_OK;
}
