/* Copyright (C) 2026 SeekwaveTech */

#ifndef SWTBT_HCI_H
#define SWTBT_HCI_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- HCI packet ---- */
#define HCI_COMMAND_PKT              0x01
#define HCI_ACLDATA_PKT              0x02
#define HCI_SCODATA_PKT              0x03
#define HCI_EVENT_PKT                0x04
#define HCI_ISODATA_PKT              0x05
#define HCI_EVENT_SKWLOG             0x07
#define HCI_COMMAND_COMPLETE_EVENT   0x0E
#define HCI_CMD_PARAM_MAX            255

/* ---- transport ---- */
typedef void (*swtbt_rx_cb_t)(uint8_t packet_type, uint8_t *data, uint16_t len);
typedef void (*swtbt_wake_cb_t)(void);

typedef enum
{
    SWTBT_RX_DIRECT = 0,
    SWTBT_RX_QUEUED = 1,
} swtbt_rx_mode_t;

int  swtbt_can_send_now(uint8_t packet_type);
int  swtbt_send(uint8_t packet_type, const uint8_t *data, uint16_t len);
void swtbt_poll(void);

/* ---- NVDS ---- */
typedef enum
{
    SWTBT_NVDS_SOURCE_EMBEDDED = 0,
    SWTBT_NVDS_SOURCE_FS       = 1,
} swtbt_nvds_source_t;

/* ---- filesystem ---- */
typedef enum
{
    SWTBT_FS_RDONLY = 0,
    SWTBT_FS_WRONLY = 1,
    SWTBT_FS_APPEND = 2,
} swtbt_fs_mode_t;

typedef struct
{
    void *(*open)(const char *path, swtbt_fs_mode_t mode);
    int (*read)(void *handle, void *buf, size_t len);
    int (*write)(void *handle, const void *buf, size_t len);
    int (*size)(const char *path);
    void (*close)(void *handle);
} swtbt_fs_ops_t;

typedef enum
{
    SWTBT_DEBUG_OFF = 0,
    SWTBT_DEBUG_ERROR,
    SWTBT_DEBUG_WARN,
    SWTBT_DEBUG_INFO,
    SWTBT_DEBUG_DEBUG,
    SWTBT_DEBUG_TRACE
} swtbt_debug_level_t;

/** Driver console verbosity. 0 on success, -1 if level invalid (unchanged). */
int swtbt_set_debug_level(swtbt_debug_level_t level);
swtbt_debug_level_t swtbt_get_debug_level(void);

/*
 * One-shot load used by the application. Zero the struct first.
 * Zero means embedded NV, no BD address write, direct RX, logs off.
 * NimBLE uses that direct default and sets rx_cb.
 * SWTBT_RX_QUEUED allocates the host RX queue; direct does not.
 * rx_cb NULL skips host delivery. wake_cb NULL skips the queued-RX wake.
 * fs_ops must stay valid until swtbt_drv_unload() when NV comes from a
 * file or a log file may be enabled later. NULL fs_ops clears a previous
 * registration. bd_addr NULL clears a previous address. Paths NULL keep
 * defaults. Unload clears address, NV path, fs_ops and log paths.
 * log_max_bytes 0 keeps the default size limit (1 MiB per file).
 */
typedef struct
{
    swtbt_nvds_source_t   nvds_source;
    const char           *nvds_path;
    const swtbt_fs_ops_t *fs_ops;
    const uint8_t        *bd_addr;
    swtbt_rx_mode_t       rx_mode;
    swtbt_rx_cb_t         rx_cb;
    swtbt_wake_cb_t       wake_cb;
    int                   snoop_enable;
    int                   cplog_enable;
    const char           *snoop_path;
    const char           *cplog_path;
    uint32_t              log_max_bytes;
} swtbt_drv_load_cfg_t;

/* 0 on success, -1 on failure (resources released). NULL cfg is all zeros.
 * A second load while already running returns -1. */
int  swtbt_drv_load(const swtbt_drv_load_cfg_t *cfg);
void swtbt_drv_unload(void);

/*
 * Turn file capture on or off after load. Paths and fs_ops come from
 * swtbt_drv_load_cfg_t; these only start or stop writing.
 * on is non-zero to enable. A failed open leaves that stream off.
 */
void swtbt_log_set_snoop_enable(int on);
void swtbt_log_set_cplog_enable(int on);

#ifdef __cplusplus
}
#endif

#endif /* SWTBT_HCI_H */
