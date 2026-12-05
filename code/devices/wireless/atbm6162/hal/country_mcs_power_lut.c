/*
 * Country max-TX-power LUT (WSM payload layout, one rate per line).
 * Source: power_mcs_lut/xxx_POWR_LUT.txt — NOT runtime MCS_LUT_* tables.
 *
 * Edit only the hex value on each line; keep rate comments aligned with firmware.
 */
#include "country_mcs_power.h"

#ifdef CONFIG_ATBM_COUNTRY_MCS_POWER_LUT

/* -------------------------------------------------------------------------- */
/* 6062C — power_mcs_lut/6062C_POWR_LUT.txt  (CRONUS_LITE, 2.4G only)          */
/* -------------------------------------------------------------------------- */

/* 2.4G 20M: 11b(2) + 11gn(9) + 11ac(10) + 11ax HE-SU(12) = POW_20M_MAX(33) */
static const atbm_int8 country_pwr_6062c_24g_20m[POW_20M_MAX] = {
	0x54, /* [00] 1M/2M */
	0x54, /* [01] 5.5M/11M */
	0x54, /* [02] 6M / MCS0 / MCS32 */
	0x50, /* [03] 9M */
	0x4C, /* [04] 12M / MCS1 */
	0x4C, /* [05] 18M / MCS2 */
	0x4C, /* [06] 24M / MCS3 */
	0x4C, /* [07] 36M / MCS4 */
	0x4C, /* [08] 48M / MCS5 */
	0x48, /* [09] 54M / MCS6 */
	0x48, /* [10] MCS7 */
	0x54, /* [11] VHT_MCS0 */
	0x4C, /* [12] VHT_MCS1 */
	0x4C, /* [13] VHT_MCS2 */
	0x4C, /* [14] VHT_MCS3 */
	0x4C, /* [15] VHT_MCS4 */
	0x4C, /* [16] VHT_MCS5 */
	0x48, /* [17] VHT_MCS6 */
	0x48, /* [18] VHT_MCS7 */
	0x44, /* [19] VHT_MCS8 */
	0x40, /* [20] VHT_MCS9 */
	0x54, /* [21] HE-SU_MCS0 / ER_SU242_MCS0 */
	0x4C, /* [22] HE-SU_MCS1 / ER_SU242_MCS1 */
	0x4C, /* [23] HE-SU_MCS2 / ER_SU242_MCS2 */
	0x4C, /* [24] HE-SU_MCS3 */
	0x4C, /* [25] HE-SU_MCS4 */
	0x4C, /* [26] HE-SU_MCS5 */
	0x48, /* [27] HE-SU_MCS6 */
	0x48, /* [28] HE-SU_MCS7 */
	0x44, /* [29] HE-SU_MCS8 */
	0x40, /* [30] HE-SU_MCS9 */
	0x40, /* [31] HE-SU_MCS10 */
	0x40, /* [32] HE-SU_MCS11 */
};

/* 2.4G 40M: 11gn(9) + 11ac(10) + 11ax HE-SU(12) = POW_40M_MAX(31), no 11b */
static const atbm_int8 country_pwr_6062c_24g_40m[POW_40M_MAX] = {
	0x50, /* [00] 6M / MCS0 / MCS32 */
	0x50, /* [01] 9M */
	0x4C, /* [02] 12M / MCS1 */
	0x4C, /* [03] 18M / MCS2 */
	0x4C, /* [04] 24M / MCS3 */
	0x4C, /* [05] 36M / MCS4 */
	0x4C, /* [06] 48M / MCS5 */
	0x48, /* [07] 54M / MCS6 */
	0x44, /* [08] MCS7 */
	0x50, /* [09] VHT_MCS0 */
	0x4C, /* [10] VHT_MCS1 */
	0x4C, /* [11] VHT_MCS2 */
	0x4C, /* [12] VHT_MCS3 */
	0x4C, /* [13] VHT_MCS4 */
	0x4C, /* [14] VHT_MCS5 */
	0x48, /* [15] VHT_MCS6 */
	0x44, /* [16] VHT_MCS7 */
	0x44, /* [17] VHT_MCS8 */
	0x3C, /* [18] VHT_MCS9 */
	0x50, /* [19] HE-SU_MCS0 / ER_SU242_MCS0 */
	0x4C, /* [20] HE-SU_MCS1 / ER_SU242_MCS1 */
	0x4C, /* [21] HE-SU_MCS2 / ER_SU242_MCS2 */
	0x4C, /* [22] HE-SU_MCS3 */
	0x4C, /* [23] HE-SU_MCS4 */
	0x4C, /* [24] HE-SU_MCS5 */
	0x48, /* [25] HE-SU_MCS6 */
	0x44, /* [26] HE-SU_MCS7 */
	0x44, /* [27] HE-SU_MCS8 */
	0x3C, /* [28] HE-SU_MCS9 */
	0x3C, /* [29] HE-SU_MCS10 */
	0x3C, /* [30] HE-SU_MCS11 */
};

