/**
 * @file im_msc.h
 * @brief G32S10 MSC middleware public API.
 */
#ifndef IM_MSC_H
#define IM_MSC_H

#include <stdbool.h>
#include <stdint.h>
#include <common/im_error.h>
#include <drivers/imsis/im_gpio.h>
#include <drivers/g32s10/msc/hal_msc.h>
#include <im_storage_block_device.h>
#include <im_msc_device.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct im_msc_blk im_msc_blk_t;
typedef struct im_msc_io_claim im_msc_io_claim_t;
typedef struct im_msc_consumer_guard_registration
    im_msc_consumer_guard_registration_t;

typedef enum {
    MSC_CARD_NONE = 0,
    MSC_CARD_EMMC,
    MSC_CARD_SD,
    MSC_CARD_SDIO,
} msc_card_type_t;

typedef struct {
    msc_card_type_t type;
    uint32_t block_size;
    uint64_t block_count;
    bool read_only;
    bool erased_byte_valid;
    uint8_t erased_byte;
    uint32_t raw_cid[4];
} im_msc_card_info_t;

typedef struct {
    im_storage_block_geometry_t geometry;
    bool available;
    bool partition;
} im_msc_blk_info_t;

typedef enum {
    IM_MSC_EVENT_AVAILABLE = 0,
    IM_MSC_EVENT_REMOVING,
    IM_MSC_EVENT_REMOVED,
} im_msc_event_t;

typedef void (*im_msc_event_cb_t)(im_msc_device_t *device,
                                  im_msc_event_t event,
                                  im_msc_blk_t *blk,
                                  void *ctx);

typedef struct {
    const char *name;
    error_code_t (*acquire)(void *context, uint32_t ctrl_id,
                            void **hold_out);
    void (*release)(void *context, void *hold);
} im_msc_consumer_guard_ops_t;

error_code_t im_msc_card_info_get(im_msc_device_t *device,
                                  im_msc_card_info_t *info_out);

error_code_t im_msc_blk_get(im_msc_device_t *device, im_msc_blk_t **blk_out);
error_code_t im_msc_part_get(im_msc_device_t *device, uint32_t idx,
                             im_msc_blk_t **part_out);
error_code_t im_msc_blk_info_get(im_msc_blk_t *blk,
                                 im_msc_blk_info_t *info_out);
error_code_t im_msc_blk_read(im_msc_blk_t *blk, uint64_t start,
                             uint32_t cnt, void *buf,
                             uint32_t *completed_blocks_out);
error_code_t im_msc_blk_write(im_msc_blk_t *blk, uint64_t start,
                              uint32_t cnt, const void *buf,
                              uint32_t *completed_blocks_out);
error_code_t im_msc_blk_erase(im_msc_blk_t *blk, uint64_t start,
                              uint32_t cnt);

error_code_t im_msc_device_io_claim_acquire(
    im_msc_device_t *device, im_msc_io_claim_t **claim_out);
error_code_t im_msc_io_claim_release(im_msc_io_claim_t *claim);
error_code_t im_msc_io_claim_card_info_get(
    im_msc_io_claim_t *claim, im_msc_card_info_t *info_out);
error_code_t im_msc_io_claim_read(
    im_msc_io_claim_t *claim, uint64_t lba, uint32_t block_count,
    void *buffer, uint32_t *completed_blocks_out);
error_code_t im_msc_io_claim_write(
    im_msc_io_claim_t *claim, uint64_t lba, uint32_t block_count,
    const void *buffer, uint32_t *completed_blocks_out);
error_code_t im_msc_io_claim_erase(
    im_msc_io_claim_t *claim, uint64_t lba, uint32_t block_count);

error_code_t im_msc_consumer_guard_register(
    const im_msc_consumer_guard_ops_t *ops, void *context,
    im_msc_consumer_guard_registration_t **registration_out);
error_code_t im_msc_consumer_guard_unregister(
    im_msc_consumer_guard_registration_t *registration);
error_code_t im_msc_device_consumer_access_check(im_msc_device_t *device);

/**
 * @brief Register for card media state changes.
 * @note Callbacks run synchronously from the MSC device start/stop path in
 *       task context, not from a hard interrupt handler.
 */
error_code_t im_msc_event_register(im_msc_event_cb_t cb, void *ctx);
error_code_t im_msc_event_unregister(im_msc_event_cb_t cb, void *ctx);

#ifdef __cplusplus
}
#endif

#endif
