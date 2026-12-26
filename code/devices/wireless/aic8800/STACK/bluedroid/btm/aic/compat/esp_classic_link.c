/* STUB: bredr_txpwr_get + BTA_DmOob*; drop when BTM_OOB_INCLUDED compiles real BTA. */
#include "stack/bt_types.h"

int bredr_txpwr_get(int *min_power_level, int *max_power_level)
{
	if (min_power_level) {
		*min_power_level = 0;
	}
	if (max_power_level) {
		*max_power_level = 0;
	}
	return -1;
}

void BTA_DmOobReply(BD_ADDR bd_addr, UINT8 len, UINT8 *p_value)
{
	(void)bd_addr;
	(void)len;
	(void)p_value;
}

void BTA_DmSecureConnectionOobReply(BD_ADDR bd_addr, UINT8 *p_c, UINT8 *p_r)
{
	(void)bd_addr;
	(void)p_c;
	(void)p_r;
}

void BTA_DmSecureConnectionCreateOobData(void)
{
}
