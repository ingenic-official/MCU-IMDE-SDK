#ifndef NAND_SCAN_DEVICE_H
#define NAND_SCAN_DEVICE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "nand_identity.h"

/* Reporting/reference metadata for the supported SPL protocol profiles.
 * A zero clock limit means NOT VERIFIED, never a zero-Hz device rating.
 * This deliberately does not infer ratings from vendor/family or SDK names.
 * Exact package, voltage and temperature suffixes are not identified by ID.
 */
#define NAND_SCAN_REPORT_REVISION 1U
#define NAND_SCAN_DEVICE_PROFILE_REVISION 1U

/* Match DEF_TIM_VAL=0x27 in SPL drivers/sfc/sfc_nand.h.
 * Keep only the DEV_CONF CE fields here; the reader sets SMP and the fixed
 * low bits. BootROM ENV and SPL FastBoot use the same CE values:
 * hold/setup/deselect = 0/0/1. */
#define NAND_SCAN_CE_BITS 0x20U
#define NAND_SCAN_CE_POLICY "SPL_ENV_DEFAULT"

typedef struct {
    uint16_t id;
    uint8_t ecc_shift;
    uint8_t ecc_width;
    uint8_t ecc_error_mask;
    uint32_t reference_max_sclk_hz;
    const char *reference_source;
    const char *reference_conditions;
} nand_scan_device_profile_t;

static inline const nand_scan_device_profile_t *nand_scan_device_profile(uint16_t id)
{
    static nand_scan_device_profile_t profile;
    const nand_spl_flash_t *part = nand_spl_flash_find((uint8_t)(id >> 8U), (uint8_t)id);
    if (part == NULL) { return NULL; }
    profile = (nand_scan_device_profile_t){id, part->ecc_shift, part->ecc_width,
        part->ecc_error_mask, 0U, "NOT_VERIFIED", "NOT_VERIFIED"};
    if (id == 0xcd71U) {
        profile.reference_max_sclk_hz = 104000000U;
        profile.reference_source = "F35SQA001G_LM00002_Rev1.3";
        profile.reference_conditions = "VCC_2.7_TO_3.6V_TA_MINUS40_TO_85C";
    } else if (id == 0x8c01U || id == 0x8ca1U) {
        profile.reference_max_sclk_hz = 90909090U;
        profile.reference_source = id == 0x8c01U ?
            "XCSP1AAPK_IT_V1.1_P41_TCH_TCL_5.5NS_FC104_CONFLICT" :
            "XCSP2AAPK_IT_V1.1_P41_TCH_TCL_5.5NS_FC104_CONFLICT";
        profile.reference_conditions = "VCC_3.0_TO_3.6V_TA_MINUS40_TO_85C_50PCT_DUTY";
    }
    return &profile;
}

/* Mirror SPL write values; B0[3] is not assumed to be a GD M7 BUF bit. */
static inline bool nand_scan_preserve_b0_bit7(uint16_t id)
{
    return id==0xc891U || id==0xc892U || id==0x8c01U || id==0x8ca1U;
}

static inline uint8_t nand_scan_b0_value(uint16_t id,uint8_t current)
{
    return nand_scan_preserve_b0_bit7(id) ?
        (uint8_t)((current&0x80U)|0x11U) : 0x19U;
}

/* XCSP2AAPK-IT V1.1 p16: ECC is always on and ECC_EN is invalid.
 * Still require QE and check C0[5:4] on every page read. */
static inline uint8_t nand_scan_required_b0_mask(uint16_t id)
{
    return id==0x8ca1U ? 0x01U:0x11U;
}

static inline uint32_t nand_scan_clock_limit(const nand_scan_device_profile_t *profile)
{
    return profile!=NULL ? profile->reference_max_sclk_hz:0U;
}

static inline const char *nand_scan_limit_source(const nand_scan_device_profile_t *profile)
{
    return profile!=NULL ? profile->reference_source:"NOT_VERIFIED";
}

static inline const char *nand_scan_limit_conditions(const nand_scan_device_profile_t *profile)
{
    return profile!=NULL ? profile->reference_conditions:"NOT_VERIFIED";
}

static inline bool nand_scan_overspec(const nand_scan_device_profile_t *profile,
                                      uint32_t divider, uint32_t parent_hz)
{
    uint32_t limit=nand_scan_clock_limit(profile);
    return divider!=0U && limit!=0U &&
        (uint64_t)parent_hz>(uint64_t)limit*2U*(uint64_t)divider;
}

static inline const char *nand_scan_flash_spec(const nand_scan_device_profile_t *profile,
                                               uint32_t divider, uint32_t parent_hz)
{
    if (divider==0U || nand_scan_clock_limit(profile)==0U) { return "NOT_VERIFIED"; }
    return nand_scan_overspec(profile,divider,parent_hz) ? "OVERSPEC_EXPERIMENT":"WITHIN_REFERENCE_LIMIT";
}

static inline const char *nand_scan_result_status(const nand_scan_device_profile_t *profile,
                                                  uint32_t passed,
                                                  uint32_t divider,uint32_t parent_hz)
{
    if (passed==0U) { return "NO_PASS"; }
    if (divider==0U || nand_scan_clock_limit(profile)==0U) { return "REFERENCE_LIMIT_NOT_VERIFIED"; }
    return nand_scan_overspec(profile,divider,parent_hz) ? "EXPERIMENT_ONLY":"MEASURED_CANDIDATE";
}

#endif /* NAND_SCAN_DEVICE_H */
