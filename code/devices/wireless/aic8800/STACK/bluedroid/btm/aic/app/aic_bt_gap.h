#ifndef AIC_BT_GAP_H
#define AIC_BT_GAP_H

#ifdef __cplusplus
extern "C" {
#endif

int aic_bt_gap_adv_start(void);
int aic_bt_gap_adv_go(void);
int aic_bt_gap_adv_stop(void);

/* BLE 被动发现: 扫描周围广播设备, 结果经 gap_cb 异步 DBG_BT_INF 打印.
 * duration_s: 扫描时长(秒), 0 按 10s 处理 */
int aic_bt_gap_scan_start(unsigned int duration_s);
int aic_bt_gap_scan_stop(void);

#ifdef __cplusplus
}
#endif

#endif
