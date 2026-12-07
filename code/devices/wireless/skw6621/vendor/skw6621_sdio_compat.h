/**
 * @file skw6621_sdio_compat.h
 * @brief SDIO type compatibility layer.
 *
 * @note This header is NOT included by vendor binaries — it is used only by
 *       im_wifi_skw6621.c (the adaptation layer).
 */

#ifndef SKW6621_SDIO_COMPAT_H
#define SKW6621_SDIO_COMPAT_H

#include <stddef.h>
#include <stdint.h>

/*
 * Include MSC struct definitions first, so the #define remapping below
 * resolves struct mmc_* tags to their msc_* equivalents.
 */
#include "msc-core.h"
#include "msc-sdio.h"
#include "msc-sdio-cis.h"

#ifdef __cplusplus
extern "C" {
#endif

#define mmc_host  msc_host

#define mmc_card  msc_card

/*
 * struct sdio_func is defined with the same tag name in msc-sdio-cis.h
 */

/* --------------------------------------------------------------------------
 *  MMC capability flags (retained for skw6621_sdio_config)
 * -------------------------------------------------------------------------- */

#ifndef MMC_CAP_SDIO_IRQ
#define MMC_CAP_SDIO_IRQ        (1UL << 3)
#endif

#ifndef MMC_CAP_4_BIT_DATA
#define MMC_CAP_4_BIT_DATA       (1UL << 0)
#endif

#ifndef MMC_CAP_SD_HIGHSPEED
#define MMC_CAP_SD_HIGHSPEED     (1UL << 2)
#endif

#ifndef MMC_CAP_NONREMOVABLE
#define MMC_CAP_NONREMOVABLE     (1UL << 8)
#endif

#ifndef MMC_VDD_32_33
#define MMC_VDD_32_33            0x00100000UL
#endif

#ifndef MMC_VDD_33_34
#define MMC_VDD_33_34            0x00200000UL
#endif

/* --------------------------------------------------------------------------
 *  MMC device configuration struct
 * -------------------------------------------------------------------------- */

/**
 * @brief MMC device registration descriptor.
 *
 * The vendor library references `skw6621_sdio_config` of this type.
 * In the new platform, SDIO enumeration is performed through
 * im_msc_device_sdio_init() — this struct exists for link compatibility only.
 */
struct mmc_devices_config {
    char *name;
    int index;
    uint32_t ocr_avail;
    uint32_t capacity;
    uint32_t capacity2;
    uint32_t max_freq;
    void *gpio;
    int (*device_init)(void);
    void (*device_power_on)(void);
    void (*device_power_off)(void);
    int (*device_card_change)(void);
};

/* --------------------------------------------------------------------------
 *  card ABI view
 * -------------------------------------------------------------------------- */

/*
 * libskw_sdio.a is precompiled against the fpga_test MMC core. Its binary
 * accesses these card members by offset (sdio_funcs at 288, CIS at 296 and
 * sdio_func[0] at 308). The native msc_card has additional fields before the
 * SDIO members, so passing it directly is not ABI-compatible.
 *
 * Function objects retain their native card pointer. This view only supplies
 * the fixed card offsets used while the vendor library discovers function 1.
 */
#define SKW6621_VENDOR_CARD_SDIO_FUNCS_OFFSET  288U
#define SKW6621_VENDOR_CARD_CIS_OFFSET         296U
#define SKW6621_VENDOR_CARD_FUNC0_OFFSET       308U
#define SKW6621_VENDOR_CARD_CIS_SIZE             12U

struct skw6621_vendor_card {
    struct msc_host *host;
    uint8_t legacy_prefix[SKW6621_VENDOR_CARD_SDIO_FUNCS_OFFSET -
                          sizeof(struct msc_host *)];
    uint32_t sdio_funcs;
    uint8_t cccr[4U];
    uint8_t cis[SKW6621_VENDOR_CARD_CIS_SIZE];
    struct sdio_func *sdio_func[SDIO_MAX_FUNCS];
    struct sdio_func *sdio_single_irq;
    uint32_t num_info;
    const char **info;
    struct sdio_func_tuple *tuples;
    void *ops;
};

/* --------------------------------------------------------------------------
 *  Global symbol expected by the vendor library (libskw_sdio.a)
 * -------------------------------------------------------------------------- */

/**
 * @brief Global SDIO card pointer.
 *
 * The vendor transport layer (libskw_sdio.a) reads this after SDIO
 * enumeration.  The adaptation layer sets it before calling
 * skw_sdio_io_init().
 */
extern void *g_sdio_ptr;

#ifdef __cplusplus
}
#endif

#endif /* SKW6621_SDIO_COMPAT_H */