/* -------------------------------------------------------------------------- */
/* 6062D — power_mcs_lut/6062D_POWR_LUT.txt  (same WSM layout as 6062C)       */
/* -------------------------------------------------------------------------- */

static const atbm_int8 country_pwr_6062d_24g_20m[POW_20M_MAX] = {
	0x54, /* [00] 1M/2M */
	0x54, /* [01] 5.5M/11M */
	0x54, /* [02] 6M / MCS0 / MCS32 */
	0x50, /* [03] 9M */
	0x4C, /* [04] 12M / MCS1 */
	0x4C, /* [05] 18M / MCS2 */
	0x4C, /* [06] 24M / MCS3 */
	0x4C, /* [07] 36M / MCS4 */
	0x4C, /* [08] 48M / MCS5 */
	0x48, /* [09] 54M / MCS6 */
	0x48, /* [10] MCS7 */
	0x54, /* [11] VHT_MCS0 */
	0x4C, /* [12] VHT_MCS1 */
	0x4C, /* [13] VHT_MCS2 */
	0x4C, /* [14] VHT_MCS3 */
	0x4C, /* [15] VHT_MCS4 */
	0x4C, /* [16] VHT_MCS5 */
	0x48, /* [17] VHT_MCS6 */
	0x48, /* [18] VHT_MCS7 */
	0x44, /* [19] VHT_MCS8 */
	0x40, /* [20] VHT_MCS9 */
	0x54, /* [21] HE-SU_MCS0 / ER_SU242_MCS0 */
	0x4C, /* [22] HE-SU_MCS1 / ER_SU242_MCS1 */
	0x4C, /* [23] HE-SU_MCS2 / ER_SU242_MCS2 */
	0x4C, /* [24] HE-SU_MCS3 */
	0x4C, /* [25] HE-SU_MCS4 */
	0x4C, /* [26] HE-SU_MCS5 */
	0x48, /* [27] HE-SU_MCS6 */
	0x48, /* [28] HE-SU_MCS7 */
	0x44, /* [29] HE-SU_MCS8 */
	0x40, /* [30] HE-SU_MCS9 */
	0x40, /* [31] HE-SU_MCS10 */
	0x40, /* [32] HE-SU_MCS11 */
};

static const atbm_int8 country_pwr_6062d_24g_40m[POW_40M_MAX] = {
	0x50, /* [00] 6M / MCS0 / MCS32 */
	0x50, /* [01] 9M */
	0x4C, /* [02] 12M / MCS1 */
	0x4C, /* [03] 18M / MCS2 */
	0x4C, /* [04] 24M / MCS3 */
	0x4C, /* [05] 36M / MCS4 */
	0x4C, /* [06] 48M / MCS5 */
	0x48, /* [07] 54M / MCS6 */
	0x44, /* [08] MCS7 */
	0x50, /* [09] VHT_MCS0 */
	0x4C, /* [10] VHT_MCS1 */
	0x4C, /* [11] VHT_MCS2 */
	0x4C, /* [12] VHT_MCS3 */
	0x4C, /* [13] VHT_MCS4 */
	0x4C, /* [14] VHT_MCS5 */
	0x48, /* [15] VHT_MCS6 */
	0x44, /* [16] VHT_MCS7 */
	0x44, /* [17] VHT_MCS8 */
	0x3C, /* [18] VHT_MCS9 */
	0x50, /* [19] HE-SU_MCS0 / ER_SU242_MCS0 */
	0x4C, /* [20] HE-SU_MCS1 / ER_SU242_MCS1 */
	0x4C, /* [21] HE-SU_MCS2 / ER_SU242_MCS2 */
	0x4C, /* [22] HE-SU_MCS3 */
	0x4C, /* [23] HE-SU_MCS4 */
	0x4C, /* [24] HE-SU_MCS5 */
	0x48, /* [25] HE-SU_MCS6 */
	0x44, /* [26] HE-SU_MCS7 */
	0x44, /* [27] HE-SU_MCS8 */
	0x3C, /* [28] HE-SU_MCS9 */
	0x3C, /* [29] HE-SU_MCS10 */
	0x3C, /* [30] HE-SU_MCS11 */
};

