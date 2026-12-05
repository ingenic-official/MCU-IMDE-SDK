/**
 * @file msc_card.h
 * @brief Opaque card-protocol interface for MSC device publishers.
 */
#ifndef MIDDLEWARE_MSC_CARD_H
#define MIDDLEWARE_MSC_CARD_H

#include <stdint.h>
#include <common/im_error.h>
#include <im_storage_block_device.h>
#include <im_msc.h>

typedef struct msc_card_handle msc_card_t;
struct sdio_func;

typedef struct {
    error_code_t (*read)(void *context, uint64_t lba,
                         uint32_t block_count, void *buffer,
                         uint32_t *completed_blocks_out);
    error_code_t (*write)(void *context, uint64_t lba,
                          uint32_t block_count, const void *buffer,
                          uint32_t *completed_blocks_out);
    error_code_t (*erase)(void *context, uint64_t lba,
                          uint32_t block_count);
} msc_card_test_ops_t;

/**
 * Attach and enumerate the card bound to controller. Thread context only.
 * The returned object remains middleware-owned until msc_card_detach().
 */
error_code_t msc_card_attach(uint32_t controller, void *attachment,
                             msc_card_t **card_out);
/**
 * Detach from thread context after consumers are unpublished and I/O drained.
 * The pointer becomes invalid for callers when this function returns.
 */
error_code_t msc_card_detach(msc_card_t *card);

/**
 * Synchronous thread-context operations serialized by the device publisher.
 * Buffer ownership remains with the caller for the duration of each call.
 * Timeout, cancellation, and removal map to their corresponding IM_ERR code.
 */
error_code_t msc_card_get_geometry(msc_card_t *card,
                                   im_storage_block_geometry_t *geometry_out);
error_code_t msc_card_info_get(msc_card_t *card,
                               im_msc_card_info_t *info_out);
error_code_t msc_card_io_state_get(msc_card_t *card,
                                   im_msc_io_state_t *state_out);
bool msc_card_mode_supported(msc_card_t *card,
                             im_msc_speed_mode_t speed_mode);
error_code_t msc_card_switch_sd_uhs(msc_card_t *card,
                                    im_msc_speed_mode_t speed_mode,
                                    uint32_t max_frequency_hz,
                                    uint8_t bus_width);
error_code_t msc_card_sdio_function_get(
    msc_card_t *card, uint8_t function_number,
    struct sdio_func **function_out);
error_code_t msc_card_read(msc_card_t *card, uint64_t lba,
                           void *buffer, uint32_t blocks,
                           uint32_t *completed_blocks_out);
error_code_t msc_card_write(msc_card_t *card, uint64_t lba,
                            const void *buffer, uint32_t blocks,
                            uint32_t *completed_blocks_out);
error_code_t msc_card_erase(msc_card_t *card, uint64_t lba,
                            uint32_t blocks);
error_code_t msc_card_cancel(msc_card_t *card, error_code_t reason);

/* Internal firmware-test fixture; not part of the public MSC API. */
error_code_t msc_card_test_create(const im_msc_card_info_t *info,
                                  const msc_card_test_ops_t *ops,
                                  void *context, msc_card_t **card_out);
error_code_t msc_card_test_info_set(msc_card_t *card,
                                    const im_msc_card_info_t *info);
void msc_card_test_destroy(msc_card_t *card);

#endif
