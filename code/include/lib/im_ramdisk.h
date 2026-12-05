#ifndef IM_RAMDISK_H
#define IM_RAMDISK_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

struct ramdisk_block {
    char name[32];
    void *start_addr;
    void *end_addr;
    uint32_t size;
    bool owns_buffer;
};

typedef struct ramdisk_block im_ramdisk_t;

error_code_t im_ramdisk_create_heap(im_ramdisk_t **ramdisk_out,
                                    const char *name,
                                    uint32_t size);
error_code_t im_ramdisk_create_mapped(im_ramdisk_t **ramdisk_out,
                                      const char *name,
                                      void *base,
                                      uint32_t size);
error_code_t im_ramdisk_destroy(im_ramdisk_t *ramdisk);
void *im_ramdisk_base_get(const im_ramdisk_t *ramdisk);
uint32_t im_ramdisk_size_get(const im_ramdisk_t *ramdisk);
error_code_t im_ramdisk_read(const im_ramdisk_t *ramdisk,
                             uint32_t offset,
                             void *buffer,
                             uint32_t length);
error_code_t im_ramdisk_write(im_ramdisk_t *ramdisk,
                              uint32_t offset,
                              const void *buffer,
                              uint32_t length);
error_code_t im_ramdisk_erase(im_ramdisk_t *ramdisk,
                              uint32_t offset,
                              uint32_t length);

#ifdef __cplusplus
}
#endif

#endif /* IM_RAMDISK_H */