/* -------------------------------------------------------------------------- */
/* 6162 — power_mcs_lut/6162_POWR_LUT.txt  (OCEANUS, 2.4G + 5G)               */
/* -------------------------------------------------------------------------- */

static const atbm_int8 country_pwr_6162_24g_20m[POW_20M_MAX] = {
	0x54, /* [00] 1M/2M */
	0x54, /* [01] 5.5M/11M */
	0x54, /* [02] 6M / MCS0 / MCS32 */
	0x50, /* [03] 9M */
	0x4C, /* [04] 12M / MCS1 */
	0x4C, /* [05] 18M / MCS2 */
	0x4C, /* [06] 24M / MCS3 */
	0x4C, /* [07] 36M / MCS4 */
	0x4C, /* [08] 48M / MCS5 */
	0x48, /* [09] 54M / MCS6 */
	0x48, /* [10] MCS7 */
	0x54, /* [11] VHT_MCS0 */
	0x4C, /* [12] VHT_MCS1 */
	0x4C, /* [13] VHT_MCS2 */
	0x4C, /* [14] VHT_MCS3 */
	0x4C, /* [15] VHT_MCS4 */
	0x4C, /* [16] VHT_MCS5 */
	0x48, /* [17] VHT_MCS6 */
	0x48, /* [18] VHT_MCS7 */
	0x44, /* [19] VHT_MCS8 */
	0x40, /* [20] VHT_MCS9 */
	0x54, /* [21] HE-SU_MCS0 / ER_SU242_MCS0 */
	0x4C, /* [22] HE-SU_MCS1 / ER_SU242_MCS1 */
	0x4C, /* [23] HE-SU_MCS2 / ER_SU242_MCS2 */
	0x4C, /* [24] HE-SU_MCS3 */
	0x4C, /* [25] HE-SU_MCS4 */
	0x4C, /* [26] HE-SU_MCS5 */
	0x48, /* [27] HE-SU_MCS6 */
	0x48, /* [28] HE-SU_MCS7 */
	0x44, /* [29] HE-SU_MCS8 */
	0x40, /* [30] HE-SU_MCS9 */
	0x40, /* [31] HE-SU_MCS10 */
	0x40, /* [32] HE-SU_MCS11 */
};

