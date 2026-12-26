/**
 * @file smart_track_model_loader.h
 * @brief Load the smart-track model image from a raw Flash partition.
 *
 * The combined TNPU MGK, the motor INI and the AE INI are packed into one self-describing
 * "MOBL" image by tools/pack_smart_track_bin.py and stored in the raw Burner
 * partition named smart_track. The image is read through the SFC middleware
 * (NOR or NAND, whichever Kconfig selects) without DFS/FatFs: the TNPU
 * multi-object interface accepts a model buffer
 * directly when model_size is nonzero and model_path[0]/[1] hold the buffer
 * virtual/physical address.
 *
 * Image layout (little endian, 1-byte packed), shared with the packer:
 *
 *     header:  magic("MOBL") version_major version_minor reserved[2] entry_count
 *     entries: entry_count * { name[32] offset size crc32 }
 *     data:    entry payloads concatenated
 *
 * entry offset is relative to the partition start, and every entry must lie
 * completely inside the partition. The motor INI entry is stored as plain text
 * and parsed from RAM by the motor configuration module. The AE entry carries the
 * same INI text the filesystem build keeps on /fs and is handed to
 * im_ae_init_from_buf(), which parses it during the call and does not retain the
 * buffer.
 */
#ifndef __SMART_TRACK_MODEL_LOADER_H__
#define __SMART_TRACK_MODEL_LOADER_H__

#include <stdint.h>

#include "im_error.h"

/** @brief Burner partition that holds the model image. */
#define SMART_TRACK_MODEL_PARTITION_NAME "smart_track"

/** @brief Model image magic, 'M' 'O' 'B' 'L' in little endian. */
#define SMART_TRACK_MODEL_IMAGE_MAGIC      0x4C424F4DU
#define SMART_TRACK_MODEL_IMAGE_VERSION_MAJOR 1U
#define SMART_TRACK_MODEL_IMAGE_VERSION_MINOR 0U

/** @brief Maximum entry name length, including the terminator. */
#define SMART_TRACK_MODEL_NAME_MAX         32U
/** @brief Maximum number of entries in one image. */
#define SMART_TRACK_MODEL_ENTRY_MAX        8U
/** @brief Alignment the TNPU model buffers require. */
#define SMART_TRACK_MODEL_ALIGNMENT        64U

/** @brief Entry names, kept in sync with tools/pack_smart_track_bin.py. */
#define SMART_TRACK_MODEL_NAME_COMBINED    "combined"
#define SMART_TRACK_MODEL_NAME_MOTOR_CFG   "motor_cfg"
#define SMART_TRACK_MODEL_NAME_AE_CFG      "ae_cfg"

/** @brief One image entry; integers are little endian on Flash. */
typedef struct {
    char name[SMART_TRACK_MODEL_NAME_MAX]; /**< Entry name, NUL padded. */
    uint32_t offset;                       /**< Payload offset from the partition start. */
    uint32_t size;                         /**< Payload size in bytes. */
    uint32_t crc32;                        /**< zlib CRC-32 of the payload. */
} __attribute__((packed)) smart_track_model_entry_t;

/** @brief Image header; it is followed by entry_count entries. */
typedef struct {
    uint32_t magic;      /**< SMART_TRACK_MODEL_IMAGE_MAGIC. */
    uint8_t version_major;
    uint8_t version_minor;
    uint8_t reserved[2];
    uint32_t entry_count;
} __attribute__((packed)) smart_track_model_image_header_t;

/** @brief Payload loaded into RAM. */
typedef struct {
    void *data;    /**< 64-byte aligned payload buffer, or NULL. */
    uint32_t size; /**< Payload size in bytes. */
} smart_track_model_buf_t;

/**
 * @brief Start the SFC device and locate the smart_track partition.
 *
 * Idempotent. Logs the matched Flash part and the Burner partition table so a
 * layout mismatch is visible in the console.
 *
 * @return IM_OK, or the SFC device start error, IM_ERR_NOT_FOUND when the
 *         partition is missing, or IM_ERR_NO_MEMORY. On NAND, factory bad
 *         blocks inside the partition are reported as warnings.
 */
error_code_t smart_track_model_flash_init(void);

/**
 * @brief Print the image header and every entry, verifying each entry CRC.
 *
 * The payload is read into a temporary aligned buffer, so this exercises the
 * same read path as smart_track_model_load().
 *
 * @return IM_OK when the header and every entry are valid, otherwise the first
 *         validation or Flash error.
 */
error_code_t smart_track_model_flash_dump_image(void);

/**
 * @brief Load one entry into a 64-byte aligned buffer.
 *
 * The buffer stays valid until smart_track_model_unload() is called; it must
 * cover the whole lifetime of the TNPU interface instance that receives it.
 *
 * @param name Entry name, for example SMART_TRACK_MODEL_NAME_COMBINED.
 * @param buf  Destination; buf->data and buf->size are set on success.
 * @return IM_OK, IM_ERR_INVALID_PARAM, IM_ERR_NOT_FOUND, IM_ERR_NO_MEMORY,
 *         IM_ERR_IO on an image validation or CRC failure, or a Flash error.
 */
error_code_t smart_track_model_load(const char *name, smart_track_model_buf_t *buf);

/**
 * @brief Release a buffer returned by smart_track_model_load().
 * @param buf Buffer to release; safe on a zeroed or already released buffer.
 */
void smart_track_model_unload(smart_track_model_buf_t *buf);

#endif /* __SMART_TRACK_MODEL_LOADER_H__ */
