/**
 * @file im_mtd.c
 * @brief MTD object lifecycle, partition normalization and table management.
 */
#include "im_mtd.h"

#include "im_check.h"
#include "im_log.h"

#include <string.h>

error_code_t im_mtd_partition_add(im_mtd_t *mtd,
                                  uint32_t chip_bytes,
                                  uint32_t erase_size,
                                  const char *name,
                                  uint32_t offset,
                                  uint32_t size)
{
    im_mtd_partition_t *dst;
    uint32_t accepted;

    IM_PARAM_CHECK(mtd != NULL);
    IM_PARAM_CHECK(name != NULL);
    if (mtd->state != IM_MTD_STATE_UNINITIALIZED) {
        return IM_ERR_ALREADY_EXISTS;
    }
    if (erase_size == 0U) {
        return IM_ERR_INVALID_PARAM;
    }
    if (mtd->partition_count >= IM_MTD_PARTITION_MAX) {
        return IM_OK;
    }
    if ((size == 0U) || (name[0] == '\0')) {
        return IM_OK;
    }
    /* Legacy burner format: -1 means the partition extends to chip end. */
    if (size == 0xFFFFFFFFU) {
        if (offset >= chip_bytes) {
            return IM_OK;
        }
        size = chip_bytes - offset;
    }
    if ((offset > chip_bytes) || (size > (chip_bytes - offset))) {
        return IM_OK;
    }
    if (((offset % erase_size) != 0U) || ((size % erase_size) != 0U)) {
        return IM_OK;
    }
    for (accepted = 0U; accepted < mtd->partition_count; accepted++) {
        const im_mtd_partition_t *prev = &mtd->partition[accepted];

        if ((offset < (prev->offset + prev->size)) &&
            (prev->offset < (offset + size))) {
            IM_LOGW("mtd: skip overlapping partition %s (0x%x, 0x%x)",
                    name, (unsigned int)offset, (unsigned int)size);
            return IM_OK;
        }
    }

    dst = &mtd->partition[mtd->partition_count];
    dst->mtd = mtd;
    (void)strncpy(dst->name, name, sizeof(dst->name) - 1U);
    dst->name[sizeof(dst->name) - 1U] = '\0';
    dst->offset = offset;
    dst->size = size;
    dst->sector_size = erase_size;
    dst->sector_count = size / erase_size;
    mtd->partition_count++;

    return IM_OK;
}

error_code_t im_mtd_detach(im_mtd_t *mtd)
{
    uint32_t index;

    IM_PARAM_CHECK(mtd != NULL);

    if (mtd->state == IM_MTD_STATE_UNINITIALIZED) {
        return IM_OK;
    }

    os_mutex_lock(&mtd->lock);
    mtd->device.nor = NULL;
    mtd->device.nand = NULL;
    for (index = 0U; index < IM_MTD_PARTITION_MAX; index++) {
        mtd->partition[index] = (im_mtd_partition_t){0};
    }
    mtd->partition_count = 0U;
    mtd->state = IM_MTD_STATE_UNINITIALIZED;
    os_mutex_unlock(&mtd->lock);
    os_mutex_uninit(&mtd->lock);

    return IM_OK;
}

im_mtd_state_t im_mtd_get_state(const im_mtd_t *mtd)
{
    return (mtd != NULL) ? (im_mtd_state_t)mtd->state
                         : IM_MTD_STATE_UNINITIALIZED;
}

error_code_t im_mtd_partition_count(im_mtd_t *mtd, uint32_t *count_out)
{
    IM_PARAM_CHECK(mtd != NULL);
    IM_PARAM_CHECK(count_out != NULL);

    if (mtd->state != IM_MTD_STATE_READY) {
        return IM_ERR_NOT_READY;
    }

    *count_out = mtd->partition_count;

    return IM_OK;
}

error_code_t im_mtd_partition_get(im_mtd_t *mtd,
                                  uint32_t index,
                                  const im_mtd_partition_t **part_out)
{
    IM_PARAM_CHECK(mtd != NULL);
    IM_PARAM_CHECK(part_out != NULL);

    if (mtd->state != IM_MTD_STATE_READY) {
        return IM_ERR_NOT_READY;
    }
    if (index >= mtd->partition_count) {
        return IM_ERR_NOT_FOUND;
    }

    *part_out = &mtd->partition[index];

    return IM_OK;
}

error_code_t im_mtd_partition_find(im_mtd_t *mtd,
                                   const char *name,
                                   const im_mtd_partition_t **part_out)
{
    uint32_t index;

    IM_PARAM_CHECK(mtd != NULL);
    IM_PARAM_CHECK(name != NULL);
    IM_PARAM_CHECK(part_out != NULL);

    if (mtd->state != IM_MTD_STATE_READY) {
        return IM_ERR_NOT_READY;
    }

    for (index = 0U; index < mtd->partition_count; index++) {
        if (strcmp(mtd->partition[index].name, name) == 0) {
            *part_out = &mtd->partition[index];

            return IM_OK;
        }
    }

    return IM_ERR_NOT_FOUND;
}