static const atbm_int8 country_pwr_6162_24g_40m[POW_40M_MAX] = {
	0x50, /* [00] 6M / MCS0 / MCS32 */
	0x50, /* [01] 9M */
	0x4C, /* [02] 12M / MCS1 */
	0x4C, /* [03] 18M / MCS2 */
	0x4C, /* [04] 24M / MCS3 */
	0x4C, /* [05] 36M / MCS4 */
	0x4C, /* [06] 48M / MCS5 */
	0x48, /* [07] 54M / MCS6 */
	0x44, /* [08] MCS7 */
	0x50, /* [09] VHT_MCS0 */
	0x4C, /* [10] VHT_MCS1 */
	0x4C, /* [11] VHT_MCS2 */
	0x4C, /* [12] VHT_MCS3 */
	0x4C, /* [13] VHT_MCS4 */
	0x4C, /* [14] VHT_MCS5 */
	0x48, /* [15] VHT_MCS6 */
	0x44, /* [16] VHT_MCS7 */
	0x44, /* [17] VHT_MCS8 */
	0x40, /* [18] VHT_MCS9 */
	0x50, /* [19] HE-SU_MCS0 / ER_SU242_MCS0 */
	0x4C, /* [20] HE-SU_MCS1 / ER_SU242_MCS1 */
	0x4C, /* [21] HE-SU_MCS2 / ER_SU242_MCS2 */
	0x4C, /* [22] HE-SU_MCS3 */
	0x4C, /* [23] HE-SU_MCS4 */
	0x4C, /* [24] HE-SU_MCS5 */
	0x48, /* [25] HE-SU_MCS6 */
	0x44, /* [26] HE-SU_MCS7 */
	0x44, /* [27] HE-SU_MCS8 */
	0x3c, /* [28] HE-SU_MCS9 */
	0x3c, /* [29] HE-SU_MCS10 */
	0x3c, /* [30] HE-SU_MCS11 */
};

/* 5G 20M: 11gn(9)+11ac(10)+11ax HE-SU(12) = POW_20M_5G_MAX(31), no 11b */
static const atbm_int8 country_pwr_6162_5g_20m[POW_20M_5G_MAX] = {
	0x4C, /* [00] 6M / MCS0 / MCS32 */
	0x44, /* [01] 9M */
	0x44, /* [02] 12M / MCS1 */
	0x40, /* [03] 18M / MCS2 */
	0x40, /* [04] 24M / MCS3 */
	0x3C, /* [05] 36M / MCS4 */
	0x3C, /* [06] 48M / MCS5 */
	0x36, /* [07] 54M / MCS6 */
	0x32, /* [08] MCS7 */
	0x4C, /* [09] VHT_MCS0 */
	0x44, /* [10] VHT_MCS1 */
	0x40, /* [11] VHT_MCS2 */
	0x40, /* [12] VHT_MCS3 */
	0x3C, /* [13] VHT_MCS4 */
	0x3C, /* [14] VHT_MCS5 */
	0x36, /* [15] VHT_MCS6 */
	0x32, /* [16] VHT_MCS7 */
	0x2A, /* [17] VHT_MCS8 */
	0x1C, /* [18] VHT_MCS9 */
	0x4C, /* [19] HE-SU_MCS0 / ER_SU242_MCS0 */
	0x44, /* [20] HE-SU_MCS1 / ER_SU242_MCS1 */
	0x40, /* [21] HE-SU_MCS2 / ER_SU242_MCS2 */
	0x40, /* [22] HE-SU_MCS3 */
	0x3C, /* [23] HE-SU_MCS4 */
	0x3C, /* [24] HE-SU_MCS5 */
	0x36, /* [25] HE-SU_MCS6 */
	0x32, /* [26] HE-SU_MCS7 */
	0x2A, /* [27] HE-SU_MCS8 */
	0x1C, /* [28] HE-SU_MCS9 */
	0x20, /* [29] HE-SU_MCS10 */
	0x20, /* [30] HE-SU_MCS11 */
};

/* 5G 40M: 11gn(9) + 11ac(10) + 11ax HE-SU(12) = POW_40M_5G_MAX(31) */
static const atbm_int8 country_pwr_6162_5g_40m[POW_40M_5G_MAX] = {
	0x4C, /* [00] 6M / MCS0 / MCS32 */
	0x44, /* [01] 9M */
	0x44, /* [02] 12M / MCS1 */
	0x40, /* [03] 18M / MCS2 */
	0x40, /* [04] 24M / MCS3 */
	0x3C, /* [05] 36M / MCS4 */
	0x3C, /* [06] 48M / MCS5 */
	0x36, /* [07] 54M / MCS6 */
	0x32, /* [08] MCS7 */
	0x4C, /* [09] VHT_MCS0 */
	0x44, /* [10] VHT_MCS1 */
	0x40, /* [11] VHT_MCS2 */
	0x40, /* [12] VHT_MCS3 */
	0x3C, /* [13] VHT_MCS4 */
	0x3C, /* [14] VHT_MCS5 */
	0x36, /* [15] VHT_MCS6 */
	0x32, /* [16] VHT_MCS7 */
	0x2A, /* [17] VHT_MCS8 */
	0x1C, /* [18] VHT_MCS9 */
	0x4C, /* [19] HE-SU_MCS0 / ER_SU242_MCS0 */
	0x44, /* [20] HE-SU_MCS1 / ER_SU242_MCS1 */
	0x40, /* [21] HE-SU_MCS2 / ER_SU242_MCS2 */
	0x40, /* [22] HE-SU_MCS3 */
	0x3C, /* [23] HE-SU_MCS4 */
	0x3C, /* [24] HE-SU_MCS5 */
	0x36, /* [25] HE-SU_MCS6 */
	0x32, /* [26] HE-SU_MCS7 */
	0x2A, /* [27] HE-SU_MCS8 */
	0x1C, /* [28] HE-SU_MCS9 */
	0x20, /* [29] HE-SU_MCS10 */
	0x20, /* [30] HE-SU_MCS11 */
};

