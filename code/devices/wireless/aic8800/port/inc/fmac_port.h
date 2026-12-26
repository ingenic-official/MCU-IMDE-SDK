/*
 * Shim header replacing platform/fmac/fmac_port.h
 * Firmware loading function declarations.
 */
#ifndef _AIC_LOADFW_H_
#define _AIC_LOADFW_H_

#include "aic_porting_types.h"

int aicwf_rwnx_load_firmware(uint16_t chipid, int mode, uint32_t **fw_buf);
void aicwf_rwnx_restore_firmware(uint32_t **fw_buf);
int aicwf_rwnx_load_calib(uint16_t chipid, uint32_t **fw_buf);
int aicwf_rwnx_load_patch_tbl(uint16_t chipid, uint32_t **fw_buf);
uint32_t aicwf_get_wifi_fw_type(void);
/* 同步#13: 与 platform/fmac/fmac_port.h 保持同声明 (RFTEST 固件存在性检查,
 * e80ff86 加载路径判断引入), 两文件共用 _AIC_LOADFW_H_ guard, 不可漂移 */
int aicwf_rftest_fw_available(void);

#endif /* _AIC_LOADFW_H_ */
