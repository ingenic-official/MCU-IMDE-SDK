/*
 * Country code -> per-rate max TX power via WSM MIB 0x1082.
 */
#include "atbm_hal.h"
#include "country_mcs_power.h"

#ifdef CONFIG_ATBM_COUNTRY_MCS_POWER_LUT

#ifndef ARRAY_SIZE
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#endif

struct atbm_country_mcs_lut_entry {
	char country[2];
	const struct atbm_country_mcs_lut_blob *blob;
};

static const struct atbm_country_mcs_lut_entry lut_table_6062c[] = {
	{ { '0', '0' }, &country_pwr_blob_6062c },
};

static const struct atbm_country_mcs_lut_entry lut_table_6062d[] = {
	{ { '0', '0' }, &country_pwr_blob_6062d },
};

static const struct atbm_country_mcs_lut_entry lut_table_6162[] = {
	{ { '0', '0' }, &country_pwr_blob_6162 },
};

static const struct atbm_country_mcs_lut_entry lut_table_6162c[] = {
	{ { '0', '0' }, &country_pwr_blob_6162c },
};

static const struct atbm_country_mcs_lut_entry *chip_lut_tables[ATBM_MCS_POWER_CHIP_MAX] = {
	[ATBM_MCS_POWER_CHIP_6062C] = lut_table_6062c,
	[ATBM_MCS_POWER_CHIP_6062D] = lut_table_6062d,
	[ATBM_MCS_POWER_CHIP_6162]  = lut_table_6162,
	[ATBM_MCS_POWER_CHIP_6162C] = lut_table_6162c,
};

static const int chip_lut_table_sizes[ATBM_MCS_POWER_CHIP_MAX] = {
	ARRAY_SIZE(lut_table_6062c),
	ARRAY_SIZE(lut_table_6062d),
	ARRAY_SIZE(lut_table_6162),
	ARRAY_SIZE(lut_table_6162c),
};

void atbm_region_id_to_country_code(int region_id, char country[2])
{
	if (!country)
		return;

	switch (region_id) {
	case country_usa:
	case country_canada:
		country[0] = 'U';
		country[1] = 'S';
		break;
	case country_japan:
		country[0] = 'J';
		country[1] = 'P';
		break;
	case country_europe:
		country[0] = 'E';
		country[1] = 'U';
		break;
	case country_australia:
		country[0] = 'A';
		country[1] = 'U';
		break;
	case country_SINGAPORE:
		country[0] = 'S';
		country[1] = 'G';
		break;
	case country_Israel:
		country[0] = 'I';
		country[1] = 'L';
		break;
	case country_brazil:
		country[0] = 'B';
		country[1] = 'R';
		break;
	case region_taiwan:
		country[0] = 'T';
		country[1] = 'W';
		break;
	case country_chinese:
	default:
		country[0] = 'C';
		country[1] = 'N';
		break;
	}
}

enum atbm_mcs_power_chip_variant
atbm_mcs_power_chip_variant_from_id(atbm_uint32 chip_id)
{
	if (IS_CRONUS_LITE(chip_id))
		return ATBM_MCS_POWER_CHIP_6062C;
	if (IS_DEMETER(chip_id))
		return ATBM_MCS_POWER_CHIP_6062D;
	if (IS_OCEANUS_LITE(chip_id))
		return ATBM_MCS_POWER_CHIP_6162C;
	if (IS_OCEANUS(chip_id))
		return ATBM_MCS_POWER_CHIP_6162;
	return ATBM_MCS_POWER_CHIP_MAX;
}

atbm_uint8 atbm_mcs_power_wsm_profile_from_variant(
	enum atbm_mcs_power_chip_variant variant)
{
	switch (variant) {
	case ATBM_MCS_POWER_CHIP_6062C:
	case ATBM_MCS_POWER_CHIP_6062D:
		return WSM_MCS_POWER_PROFILE_CRONUS_LITE;
	case ATBM_MCS_POWER_CHIP_6162:
		return WSM_MCS_POWER_PROFILE_OCEANUS;
	case ATBM_MCS_POWER_CHIP_6162C:
		return WSM_MCS_POWER_PROFILE_OCEANUS_LITE;
	default:
		return WSM_MCS_POWER_PROFILE_CRONUS_LITE;
	}
}

