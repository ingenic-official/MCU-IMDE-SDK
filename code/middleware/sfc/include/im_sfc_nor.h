/**
 * @file im_sfc_nor.h
 * @brief Object-oriented SPI NOR Flash middleware built on Common SFC.
 */
#ifndef IM_SFC_NOR_H
#define IM_SFC_NOR_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"
#include "im_sfc.h"
#include "os/mutex.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Burner parameter-block magic and version accepted by this layer. */
#define IM_SFC_NOR_MAGIC                (0x726f6eU)
#define IM_SFC_NOR_VERSION              (2U)

/** @brief Maximum partitions inside one Burner parameter block. */
#define IM_SFC_NOR_PARTITION_MAX        (10U)

/** @brief NOR size above which the 4-byte address mode is entered. */
#define IM_SFC_NOR_SIZE_16M             (0x1000000U)

/** @brief Default high-speed SFC bus clock requested after chip matching. */
#define IM_SFC_NOR_DEFAULT_CLOCK_HZ     (100U * 1000000U)

#define IM_SFC_NOR_CMD_RESET_ENABLE      (0x66U)
#define IM_SFC_NOR_CMD_RESET             (0x99U)
#define IM_SFC_NOR_CMD_READ_ID           (0x9FU)
#define IM_SFC_NOR_CMD_READ_STATUS       (0x05U)
#define IM_SFC_NOR_CMD_READ_STATUS_1     (0x35U)
#define IM_SFC_NOR_CMD_READ_STATUS_2     (0x15U)
#define IM_SFC_NOR_CMD_READ_DEFAULT      (0x03U)
#define IM_SFC_NOR_CMD_DIE_SELECT        (0xC2U)
#define IM_SFC_NOR_CMD_READ_DIE_ID       (0xF8U)
#define IM_SFC_NOR_DEFAULT_ADDRESS_BYTES (3U)

/** @brief Legacy NOR CDT entry indices; the order matches the old driver table. */
enum {
    IM_SFC_NOR_CDT_RESET_ENABLE = 0U,
    IM_SFC_NOR_CDT_RESET,
    IM_SFC_NOR_CDT_READ_ID,
    IM_SFC_NOR_CDT_GET_STATUS,
    IM_SFC_NOR_CDT_GET_STATUS_1,
    IM_SFC_NOR_CDT_GET_STATUS_2,
    IM_SFC_NOR_CDT_READ_STANDARD,
    IM_SFC_NOR_CDT_READ_QUAD,
    IM_SFC_NOR_CDT_WRITE_STANDARD_ENABLE,
    IM_SFC_NOR_CDT_WRITE_STANDARD,
    IM_SFC_NOR_CDT_WRITE_STANDARD_FINISH,
    IM_SFC_NOR_CDT_WRITE_QUAD_ENABLE,
    IM_SFC_NOR_CDT_WRITE_QUAD,
    IM_SFC_NOR_CDT_WRITE_QUAD_FINISH,
    IM_SFC_NOR_CDT_ERASE_WRITE_ENABLE,
    IM_SFC_NOR_CDT_ERASE,
    IM_SFC_NOR_CDT_ERASE_FINISH,
    IM_SFC_NOR_CDT_QUAD_SET_ENABLE,
    IM_SFC_NOR_CDT_QUAD_SET,
    IM_SFC_NOR_CDT_QUAD_FINISH,
    IM_SFC_NOR_CDT_QUAD_GET,
    IM_SFC_NOR_CDT_WRITE_ENABLE,
    IM_SFC_NOR_CDT_EN_4BYTE,
    IM_SFC_NOR_CDT_CHIP_ERASE_WRITE_ENABLE,
    IM_SFC_NOR_CDT_CHIP_ERASE,
    IM_SFC_NOR_CDT_CHIP_ERASE_FINISH,
    IM_SFC_NOR_CDT_DIE_SELECT,
    IM_SFC_NOR_CDT_READ_ACTIVE_DIE_ID,
    IM_SFC_NOR_CDT_XIP_PRESET,
    IM_SFC_NOR_CDT_INDEX_MAX,
};

/** NOR middleware lifecycle state. */
typedef enum {
    IM_SFC_NOR_STATE_UNINITIALIZED = 0U, /**< The NOR object has not been initialized. */
    IM_SFC_NOR_STATE_READY = 1U,         /**< The NOR object is initialized and accepts operations. */
    IM_SFC_NOR_STATE_BUSY = 2U,          /**< A NOR operation is currently active. */
    IM_SFC_NOR_STATE_ERROR = 3U,         /**< The NOR object is in an invalid runtime state. */
    IM_SFC_NOR_STATE_XIP = 4U,           /**< XIP continuous-read mode is active; data operations are rejected. */
} im_sfc_nor_state_t;

