#include "lib/im_ramdisk.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define IM_RAMDISK_DEFAULT_NAME "ramdisk"

static error_code_t im_ramdisk_check_create_args(im_ramdisk_t **ramdisk_out,
                                                 uint32_t size)
{
    if ((ramdisk_out == NULL) || (size == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    *ramdisk_out = NULL;
    return IM_OK;
}

static error_code_t im_ramdisk_name_set(im_ramdisk_t *ramdisk,
                                        const char *name)
{
    const char *selected_name;
    int ret;

    selected_name = (name != NULL) ? name : IM_RAMDISK_DEFAULT_NAME;
    ret = snprintf(ramdisk->name, sizeof(ramdisk->name), "%s",
                   selected_name);
    if ((ret < 0) || ((size_t)ret >= sizeof(ramdisk->name))) {
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

static error_code_t im_ramdisk_alloc_descriptor(im_ramdisk_t **ramdisk_out,
                                                const char *name,
                                                void *base,
                                                uint32_t size,
                                                bool owns_buffer)
{
    im_ramdisk_t *ramdisk;
    error_code_t ret;

    ramdisk = (im_ramdisk_t *)malloc(sizeof(*ramdisk));
    if (ramdisk == NULL) {
        return IM_ERR_NO_MEMORY;
    }

    (void)memset(ramdisk, 0x00, sizeof(*ramdisk));
    ret = im_ramdisk_name_set(ramdisk, name);
    if (ret != IM_OK) {
        free(ramdisk);
        return ret;
    }

    ramdisk->start_addr = base;
    ramdisk->end_addr = (uint8_t *)base + size;
    ramdisk->size = size;
    ramdisk->owns_buffer = owns_buffer;

    *ramdisk_out = ramdisk;
    return IM_OK;
}

static error_code_t im_ramdisk_check_range(const im_ramdisk_t *ramdisk,
                                           uint32_t offset,
                                           uint32_t length)
{
    if (ramdisk == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (offset > ramdisk->size) {
        return IM_ERR_INVALID_PARAM;
    }

    if (length > (ramdisk->size - offset)) {
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

error_code_t im_ramdisk_create_heap(im_ramdisk_t **ramdisk_out,
                                    const char *name,
                                    uint32_t size)
{
    void *base;
    error_code_t ret;

    ret = im_ramdisk_check_create_args(ramdisk_out, size);
    if (ret != IM_OK) {
        return ret;
    }

    base = malloc(size);
    if (base == NULL) {
        return IM_ERR_NO_MEMORY;
    }

    (void)memset(base, 0x00, size);

    ret = im_ramdisk_alloc_descriptor(ramdisk_out, name, base, size, true);
    if (ret != IM_OK) {
        free(base);
    }

    return ret;
}

error_code_t im_ramdisk_create_mapped(im_ramdisk_t **ramdisk_out,
                                      const char *name,
                                      void *base,
                                      uint32_t size)
{
    error_code_t ret;

    ret = im_ramdisk_check_create_args(ramdisk_out, size);
    if (ret != IM_OK) {
        return ret;
    }

    if (base == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    return im_ramdisk_alloc_descriptor(ramdisk_out, name, base, size, false);
}

error_code_t im_ramdisk_destroy(im_ramdisk_t *ramdisk)
{
    if (ramdisk == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (ramdisk->owns_buffer && (ramdisk->start_addr != NULL)) {
        free(ramdisk->start_addr);
    }

    free(ramdisk);
    return IM_OK;
}

void *im_ramdisk_base_get(const im_ramdisk_t *ramdisk)
{
    return (ramdisk != NULL) ? ramdisk->start_addr : NULL;
}

uint32_t im_ramdisk_size_get(const im_ramdisk_t *ramdisk)
{
    return (ramdisk != NULL) ? ramdisk->size : 0U;
}

error_code_t im_ramdisk_read(const im_ramdisk_t *ramdisk,
                             uint32_t offset,
                             void *buffer,
                             uint32_t length)
{
    error_code_t ret;

    if ((buffer == NULL) && (length != 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = im_ramdisk_check_range(ramdisk, offset, length);
    if (ret != IM_OK) {
        return ret;
    }

    if (length != 0U) {
        (void)memcpy(buffer, (const uint8_t *)ramdisk->start_addr + offset,
                     length);
    }

    return IM_OK;
}

error_code_t im_ramdisk_write(im_ramdisk_t *ramdisk,
                              uint32_t offset,
                              const void *buffer,
                              uint32_t length)
{
    error_code_t ret;

    if ((buffer == NULL) && (length != 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = im_ramdisk_check_range(ramdisk, offset, length);
    if (ret != IM_OK) {
        return ret;
    }

    if (length != 0U) {
        (void)memcpy((uint8_t *)ramdisk->start_addr + offset, buffer, length);
    }

    return IM_OK;
}

error_code_t im_ramdisk_erase(im_ramdisk_t *ramdisk,
                              uint32_t offset,
                              uint32_t length)
{
    error_code_t ret;

    ret = im_ramdisk_check_range(ramdisk, offset, length);
    if (ret != IM_OK) {
        return ret;
    }

    if (length != 0U) {
        (void)memset((uint8_t *)ramdisk->start_addr + offset, 0x00, length);
    }

    return IM_OK;
}
