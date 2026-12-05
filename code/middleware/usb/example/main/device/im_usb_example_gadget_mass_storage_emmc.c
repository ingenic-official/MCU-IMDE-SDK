#include "im_config.h"
#include "../im_usb_example.h"

#if defined(CONFIG_BOARD_G32S107_FULL) && \
    defined(CONFIG_BOARD_G32S107_FULL_MSC1_EMMC) && \
    defined(CONFIG_MIDDLEWARE_MSC)
#include <inttypes.h>
#include <im_msc.h>
#include <usb/gadget_mass_storage.h>
#include "board_msc.h"
#include "board_pins.h"

#define USB_EMMC_BLOCK_SIZE 512U

static im_msc_io_claim_t *s_emmc_claim;
static uint64_t s_block_count;
static bool s_core_ready;
static bool s_gadget_active;

static const struct gadget_id s_usb_id = {
    .vendor_id = 0x0525,
    .product_id = 0xa4a5,
};

static bool fsg_range_is_valid(const void *buf, int count, u64 pos)
{
    uint64_t lba = pos / USB_EMMC_BLOCK_SIZE;

    return s_emmc_claim != NULL && buf != NULL && count > 0 &&
           pos % USB_EMMC_BLOCK_SIZE == 0U &&
           (uint32_t)count % USB_EMMC_BLOCK_SIZE == 0U &&
           lba < s_block_count &&
           (uint32_t)count / USB_EMMC_BLOCK_SIZE <= s_block_count - lba;
}

static int fsg_read_callback(void *buf, int count, u64 pos)
{
    uint32_t completed = 0U;
    error_code_t ret;

    if (!fsg_range_is_valid(buf, count, pos)) {
        return -IM_ERR_INVALID_PARAM;
    }

    ret = im_msc_io_claim_read(s_emmc_claim, pos / USB_EMMC_BLOCK_SIZE,
                               (uint32_t)count / USB_EMMC_BLOCK_SIZE,
                               buf, &completed);
    if (ret != IM_OK && completed == 0U) {
        return -(int)ret;
    }
    return (int)(completed * USB_EMMC_BLOCK_SIZE);
}

static int fsg_write_callback(const void *buf, int count, u64 pos)
{
    uint32_t completed = 0U;
    error_code_t ret;

    if (!fsg_range_is_valid(buf, count, pos)) {
        return -IM_ERR_INVALID_PARAM;
    }

    ret = im_msc_io_claim_write(s_emmc_claim, pos / USB_EMMC_BLOCK_SIZE,
                                (uint32_t)count / USB_EMMC_BLOCK_SIZE,
                                buf, &completed);
    if (ret != IM_OK && completed == 0U) {
        return -(int)ret;
    }
    return (int)(completed * USB_EMMC_BLOCK_SIZE);
}

static struct fsg_lun_config s_mass_storage_lun_config = {
    .read_callback = fsg_read_callback,
    .write_callback = fsg_write_callback,
    .ro = 0,
    .removable = 1,
    .cdrom = 0,
    .block_size = USB_EMMC_BLOCK_SIZE,
};

static struct fsg_config s_mass_storage_config = {
    .nluns = 1,
    .luns = &s_mass_storage_lun_config,
};

error_code_t im_usb_example_gadget_mass_storage_emmc_run(void)
{
    im_msc_device_t *device;
    im_msc_device_config_t config;
    im_msc_card_info_t info;
    error_code_t ret;

    if (s_emmc_claim != NULL) {
        return IM_ERR_BUSY;
    }

    ret = board_msc_register_devices();
    if (ret != IM_OK) {
        return ret;
    }
    device = im_msc_device_get(BOARD_MSC_CONTROLLER);

    if (device == NULL) {
        return IM_ERR_NO_DEVICE;
    }

    ret = im_msc_device_registered_config_get(BOARD_MSC_CONTROLLER, &config);
    if (ret != IM_OK) {
        return ret;
    }
    if (config.type != IM_MSC_DEVICE_EMMC) {
        return IM_ERR_UNSUPPORTED;
    }

    ret = im_msc_card_info_get(device, &info);
    if (ret == IM_ERR_NOT_READY) {
        ret = im_msc_device_start(BOARD_MSC_CONTROLLER);
    }
    if (ret != IM_OK) {
        return ret;
    }

    /* Hold exclusive access while USB serves the host. DFS must be unmounted. */
    ret = im_msc_device_io_claim_acquire(device, &s_emmc_claim);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_msc_io_claim_card_info_get(s_emmc_claim, &info);
    if (ret != IM_OK) {
        goto release_claim;
    }
    if (info.type != MSC_CARD_EMMC || info.block_size != USB_EMMC_BLOCK_SIZE ||
        info.block_count == 0U) {
        ret = IM_ERR_UNSUPPORTED;
        goto release_claim;
    }

    s_block_count = info.block_count;
    s_mass_storage_lun_config.num_sectors = s_block_count;
    s_mass_storage_lun_config.ro = info.read_only;
    printf("eMMC USB disk: MSC%u block=%u sectors=%" PRIu64 "\n",
           BOARD_MSC_CONTROLLER, USB_EMMC_BLOCK_SIZE, s_block_count);

    if (!s_core_ready) {
        if (usb_core_init() != 0) {
            ret = IM_ERR_NOT_READY;
            goto release_claim;
        }
        s_core_ready = true;
    }

    if (gadget_mass_storage_init(&s_usb_id, &s_mass_storage_config) != 0) {
        usb_core_exit();
        s_core_ready = false;
        ret = IM_ERR_NOT_READY;
        goto release_claim;
    }
    s_gadget_active = true;
    return IM_OK;

release_claim:
    (void)im_msc_io_claim_release(s_emmc_claim);
    s_emmc_claim = NULL;
    s_block_count = 0U;
    return ret;
}

error_code_t im_usb_example_gadget_mass_storage_emmc_stop(void)
{
    error_code_t ret;

    if (s_gadget_active) {
        if (gadget_mass_storage_cleanup() != 0) {
            return IM_ERR_BUSY;
        }
        s_gadget_active = false;
    }
    if (s_emmc_claim == NULL) {
        return IM_OK;
    }
    ret = im_msc_io_claim_release(s_emmc_claim);
    if (ret == IM_OK) {
        s_emmc_claim = NULL;
        s_block_count = 0U;
    }
    return ret;
}

#else
error_code_t im_usb_example_gadget_mass_storage_emmc_run(void)
{
    IM_LOGE("USB gadget mass storage eMMC example not supported");
    return IM_ERR_UNSUPPORTED;
}
#endif