/*
 * The structs below mirror the old burner_params binary layout. Field order,
 * types and implicit padding must stay unchanged so existing burn-in
 * artifacts remain readable; do not reorder or pack them.
 */

/** One SPI command descriptor. */
typedef struct {
    uint16_t command;          /**< SPI command code. */
    uint8_t dummy_bytes;       /**< Dummy cycles following the address phase. */
    uint8_t address_bytes;     /**< Flash address width in bytes; 0 means none. */
    uint8_t transfer_mode;     /**< SPI line mode, matching hal_sfc_transfer_mode_t. */
} im_sfc_nor_cmd_info_t;

/** One status-register command descriptor. */
typedef struct {
    uint16_t command;          /**< SPI command code. */
    uint8_t bit_shift;         /**< Bit shift of the manipulated status bit. */
    uint8_t mask;              /**< Bit mask of the manipulated status bit. */
    uint8_t value;             /**< Value applied to the masked status bit. */
    uint8_t length;            /**< Number of data bytes written for this command. */
    uint8_t dummy;             /**< Dummy cycles for this command. */
} im_sfc_nor_st_info_t;

/** Complete Flash command and timing description. */
typedef struct {
    char name[32];                            /**< Flash part name. */
    uint32_t id;                              /**< JEDEC chip ID used for matching. */
    im_sfc_nor_cmd_info_t read_standard;      /**< Standard single-line read command. */
    im_sfc_nor_cmd_info_t read_quad;          /**< Quad read command. */
    im_sfc_nor_cmd_info_t write_standard;     /**< Standard single-line program command. */
    im_sfc_nor_cmd_info_t write_quad;         /**< Quad program command. */
    im_sfc_nor_cmd_info_t sector_erase;       /**< Sector erase command. */
    im_sfc_nor_cmd_info_t write_enable;       /**< Write-enable command. */
    im_sfc_nor_cmd_info_t enter_4byte;        /**< Enter 4-byte address mode command. */
    im_sfc_nor_st_info_t quad_set;            /**< Quad-enable status write command. */
    im_sfc_nor_st_info_t quad_get;            /**< Quad-enable status poll command. */
    im_sfc_nor_st_info_t busy;                /**< Busy status poll command. */
    uint16_t quad_ops_mode;                   /**< 0: command-based quad, 1: status-register quad. */
    uint16_t addr_ops_mode;                   /**< Address-mode entry policy: 0 direct, 1 write-enable first, else skip. */
    uint32_t t_chsh;                          /**< CS hold time in nanoseconds. */
    uint32_t t_slch;                          /**< CS setup time in nanoseconds. */
    uint32_t t_shsl_read;                     /**< CS deselect interval for reads in nanoseconds. */
    uint32_t t_shsl_write;                    /**< CS deselect interval for writes in nanoseconds. */
    uint32_t chip_size;                       /**< Total Flash size in bytes. */
    uint32_t page_size;                       /**< Program page size in bytes. */
    uint32_t erase_size;                      /**< Erase block size in bytes. */
    uint8_t chip_erase_cmd;                   /**< Whole-chip erase command. */
} im_sfc_nor_flash_info_t;

/** One NOR partition descriptor. */
typedef struct {
    char name[32];            /**< Partition name. */
    uint32_t size;            /**< Partition size in bytes. */
    uint32_t offset;          /**< Partition offset in bytes. */
    uint32_t mask_flags;      /**< Partition access-mode flags. */
    uint32_t manager_mode;    /**< Partition management mode. */
} im_sfc_nor_partition_t;

/** Partition table stored inside the Burner parameter block. */
typedef struct {
    im_sfc_nor_partition_t partition[IM_SFC_NOR_PARTITION_MAX];   /**< Partition descriptors. */
    uint32_t num_partition_info;                                  /**< Number of valid descriptors. */
} im_sfc_nor_partitions_t;

/** Private NOR data stored inside the Burner parameter block. */
typedef struct {
    uint32_t fs_erase_size; /**< Erase size requested by the file system layer. */
    uint8_t uk_quad;        /**< Quad-mode preference from the burn-in tool. */
} im_sfc_nor_private_data_t;

/** Complete Burner parameter block read from the configured parameter-block offset. */
typedef struct {
    uint32_t magic;                           /**< Must equal IM_SFC_NOR_MAGIC. */
    uint32_t version;                         /**< Must equal IM_SFC_NOR_VERSION. */
    im_sfc_nor_flash_info_t flash_info;       /**< Flash command and timing description. */
    im_sfc_nor_partitions_t partitions;       /**< Partition table. */
    im_sfc_nor_private_data_t private_data;   /**< Private NOR data. */
} im_sfc_nor_burner_params_t;

