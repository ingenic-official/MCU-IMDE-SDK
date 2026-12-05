#ifndef IM_MSC_DEVICE_INTERNAL_H
#define IM_MSC_DEVICE_INTERNAL_H

#include <im_msc_device.h>
#include <os/os.h>
#include <drivers/imsis/im_hrtimer.h>
#include "msc_attachment.h"
#include "msc_card.h"
#include <im_storage_block_device.h>
#include <im_storage_partition_map.h>

struct im_msc_io_claim;

struct im_msc_blk {
    im_storage_block_device_t *device;
    im_msc_device_t *msc_device;
    bool partition;
};

struct im_msc_device {
    uint32_t ctrl_id;
    im_msc_device_config_t registered_config;
    im_msc_device_config_t runtime_config;
    msc_bus_pins_t bus_pins;
    im_msc_device_state_t state;
    im_msc_media_state_t media_state;
    struct mutex detect_lock;
    thread_cond_t detect_cond;
    os_hrtimer_t detect_timer;
    bool detect_stop;
    thread_ptr_t detect_thread;
    bool power_initialized;
    bool reset_initialized;
    bool voltage_initialized;
    bool detect_initialized;
    bool detect_sync_initialized;
    bool detect_timer_initialized;
    bool detect_irq_registered;
    bool detect_irq_enabled;
    struct msc_attachment attachment;
    msc_card_t *card;
    im_storage_block_device_t block_device;
    char block_name[16];
    struct im_msc_blk parent;
    struct im_msc_blk parts[IM_STORAGE_PARTITION_MAP_CAPACITY];
    struct mutex lock;
    struct mutex io_lock;
    struct im_msc_io_claim *volatile io_claim;
    bool unregistering;
};

void im_msc_core_device_prepare(im_msc_device_t *device);
error_code_t im_msc_media_start(im_msc_device_t *device);
error_code_t im_msc_media_stop(im_msc_device_t *device);
bool im_msc_host_capabilities_build(
    const im_msc_device_config_t *config, uint32_t *capacity,
    uint32_t *capacity2);
error_code_t im_msc_device_test_mode_supported(
    uint32_t ctrl_id, im_msc_speed_mode_t speed_mode, bool *supported_out);
error_code_t im_msc_device_root_io_access_check(
    const im_msc_device_t *device);
error_code_t im_msc_device_unregister_claim_begin(
    im_msc_device_t *device);
void im_msc_io_claim_test_inflight_set(struct im_msc_io_claim *claim,
                                       uint32_t count);
error_code_t im_msc_io_claim_test_suite_begin(void);
void im_msc_io_claim_test_suite_end(void);

#endif
