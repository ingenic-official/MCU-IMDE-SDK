/**
 * @file im_setting_cfg.h
 * @brief Read-only device configuration snapshot used by the settings pages.
 */
#ifndef IM_SETTING_CFG_H
#define IM_SETTING_CFG_H

typedef struct {
    char os[32];
    char version[64];
    char compiler[64];
    char display_type[32];
    char display_name[64];
    char sensor_type[32];
    char sensor_name[64];
    char codec_name[64];
    char hotplug[16];
} im_setting_cfg_t;

/**
 * @brief Read the device configuration snapshot
 *
 * The file is loaded lazily on the first call. A missing or unreadable
 * /data/setting/config/dev_config.json leaves the snapshot zeroed; the
 * settings pages then render empty fields.
 *
 * @return The read-only snapshot, valid for the process lifetime; callers
 *         must not modify it
 */
const im_setting_cfg_t *im_setting_cfg_get(void);

#endif /* IM_SETTING_CFG_H */
