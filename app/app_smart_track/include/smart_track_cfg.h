/**
 * @file smart_track_cfg.h
 * @brief Smart-track picture capture configuration.
 */
#ifndef __SMART_TRACK_CFG_H__
#define __SMART_TRACK_CFG_H__

#include <stdint.h>

/** Maximum configurable picture count. */
#define JZ_SMART_TRACK_CFG_PIC_COUNT_MAX     65535U
/** Default picture count: 0 keeps saving until capture is stopped. */
#define JZ_SMART_TRACK_CFG_PIC_COUNT_DEFAULT 0U

/**
 * @brief Storage medium for captured pictures.
 */
typedef enum {
    JZ_SMART_TRACK_CFG_SAVE_PATH_FLASH = 0, /**< Save to the flash filesystem. */
    JZ_SMART_TRACK_CFG_SAVE_PATH_SD = 1,    /**< Save to the microSD card. */
} jz_smart_track_cfg_save_path_t;

/**
 * @brief Encoded format of captured pictures.
 */
typedef enum {
    JZ_SMART_TRACK_CFG_PIC_TYPE_JPEG = 0, /**< Save JPEG files only. */
    JZ_SMART_TRACK_CFG_PIC_TYPE_NV12 = 1, /**< Save raw NV12 files only. */
    JZ_SMART_TRACK_CFG_PIC_TYPE_BOTH = 2, /**< Save both JPEG and NV12 files. */
} jz_smart_track_cfg_pic_type_t;

/**
 * @brief Picture capture configuration.
 */
typedef struct {
    uint8_t save_path;  /**< One of JZ_SMART_TRACK_CFG_SAVE_PATH_xxx. */
    uint8_t pic_type;   /**< One of JZ_SMART_TRACK_CFG_PIC_TYPE_xxx. */
    uint16_t pic_count; /**< Pictures to save; 0 keeps saving until stopped. */
} jz_smart_track_cfg_t;

/**
 * @brief Validate and persist the picture capture configuration.
 *
 * Out-of-range values are replaced by their defaults and the result is written
 * to /fs/smart_track/config/smart_track_param.json. On success the saved
 * values also become the configuration returned by jz_smart_track_cfg_get().
 *
 * @param config Configuration to save.
 * @return 0 on success, -1 when @p config is NULL or the file cannot be written.
 */
int jz_smart_track_cfg_save(const jz_smart_track_cfg_t *config);

/**
 * @brief Get the active picture capture configuration.
 *
 * The configuration file is loaded lazily on the first call; when it is
 * missing or invalid the built-in defaults (SD card, JPEG, keep saving) are
 * used.
 *
 * @return Pointer to the internal configuration; never NULL.
 */
jz_smart_track_cfg_t *jz_smart_track_cfg_get(void);

#endif /* __SMART_TRACK_CFG_H__ */