/* -------------------------------------------------------------------------- */
/* 6162C — power_mcs_lut/6162C_POWR_LUT.txt  (OCEANUS_LITE, 2.4G + 5G)        */
/* -------------------------------------------------------------------------- */

/* 2.4G 20M: 11b(2)+11g(8)+11n(8)+11ac(10)+11ax HE-SU(12)+HE-ER(3)=43 */
static const atbm_int8 country_pwr_6162c_24g_20m[POW_20M_MAX_NEW] = {
	0x54, /* [00] 1M/2M */
	0x54, /* [01] 5.5M/11M */
	0x54, /* [02] 6M */
	0x50, /* [03] 9M */
	0x4C, /* [04] 12M */
	0x4C, /* [05] 18M */
	0x4C, /* [06] 24M */
	0x4C, /* [07] 36M */
	0x4C, /* [08] 48M */
	0x48, /* [09] 54M */
	0x54, /* [10] MCS0 / MCS32 */
	0x4C, /* [11] MCS1 */
	0x4C, /* [12] MCS2 */
	0x4C, /* [13] MCS3 */
	0x4C, /* [14] MCS4 */
	0x4C, /* [15] MCS5 */
	0x48, /* [16] MCS6 */
	0x48, /* [17] MCS7 */
	0x54, /* [18] VHT_MCS0 */
	0x4C, /* [19] VHT_MCS1 */
	0x4C, /* [20] VHT_MCS2 */
	0x4C, /* [21] VHT_MCS3 */
	0x4C, /* [22] VHT_MCS4 */
	0x4C, /* [23] VHT_MCS5 */
	0x48, /* [24] VHT_MCS6 */
	0x48, /* [25] VHT_MCS7 */
	0x44, /* [26] VHT_MCS8 */
	0x40, /* [27] VHT_MCS9 */
	0x54, /* [28] HE-SU_MCS0 */
	0x4C, /* [29] HE-SU_MCS1 */
	0x4C, /* [30] HE-SU_MCS2 */
	0x4C, /* [31] HE-SU_MCS3 */
	0x4C, /* [32] HE-SU_MCS4 */
	0x4C, /* [33] HE-SU_MCS5 */
	0x48, /* [34] HE-SU_MCS6 */
	0x48, /* [35] HE-SU_MCS7 */
	0x44, /* [36] HE-SU_MCS8 */
	0x40, /* [37] HE-SU_MCS9 */
	0x40, /* [38] HE-SU_MCS10 */
	0x40, /* [39] HE-SU_MCS11 */
	0x54, /* [40] ER_SU242_MCS0 */
	0x4C, /* [41] ER_SU242_MCS1 */
	0x4C, /* [42] ER_SU242_MCS2 */
};