/** NOR middleware initialization configuration. */
typedef struct {
    im_sfc_config_t sfc_config;   /**< Common SFC configuration applied to the embedded SFC object. */
    uint32_t clock_rate_hz;       /**< Bus clock after chip matching; 0 keeps the im_sfc_init
                                   *   clock and its timings. */
    uint32_t param_offset;        /**< Flash offset of the Burner parameter block; defaults to CONFIG_MIDDLEWARE_SFC_NOR_PARAM_OFFSET. */
    uint8_t sample_delay_work;    /**< Sampling delay applied with clock_rate_hz; 0 selects the SDK default. */
} im_sfc_nor_config_t;

/**
 * @brief NOR middleware object; one zero-initialized instance per device.
 * @warning Allocate one object per active NOR device and do not modify its
 *          fields directly; use the public accessors for runtime state.
 * @note The embedded Common SFC object (sfc) is owned by this NOR object and
 *       remains public for advanced direct use.
 */
typedef struct im_sfc_nor {
    /* User-visible snapshots. Read-only after im_sfc_nor_init(). */
    im_sfc_nor_flash_info_t flash_info;    /**< Flash command and timing snapshot from the parameter block. */
    im_sfc_nor_partitions_t partitions;    /**< Partition table snapshot from the parameter block. */
    uint32_t chip_id;                      /**< JEDEC chip ID detected during initialization. */
    bool quad_supported;                   /**< Quad-mode preference from the parameter block private data. */
    bool quad_enabled;                     /**< Whether quad mode was entered successfully. */
    bool address_4byte;                    /**< Whether the 4-byte address mode was entered. */

    /* Embedded Common SFC object owned by this device; public for advanced
     * direct use (top-level passthrough). */
    im_sfc_t sfc;

    /* Internal serialization. */
    struct mutex lock;                     /**< Serializes complete Flash operations on this device. */

    /* Internal state exposed through im_sfc_nor_get_state(). */
    volatile im_sfc_nor_state_t state;     /**< Current NOR middleware lifecycle state. */
} im_sfc_nor_t;

/*
 * Public API conventions:
 * - Flash operations hold the NOR device lock for their whole duration.
 * - read/write/erase: on failure the object stays READY for retry unless the
 *   embedded Common SFC object enters ERROR, which also forces ERROR; recover
 *   with im_sfc_nor_deinit().
 * - Error mapping: IM_ERR_INVALID_PARAM for bad arguments,
 *   IM_ERR_NOT_READY / IM_ERR_INVALID_STATE / IM_ERR_BUSY for state
 *   violations, IM_ERR_TIMEOUT on wait expiry, IM_ERR_IO or an SFC HAL error
 *   on hardware failures.
 */

/**
 * @brief Fill a NOR initialization configuration with default values.
 * @param config_out Configuration to fill; must not be NULL.
 * @return IM_OK, or IM_ERR_INVALID_PARAM if config_out is NULL.
 */
error_code_t im_sfc_nor_config_default(im_sfc_nor_config_t *config_out);

/**
 * @brief Initialize one NOR device and its embedded Common SFC object.
 * @param nor Zero-initialized NOR object.
 * @param config Initialization configuration, copied for this device.
 * @return IM_OK on success; additionally IM_ERR_ALREADY_EXISTS,
 *         IM_ERR_NO_MEMORY, IM_ERR_NOT_FOUND or an SFC/CPM error, plus the
 *         common mapping above.
 * @note Initialization probes the Flash (parameter block read and JEDEC ID
 *       match) and applies the chip clock/timing, quad and 4-byte address
 *       mode. Success leaves the object READY.
 */
error_code_t im_sfc_nor_init(im_sfc_nor_t *nor, const im_sfc_nor_config_t *config);

/**
 * @brief Deinitialize one NOR device and release its resources.
 * @param nor Initialized NOR object.
 * @return IM_OK on success, or an error per the conventions above.
 * @note Also allowed from the XIP state (force exit). The Flash chip itself
 *       is left in its current mode.
 */
error_code_t im_sfc_nor_deinit(im_sfc_nor_t *nor);

