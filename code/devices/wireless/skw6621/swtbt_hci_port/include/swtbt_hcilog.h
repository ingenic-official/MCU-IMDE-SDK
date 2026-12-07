/*
 * swtbt_hcilog.h — SeekWave HCI / firmware log capture (deliverable API)
 *
 * libswtbt_drv.a encodes btsnoop (HCI wire trace) and CP firmware logs.
 *
 * Deliverable header: driver/logapi/swtbt_hcilog.h (with libswtbt_drv.a).
 *
 * Typical bring-up:
 *   1. swt_btlog_get_default_config() + adjust paths/limits
 *   2. swt_btlog_configure()
 *   3. swt_btlog_register_storage(&your_fs_ops)   // before swtbt_open()
 *   4. swt_btsnoop_set_enabled(1) / swt_cplog_set_enabled(1) when debugging
 */
#ifndef SWTBT_HCILOG_H
#define SWTBT_HCILOG_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Default file names (relative to your FS cwd unless you pass absolute paths). */
#define SWT_BTSNOOP_FILE        "btsnoop-hci.cfa"
#define SWT_CPLOG_FILE          "swtbt_cp.log"

typedef struct
{
    void* (*open)(const char* path, int append);
    int (*write)(void* handle, const void* buf, size_t len);
    int (*size)(const char* path);
    void (*close)(void* handle);
} swt_btlog_storage_t;

typedef struct
{
    const char* btsnoop_path;
    const char* cplog_path;
    uint32_t    max_file_bytes;
} swt_btlog_config_t;

void swt_btlog_get_default_config(swt_btlog_config_t* cfg);
int swt_btlog_register_storage(const swt_btlog_storage_t* ops);
int swt_btlog_storage_ready(void);
int swt_btlog_configure(const swt_btlog_config_t* cfg);

int swt_btlog_set_btsnoop_path(const char* path);
int swt_btlog_set_cplog_path(const char* path);
const char* swt_btlog_get_btsnoop_path(void);
const char* swt_btlog_get_cplog_path(void);

void swt_btlog_set_max_size(uint32_t bytes);
uint32_t swt_btlog_get_max_size(void);

void swt_btsnoop_set_enabled(int on);
int swt_btsnoop_enabled(void);
void swt_cplog_set_enabled(int on);
int swt_cplog_enabled(void);

#ifdef __cplusplus
}
#endif

#endif /* SWTBT_HCILOG_H */
