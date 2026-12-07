/* Copyright (C) 2026 SeekwaveTech */

/*
 * BTstack configuration for Ingenic FreeRTOS (BR/EDR + BLE Host).
 */
#ifndef BTSTACK_CONFIG_H
#define BTSTACK_CONFIG_H

/* Port */
#define HAVE_EMBEDDED_TIME_MS
/* Ingenic FreeRTOS: INCLUDE_xEventGroupSetBitFromISR=0 → task notify wake. */
#define HAVE_FREERTOS_TASK_NOTIFICATIONS

/* Dual-mode Host. Classic Inquiry uses the existing HCI/GAP core. */
#define ENABLE_CLASSIC
#define ENABLE_BLE
#define ENABLE_LE_CENTRAL
#define ENABLE_LE_PERIPHERAL
#define ENABLE_LE_SECURE_CONNECTIONS

#define ENABLE_LOG_ERROR
#define ENABLE_LOG_DEBUG
#define ENABLE_LOG_INFO
#define ENABLE_PRINTF_HEXDUMP
/* Serial hex dumps cannot keep up with SBC audio. The test restores packet
 * logging after playback stops; protocol info/error logs remain available. */
#ifndef BTSTACK_A2DP_SUPPRESS_PACKET_LOG
#define BTSTACK_A2DP_SUPPRESS_PACKET_LOG 1
#endif
#define ENABLE_MICRO_ECC_P256
#define ENABLE_SOFTWARE_AES128

/* Buffers / limits */
#define HCI_ACL_PAYLOAD_SIZE (512 + 4)
#define MAX_NR_GATT_CLIENTS 1
#define MAX_NR_HCI_CONNECTIONS 1
#define MAX_NR_BTSTACK_LINK_KEY_DB_MEMORY_ENTRIES 4
/* One peer: AVDTP signaling/media, AVCTP and transient SDP client/server. */
#define MAX_NR_L2CAP_CHANNELS  5
#define MAX_NR_L2CAP_SERVICES  4
#define MAX_NR_AVDTP_CONNECTIONS 1
#define MAX_NR_AVDTP_STREAM_ENDPOINTS 1
/* AVRCP stores local controller + target contexts for the same AVCTP link. */
#define MAX_NR_AVRCP_CONNECTIONS 2
/* A2DP Source, AVRCP Controller and AVRCP Target SDP records. */
#define MAX_NR_SERVICE_RECORD_ITEMS 3
#define MAX_NR_LE_DEVICE_DB_ENTRIES 1
#define MAX_NR_SM_LOOKUP_ENTRIES 3
#define MAX_NR_WHITELIST_ENTRIES 1
#define MAX_ATT_DB_SIZE 350

#endif /* BTSTACK_CONFIG_H */