/* 2.4G 40M WSM payload: 11n(8)+11ac(10)+11ax HE-SU(12)+HE-ER(3)=33 (no 11b/11g) */
static const atbm_int8 country_pwr_6162c_24g_40m[POW_40M_MAX_NEW] = {
	0x50, /* [00] MCS0 / MCS32 */
	0x4C, /* [01] MCS1 */
	0x4C, /* [02] MCS2 */
	0x4C, /* [03] MCS3 */
	0x4C, /* [04] MCS4 */
	0x4C, /* [05] MCS5 */
	0x44, /* [06] MCS6 */
	0x44, /* [07] MCS7 */
	0x50, /* [08] VHT_MCS0 */
	0x4C, /* [09] VHT_MCS1 */
	0x4C, /* [10] VHT_MCS2 */
	0x4C, /* [11] VHT_MCS3 */
	0x4C, /* [12] VHT_MCS4 */
	0x4C, /* [13] VHT_MCS5 */
	0x48, /* [14] VHT_MCS6 */
	0x44, /* [15] VHT_MCS7 */
	0x40, /* [16] VHT_MCS8 */
	0x3C, /* [17] VHT_MCS9 */
	0x50, /* [18] HE-SU_MCS0 */
	0x4C, /* [19] HE-SU_MCS1 */
	0x4C, /* [20] HE-SU_MCS2 */
	0x4C, /* [21] HE-SU_MCS3 */
	0x4C, /* [22] HE-SU_MCS4 */
	0x4C, /* [23] HE-SU_MCS5 */
	0x48, /* [24] HE-SU_MCS6 */
	0x44, /* [25] HE-SU_MCS7 */
	0x40, /* [26] HE-SU_MCS8 */
	0x3C, /* [27] HE-SU_MCS9 */
	0x3C, /* [28] HE-SU_MCS10 */
	0x3C, /* [29] HE-SU_MCS11 */
	0x50, /* [30] ER_SU242_MCS0 */
	0x4C, /* [31] ER_SU242_MCS1 */
	0x4C, /* [32] ER_SU242_MCS2 */
};

/* 5G 20M WSM payload: 11g(8)+11n(8)+11ac(10)+HE-SU(12)+HE-ER(3)=41 (no 11b) */
static const atbm_int8 country_pwr_6162c_5g_20m[POW_20M_5G_MAX_NEW] = {
	0x50, /* [00] 6M */
	0x4C, /* [01] 9M */
	0x48, /* [02] 12M */
	0x48, /* [03] 18M */
	0x48, /* [04] 24M */
	0x48, /* [05] 36M */
	0x48, /* [06] 48M */
	0x44, /* [07] 54M */
	0x50, /* [08] MCS0 / MCS32 */
	0x48, /* [09] MCS1 */
	0x48, /* [10] MCS2 */
	0x48, /* [11] MCS3 */
	0x48, /* [12] MCS4 */
	0x48, /* [13] MCS5 */
	0x44, /* [14] MCS6 */
	0x40, /* [15] MCS7 */
	0x50, /* [16] VHT_MCS0 */
	0x48, /* [17] VHT_MCS1 */
	0x48, /* [18] VHT_MCS2 */
	0x48, /* [19] VHT_MCS3 */
	0x48, /* [20] VHT_MCS4 */
	0x48, /* [21] VHT_MCS5 */
	0x44, /* [22] VHT_MCS6 */
	0x40, /* [23] VHT_MCS7 */
	0x38, /* [24] VHT_MCS8 */
	0x34, /* [25] VHT_MCS9 */
	0x50, /* [26] HE-SU_MCS0 */
	0x48, /* [27] HE-SU_MCS1 */
	0x48, /* [28] HE-SU_MCS2 */
	0x48, /* [29] HE-SU_MCS3 */
	0x48, /* [30] HE-SU_MCS4 */
	0x48, /* [31] HE-SU_MCS5 */
	0x44, /* [32] HE-SU_MCS6 */
	0x40, /* [33] HE-SU_MCS7 */
	0x38, /* [34] HE-SU_MCS8 */
	0x34, /* [35] HE-SU_MCS9 */
	0x34, /* [36] HE-SU_MCS10 */
	0x34, /* [37] HE-SU_MCS11 */
	0x50, /* [38] ER_SU242_MCS0 */
	0x48, /* [39] ER_SU242_MCS1 */
	0x48, /* [40] ER_SU242_MCS2 */
};

