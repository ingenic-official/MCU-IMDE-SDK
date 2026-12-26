/*
 * Copyright (c) 2021, Ingenic Semiconductor
 *
 */

#ifndef __MSC_DEVICES_H__
#define __MSC_DEVICES_H__

#include <stdint.h>
#include <stdbool.h>
#include <common/im_error.h>
#include <im_msc_device.h>

enum msc_attachment_type {
    MSC_ATTACHMENT_SD = 0,
    MSC_ATTACHMENT_EMMC,
    MSC_ATTACHMENT_SDIO,
};

struct msc_attachment {
    char *name;
    enum msc_attachment_type type;
    int index;
    uint32_t ocr_avail;
    uint32_t capacity;
    uint32_t capacity2;
    uint32_t max_freq_hz;
    im_msc_signal_voltage_t io_voltage;
    bool removable;
    void *context;

    void (*device_power_on)(struct msc_attachment *attachment);
    void (*device_power_off)(struct msc_attachment *attachment);
    error_code_t (*device_card_present)(struct msc_attachment *attachment,
                                        bool *present_out);
    bool (*device_1v8_available)(struct msc_attachment *attachment);
    error_code_t (*device_1v8_set)(struct msc_attachment *attachment,
                                   bool enable);
};


#endif /* __MSC_DEVICES_H__ */
