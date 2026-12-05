/**************************************************************************************************************
 * altobeam RTOS wifi temp-dcxo table
 *
 * Copyright (c) 2018, altobeam.inc   All rights reserved.
 *
 *  The source code contains proprietary information of AltoBeam, and shall not be distributed,
 *  copied, reproduced, or disclosed in whole or in part without prior written permission of AltoBeam.
*****************************************************************************************************************/
#include "atbm_hal.h"

/*
 * RTOS 无文件系统，温度-DCXO 表在代码中固定配置。
 * 默认值来自 atbm_wifi6_lite/temp_dcxo_table.txt，可按芯片型号分别调整。
 */
#define ATBM_TEMP_DCXO_ENTRY_CNT	5

struct atbm_temp_dcxo_builtin_cfg {
	const atbm_int16 *temp_table;
	const atbm_int16 *delta_dcxo_table;
	int entry_cnt;
};

/* Cronus (6062) */
static const atbm_int16 cronus_temp_table[ATBM_TEMP_DCXO_ENTRY_CNT] = {
	-20, -3, 0, 50, 80
};
static const atbm_int16 cronus_delta_dcxo_table[ATBM_TEMP_DCXO_ENTRY_CNT] = {
	3, 3, 0, 0, 0
};

/* Oceanus (6162) */
static const atbm_int16 oceanus_temp_table[ATBM_TEMP_DCXO_ENTRY_CNT] = {
	-20, -3, 0, 50, 80
};
static const atbm_int16 oceanus_delta_dcxo_table[ATBM_TEMP_DCXO_ENTRY_CNT] = {
	3, 3, 0, 0, 0
};

/* Oceanus Lite (6162C) */
static const atbm_int16 oceanus_lite_temp_table[ATBM_TEMP_DCXO_ENTRY_CNT] = {
	-20, -3, 0, 50, 80
};
static const atbm_int16 oceanus_lite_delta_dcxo_table[ATBM_TEMP_DCXO_ENTRY_CNT] = {
	3, 3, 0, 0, 0
};

/* Cronus Lite (6062C) */
static const atbm_int16 cronus_lite_temp_table[ATBM_TEMP_DCXO_ENTRY_CNT] = {
	-20, -3, 0, 50, 80
};
static const atbm_int16 cronus_lite_delta_dcxo_table[ATBM_TEMP_DCXO_ENTRY_CNT] = {
	3, 3, 0, 0, 0
};

/* Demeter (6062D) */
static const atbm_int16 demeter_temp_table[ATBM_TEMP_DCXO_ENTRY_CNT] = {
	-20, -3, 0, 50, 80
};
static const atbm_int16 demeter_delta_dcxo_table[ATBM_TEMP_DCXO_ENTRY_CNT] = {
	3, 3, 0, 0, 0
};

/* 默认表 */
static const atbm_int16 default_temp_table[ATBM_TEMP_DCXO_ENTRY_CNT] = {
	-20, -3, 0, 50, 80
};
static const atbm_int16 default_delta_dcxo_table[ATBM_TEMP_DCXO_ENTRY_CNT] = {
	3, 3, 0, 0, 0
};

static void atbm_temp_dcxo_fill_table(struct atbm_temp_dcxo_table *table,
				      const struct atbm_temp_dcxo_builtin_cfg *cfg)
{
	int i;

	if (!table || !cfg || !cfg->temp_table || !cfg->delta_dcxo_table)
		return;

	atbm_memset(table, 0, sizeof(*table));
	for (i = 0; i < cfg->entry_cnt && i < TEMP_DCXO_ELEMENTS_MAX; i++) {
		table->temp_table[i] = cfg->temp_table[i];
		table->delta_dcxo_table[i] = cfg->delta_dcxo_table[i];
	}
}

static const struct atbm_temp_dcxo_builtin_cfg *
atbm_get_temp_dcxo_builtin_cfg(struct atbmwifi_common *hw_priv)
{
	atbm_uint32 chip_id = hw_priv ? hw_priv->chip_id : 0;

	if (IS_CRONUS(chip_id)) {
		static const struct atbm_temp_dcxo_builtin_cfg cfg = {
			cronus_temp_table, cronus_delta_dcxo_table,
			ATBM_TEMP_DCXO_ENTRY_CNT
		};
		return &cfg;
	}
	if (IS_OCEANUS(chip_id)) {
		static const struct atbm_temp_dcxo_builtin_cfg cfg = {
			oceanus_temp_table, oceanus_delta_dcxo_table,
			ATBM_TEMP_DCXO_ENTRY_CNT
		};
		return &cfg;
	}
	if (IS_OCEANUS_LITE(chip_id)) {
		static const struct atbm_temp_dcxo_builtin_cfg cfg = {
			oceanus_lite_temp_table, oceanus_lite_delta_dcxo_table,
			ATBM_TEMP_DCXO_ENTRY_CNT
		};
		return &cfg;
	}
	if (IS_CRONUS_LITE(chip_id)) {
		static const struct atbm_temp_dcxo_builtin_cfg cfg = {
			cronus_lite_temp_table, cronus_lite_delta_dcxo_table,
			ATBM_TEMP_DCXO_ENTRY_CNT
		};
		return &cfg;
	}
	if (IS_DEMETER(chip_id)) {
		static const struct atbm_temp_dcxo_builtin_cfg cfg = {
			demeter_temp_table, demeter_delta_dcxo_table,
			ATBM_TEMP_DCXO_ENTRY_CNT
		};
		return &cfg;
	}

	{
		static const struct atbm_temp_dcxo_builtin_cfg cfg = {
			default_temp_table, default_delta_dcxo_table,
			ATBM_TEMP_DCXO_ENTRY_CNT
		};
		return &cfg;
	}
}

void atbm_get_builtin_temp_dcxo_table(struct atbmwifi_common *hw_priv,
				      struct atbm_temp_dcxo_table *temp_dcxo_table)
{
	const struct atbm_temp_dcxo_builtin_cfg *cfg;

	if (!temp_dcxo_table)
		return;

	cfg = atbm_get_temp_dcxo_builtin_cfg(hw_priv);
	atbm_temp_dcxo_fill_table(temp_dcxo_table, cfg);
}