/* 5G 40M WSM payload: same index layout as 2.4G 40M = POW_40M_5G_MAX_NEW(33) */
static const atbm_int8 country_pwr_6162c_5g_40m[POW_40M_5G_MAX_NEW] = {
	0x4C, /* [00] MCS0 / MCS32 */
	0x48, /* [01] MCS1 */
	0x48, /* [02] MCS2 */
	0x48, /* [03] MCS3 */
	0x48, /* [04] MCS4 */
	0x48, /* [05] MCS5 */
	0x44, /* [06] MCS6 */
	0x40, /* [07] MCS7 */
	0x4C, /* [08] VHT_MCS0 */
	0x48, /* [09] VHT_MCS1 */
	0x48, /* [10] VHT_MCS2 */
	0x48, /* [11] VHT_MCS3 */
	0x48, /* [12] VHT_MCS4 */
	0x48, /* [13] VHT_MCS5 */
	0x44, /* [14] VHT_MCS6 */
	0x40, /* [15] VHT_MCS7 */
	0x38, /* [16] VHT_MCS8 */
	0x34, /* [17] VHT_MCS9 */
	0x4C, /* [18] HE-SU_MCS0 */
	0x48, /* [19] HE-SU_MCS1 */
	0x48, /* [20] HE-SU_MCS2 */
	0x48, /* [21] HE-SU_MCS3 */
	0x48, /* [22] HE-SU_MCS4 */
	0x48, /* [23] HE-SU_MCS5 */
	0x44, /* [24] HE-SU_MCS6 */
	0x40, /* [25] HE-SU_MCS7 */
	0x38, /* [26] HE-SU_MCS8 */
	0x34, /* [27] HE-SU_MCS9 */
	0x34, /* [28] HE-SU_MCS10 */
	0x34, /* [29] HE-SU_MCS11 */
	0x4C, /* [30] ER_SU242_MCS0 */
	0x48, /* [31] ER_SU242_MCS1 */
	0x48, /* [32] ER_SU242_MCS2 */
};

const struct atbm_country_mcs_lut_blob country_pwr_blob_6062c = {
	.lut_24g_20m = country_pwr_6062c_24g_20m,
	.len_24g_20m = POW_20M_MAX,
	.lut_24g_40m = country_pwr_6062c_24g_40m,
	.len_24g_40m = POW_40M_MAX,
	.has_5g = ATBM_FALSE,
};

const struct atbm_country_mcs_lut_blob country_pwr_blob_6062d = {
	.lut_24g_20m = country_pwr_6062d_24g_20m,
	.len_24g_20m = POW_20M_MAX,
	.lut_24g_40m = country_pwr_6062d_24g_40m,
	.len_24g_40m = POW_40M_MAX,
	.has_5g = ATBM_FALSE,
};

const struct atbm_country_mcs_lut_blob country_pwr_blob_6162 = {
	.lut_24g_20m = country_pwr_6162_24g_20m,
	.len_24g_20m = POW_20M_MAX,
	.lut_24g_40m = country_pwr_6162_24g_40m,
	.len_24g_40m = POW_40M_MAX,
	.lut_5g_20m = country_pwr_6162_5g_20m,
	.len_5g_20m = POW_20M_5G_MAX,
	.lut_5g_40m = country_pwr_6162_5g_40m,
	.len_5g_40m = POW_40M_5G_MAX,
	.has_5g = ATBM_TRUE,
};

const struct atbm_country_mcs_lut_blob country_pwr_blob_6162c = {
	.lut_24g_20m = country_pwr_6162c_24g_20m,
	.len_24g_20m = POW_20M_MAX_NEW,
	.lut_24g_40m = country_pwr_6162c_24g_40m,
	.len_24g_40m = POW_40M_MAX_NEW,
	.lut_5g_20m = country_pwr_6162c_5g_20m,
	.len_5g_20m = POW_20M_5G_MAX_NEW,
	.lut_5g_40m = country_pwr_6162c_5g_40m,
	.len_5g_40m = POW_40M_5G_MAX_NEW,
	.has_5g = ATBM_TRUE,
};

#endif /* CONFIG_ATBM_COUNTRY_MCS_POWER_LUT */
