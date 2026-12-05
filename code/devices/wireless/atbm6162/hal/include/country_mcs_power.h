/*
 * Country-specific MCS/rate max TX power LUT (driver -> firmware via WSM MIB)
 *
 * Controlled by CONFIG_ATBM_COUNTRY_MCS_POWER_LUT.
 * LUT data lives in country_mcs_power_lut.c (country_pwr_*), separate from MCS_LUT_*.
 */
#ifndef ATBM_COUNTRY_MCS_POWER_H
#define ATBM_COUNTRY_MCS_POWER_H

#include "atbm_hal.h"

#ifdef CONFIG_ATBM_COUNTRY_MCS_POWER_LUT

/* MCS LUT segment sizes (align with atbm_wifi6_lite wsm.h) */
#define POW_20M_MAX_NO_AC		23
#define POW_40M_MAX_NO_AC		21
#define POW_20M_MAX			33
#define POW_40M_MAX			31
#define POW_20M_5G_MAX			31
#define POW_40M_5G_MAX			31
#define POW_20M_MAX_NEW			43
#define POW_40M_MAX_NEW			33
#define POW_20M_5G_MAX_NEW		41
#define POW_40M_5G_MAX_NEW		33

#define WSM_COUNTRY_MCS_POWER_VER		1
#define WSM_COUNTRY_MCS_POWER_HDR_SIZE	8

#define WSM_MCS_POWER_PROFILE_CRONUS_LITE	0
#define WSM_MCS_POWER_PROFILE_OCEANUS		1
#define WSM_MCS_POWER_PROFILE_OCEANUS_LITE	2

#define WSM_COUNTRY_MCS_POWER_FLAG_LAST_SEG	ATBM_BIT(0)
#define WSM_COUNTRY_MCS_POWER_PAYLOAD_MAX	64

struct wsm_country_mcs_power_req {
	atbm_uint8 version;
	atbm_uint8 chip_profile;
	atbm_uint8 band;
	atbm_uint8 bw;
	atbm_uint8 country[2];
	atbm_uint8 rate_count;
	atbm_uint8 flags;
	atbm_int8 power_lut[WSM_COUNTRY_MCS_POWER_PAYLOAD_MAX];
} atbm_packed;

struct atbm_country_mcs_lut_blob {
	const atbm_int8 *lut_24g_20m;
	atbm_uint8 len_24g_20m;
	const atbm_int8 *lut_24g_40m;
	atbm_uint8 len_24g_40m;
	const atbm_int8 *lut_5g_20m;
	atbm_uint8 len_5g_20m;
	const atbm_int8 *lut_5g_40m;
	atbm_uint8 len_5g_40m;
	atbm_uint8 has_5g;
};

extern const struct atbm_country_mcs_lut_blob country_pwr_blob_6062c;
extern const struct atbm_country_mcs_lut_blob country_pwr_blob_6062d;
extern const struct atbm_country_mcs_lut_blob country_pwr_blob_6162;
extern const struct atbm_country_mcs_lut_blob country_pwr_blob_6162c;

enum atbm_mcs_power_chip_variant {
	ATBM_MCS_POWER_CHIP_6062C = 0,
	ATBM_MCS_POWER_CHIP_6062D = 1,
	ATBM_MCS_POWER_CHIP_6162  = 2,
	ATBM_MCS_POWER_CHIP_6162C = 3,
	ATBM_MCS_POWER_CHIP_MAX,
};

void atbm_region_id_to_country_code(int region_id, char country[2]);

int atbm_country_mcs_power_apply(struct atbmwifi_common *hw_priv,
				 const char country[2]);

enum atbm_mcs_power_chip_variant
atbm_mcs_power_chip_variant_from_id(atbm_uint32 chip_id);

atbm_uint8 atbm_mcs_power_wsm_profile_from_variant(
	enum atbm_mcs_power_chip_variant variant);

#endif /* CONFIG_ATBM_COUNTRY_MCS_POWER_LUT */

#endif /* ATBM_COUNTRY_MCS_POWER_H */
