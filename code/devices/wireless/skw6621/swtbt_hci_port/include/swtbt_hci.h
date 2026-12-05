/*
 * swtbt_hci.h — SeekWave HCI-over-SDIO 传输层公开 API（栈无关）
 *
 * 在任意 BLE Host（BTstack / NimBLE）与 SeekWave 控制器之间提供 HCI 字节流收发。
 * BTstack：demo_btstack/transport；NimBLE：demo_nimble/transport（CONFIG_BT_SWTBLE_DEMO）。
 * 旧 NimBLE 路径仍可用 driver/swtbt_driver.c（DEMO=n）。
 *
 * RX 默认 Queued：BSP 入队 → wake_cb → Host 调用 swtbt_poll() → rx_cb。
 * 可选 Direct（swtbt_set_rx_mode）：重装后直接交付 rx_cb；勿调 swtbt_poll()。
 */
#ifndef SWTBT_HCI_H
#define SWTBT_HCI_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HCI_COMMAND_PKT   0x01
#define HCI_ACLDATA_PKT   0x02
#define HCI_SCODATA_PKT   0x03
#define HCI_EVENT_PKT     0x04
#define HCI_ISODATA_PKT   0x05
#define HCI_EVENT_SKWLOG  0x07

typedef void (*swtbt_rx_cb_t)(uint8_t packet_type, uint8_t *data, uint16_t len);
typedef void (*swtbt_wake_cb_t)(void);

typedef enum
{
    SWTBT_RX_QUEUED = 0,
    SWTBT_RX_DIRECT = 1,
} swtbt_rx_mode_t;

int  swtbt_set_rx_mode(swtbt_rx_mode_t mode);
int  swtbt_init(void);
int  swtbt_open(void);
int  swtbt_close(void);
void swtbt_deinit(void);
void swtbt_register_rx_cb(swtbt_rx_cb_t cb);
void swtbt_register_wake_cb(swtbt_wake_cb_t cb);
int  swtbt_can_send_now(uint8_t packet_type);
int  swtbt_send(uint8_t packet_type, const uint8_t *data, uint16_t len);
void swtbt_poll(void);

#ifdef __cplusplus
}
#endif

#endif /* SWTBT_HCI_H */