static const struct atbm_country_mcs_lut_blob *
atbm_country_mcs_lut_lookup(enum atbm_mcs_power_chip_variant variant,
			    const char country[2])
{
	const struct atbm_country_mcs_lut_entry *tbl;
	int i, n;

	if (variant >= ATBM_MCS_POWER_CHIP_MAX)
		return NULL;

	tbl = chip_lut_tables[variant];
	n = chip_lut_table_sizes[variant];

	for (i = 0; i < n; i++) {
		if (tbl[i].country[0] == country[0] &&
		    tbl[i].country[1] == country[1])
			return tbl[i].blob;
	}
	for (i = 0; i < n; i++) {
		if (tbl[i].country[0] == '0' && tbl[i].country[1] == '0')
			return tbl[i].blob;
	}
	return &country_pwr_blob_6062c;
}

static int atbm_country_mcs_power_send_one(struct atbmwifi_common *hw_priv,
					   atbm_uint8 chip_profile,
					   const char country[2],
					   atbm_uint8 band, atbm_uint8 bw,
					   const atbm_int8 *lut,
					   atbm_uint8 rate_count,
					   atbm_uint8 flags, int if_id)
{
	struct wsm_country_mcs_power_req req;
	int len;

	if (!hw_priv || !lut || rate_count == 0 ||
	    rate_count > WSM_COUNTRY_MCS_POWER_PAYLOAD_MAX)
		return -EINVAL;

	atbm_memset(&req, 0, sizeof(req));
	req.version = WSM_COUNTRY_MCS_POWER_VER;
	req.chip_profile = chip_profile;
	req.band = band;
	req.bw = bw;
	req.country[0] = country[0];
	req.country[1] = country[1];
	req.rate_count = rate_count;
	req.flags = flags;
	atbm_memcpy(req.power_lut, lut, rate_count);

	len = WSM_COUNTRY_MCS_POWER_HDR_SIZE + rate_count;
	return wsm_write_mib(hw_priv, WSM_MIB_ID_COUNTRY_MCS_POWER_LUT,
			     (atbm_uint8 *)&req, len, if_id);
}

int atbm_country_mcs_power_apply(struct atbmwifi_common *hw_priv,
				 const char country[2])
{
	enum atbm_mcs_power_chip_variant variant;
	const struct atbm_country_mcs_lut_blob *blob;
	atbm_uint8 profile;
	int ret;
	atbm_uint8 flags;

	if (!hw_priv || !country)
		return -EINVAL;

	variant = atbm_mcs_power_chip_variant_from_id(hw_priv->chip_id);
	if (variant >= ATBM_MCS_POWER_CHIP_MAX) {
		wifi_printk(WIFI_ALWAYS, "%s: unsupported chip_id=0x%x\n",
			    __func__, hw_priv->chip_id);
		return -1;
	}

	blob = atbm_country_mcs_lut_lookup(variant, country);
	if (!blob)
		return -1;

	profile = atbm_mcs_power_wsm_profile_from_variant(variant);

	wifi_printk(WIFI_ALWAYS, "%s: %c%c profile=%u chip=0x%x\n",
		    __func__, country[0], country[1], profile, hw_priv->chip_id);

	flags = blob->has_5g ? 0 : WSM_COUNTRY_MCS_POWER_FLAG_LAST_SEG;
	ret = atbm_country_mcs_power_send_one(hw_priv, profile, country,
					      0, 0, blob->lut_24g_20m,
					      blob->len_24g_20m, flags, 0);
	if (ret)
		return ret;

	flags = blob->has_5g ? 0 : WSM_COUNTRY_MCS_POWER_FLAG_LAST_SEG;
	ret = atbm_country_mcs_power_send_one(hw_priv, profile, country,
					      0, 1, blob->lut_24g_40m,
					      blob->len_24g_40m, flags, 0);
	if (ret)
		return ret;

	if (!blob->has_5g || !IS_SUPPORT_5G(hw_priv->chip_id))
		return 0;

	flags = 0;
	ret = atbm_country_mcs_power_send_one(hw_priv, profile, country,
					      1, 0, blob->lut_5g_20m,
					      blob->len_5g_20m, flags, 0);
	if (ret)
		return ret;

	flags = WSM_COUNTRY_MCS_POWER_FLAG_LAST_SEG;
	return atbm_country_mcs_power_send_one(hw_priv, profile, country,
					       1, 1, blob->lut_5g_40m,
					       blob->len_5g_40m, flags, 0);
}

#endif /* CONFIG_ATBM_COUNTRY_MCS_POWER_LUT */
