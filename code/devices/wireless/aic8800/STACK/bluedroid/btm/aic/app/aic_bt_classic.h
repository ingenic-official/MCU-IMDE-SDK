#ifndef AIC_BT_CLASSIC_H
#define AIC_BT_CLASSIC_H

#ifdef __cplusplus
extern "C" {
#endif

int aic_bt_classic_start(void);
int aic_bt_classic_stop(void);

/* BT classic inquiry: 发现周围可连接 classic 设备, 结果经 gap_bt_cb 异步
 * DBG_BT_INF 打印. 需在 aic_bt_classic_start 之后调用 (回调已注册). */
int aic_bt_classic_scan_start(void);
int aic_bt_classic_scan_stop(void);

#ifdef __cplusplus
}
#endif

#endif