/**
 * @brief Switch the NOR bus clock and re-derive the dependent encodings.
 * @param nor Initialized NOR object.
 * @param clock_rate_hz Bus clock in Hz, clamped to what the matched Flash
 *        supports (104MHz in quad mode, 50MHz otherwise); 0 keeps the rate.
 * @param sample_delay Sampling delay for the new clock.
 * @param actual_hz_out Receives the clock the CPM programmed after clamping and
 *        divider rounding; may be NULL.
 * @return IM_OK on success, IM_ERR_NOT_READY, IM_ERR_BUSY (also while in XIP),
 *         IM_ERR_INVALID_STATE in the ERROR state, or a CPM/HAL error.
 * @note Call from task context. Returns IM_ERR_BUSY immediately if the device
 *       lock cannot be acquired. Checks the device state while holding the lock.
 * @note CE hold/setup/deselect are re-derived from flash_info against the
 *       programmed clock; device_config.ce_* needs no caller update.
 */
error_code_t im_sfc_nor_clock_config(im_sfc_nor_t *nor,
                                     uint32_t clock_rate_hz,
                                     uint8_t sample_delay,
                                     uint32_t *actual_hz_out);

/**
 * @brief Read the current NOR middleware runtime state.
 * @param nor NOR middleware object.
 * @return Current runtime state; a NULL object returns
 *         IM_SFC_NOR_STATE_UNINITIALIZED.
 */
im_sfc_nor_state_t im_sfc_nor_get_state(const im_sfc_nor_t *nor);

/**
 * @brief Read data from the NOR Flash.
 * @param nor NOR object in the READY state.
 * @param address Flash byte address; address + length must not exceed the chip size.
 * @param length Number of bytes to read, nonzero.
 * @param buffer Destination buffer for the read data.
 * @param timeout_ms Completion timeout; zero selects the Common SFC default.
 * @return IM_OK on success, or an error per the conventions above.
 * @note Uses the quad read command when quad_enabled, standard otherwise.
 * @note The data path follows the transfer size; the caller makes no data-path
 *       or alignment decision.
 */
error_code_t im_sfc_nor_read(im_sfc_nor_t *nor,
                             uint32_t address,
                             uint32_t length,
                             uint8_t *buffer,
                             uint32_t timeout_ms);

/**
 * @brief Program data into the NOR Flash page by page.
 * @param nor NOR object in the READY state.
 * @param address Flash byte address; may be unaligned within a page, and
 *        address + length must not exceed the chip size.
 * @param length Number of bytes to write, nonzero.
 * @param buffer Source buffer.
 * @param timeout_ms Completion timeout per page transfer; zero selects the
 *        Common SFC default.
 * @return IM_OK on success, or an error per the conventions above.
 * @note Writes never cross a page boundary and follow quad_enabled; the whole
 *       range may span pages in one call.
 * @note Each page program stays below IM_SFC_DMA_MIN_LENGTH, so writes run on
 *       the CPU FIFO; the Flash program time dominates the phase anyway.
 */
error_code_t im_sfc_nor_write(im_sfc_nor_t *nor,
                              uint32_t address,
                              uint32_t length,
                              const uint8_t *buffer,
                              uint32_t timeout_ms);

/**
 * @brief Erase NOR Flash blocks.
 * @param nor NOR object in the READY state.
 * @param address Flash byte address, must be erase_size aligned.
 * @param length Nonzero multiple of erase_size; address + length must not
 *        exceed the chip size.
 * @param timeout_ms Completion timeout per block; zero selects the Common SFC
 *        default.
 * @return IM_OK on success, or an error per the conventions above.
 */
error_code_t im_sfc_nor_erase(im_sfc_nor_t *nor,
                              uint32_t address,
                              uint32_t length,
                              uint32_t timeout_ms);

/**
 * @brief Enter XIP continuous-read mode on the NOR Flash.
 * @param nor NOR object in the READY state.
 * @param config XIP configuration; NULL uses the default 0xEB quad I/O phase.
 *        An explicit config is used as given, except address_width and
 *        preset_cdt_index, which are derived by this layer.
 * @return IM_OK on success, or an error per the conventions above.
 * @note Success puts the object in the XIP state; data operations then return
 *       IM_ERR_BUSY until im_sfc_nor_xip_disable() succeeds.
 * @note IM_OK only confirms the controller-side enable; the caller must verify
 *       XIP by reading the mapped window and disable it on failure. Dual
 *       fallback is caller-driven.
 */
error_code_t im_sfc_nor_xip_enable(im_sfc_nor_t *nor,
                                   const im_sfc_xip_config_t *config);

/**
 * @brief Exit XIP continuous-read mode and return the object to READY.
 * @param nor NOR middleware object in the XIP state.
 * @param timeout_ms Completion timeout; zero selects the Common SFC default.
 * @return IM_OK on success, or an error per the conventions above.
 * @note On failure the object stays in the XIP state for retry unless it
 *       entered ERROR, in which case recover with im_sfc_nor_deinit().
 */
error_code_t im_sfc_nor_xip_disable(im_sfc_nor_t *nor, uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif

#endif /* IM_SFC_NOR_H */
