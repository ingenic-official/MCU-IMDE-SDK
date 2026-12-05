/*
 * Copyright (c) 2021, Ingenic Semiconductor
 *
 */

#ifndef IM_RAMDISK_DEVICES_H
#define IM_RAMDISK_DEVICES_H

#include <stdint.h>

#include "im_config.h"
#include "lib/im_ramdisk.h"

#ifndef CONFIG_RAMDISK_DEVICE_SIZE
#define RAMDISK_DEVICE_SIZE             (1*1024*1024)
#else
#define RAMDISK_DEVICE_SIZE             CONFIG_RAMDISK_DEVICE_SIZE
#endif

/**
 * @brief Initialize the singleton DFS RAM disk device.
 *
 * This creates the RAM disk backing store and, when the FatFs backend is
 * enabled, registers the default RAM disk block partition.
 *
 * @return 0 on success, otherwise a negative IM_ERR_* value.
 *
 * @note Call from filesystem initialization context after the C runtime and
 *       heap are ready. The function is not intended for interrupt context.
 *       Calling it again after successful initialization is a no-op.
 */
int ramdisk_devices_init(void);

/**
 * @brief Deinitialize the singleton DFS RAM disk device.
 *
 * This unregisters RAM disk partitions and releases the RAM disk backing store.
 *
 * @return 0 on success, otherwise a negative IM_ERR_* value.
 *
 * @note Call only after users of the mounted RAM disk have been stopped or
 *       unmounted. The function is not intended for interrupt context.
 */
int ramdisk_devices_deinit(void);

/**
 * @brief Get the active DFS RAM disk descriptor.
 *
 * @return RAM disk descriptor owned by this module, or NULL if the RAM disk has
 *         not been initialized.
 *
 * @note The returned descriptor must not be freed or modified by the caller.
 */
struct ramdisk_block *ramdisk_devices_info(void);

/**
 * @brief Read bytes from the active DFS RAM disk by absolute RAM address.
 *
 * @param address Absolute address inside the active RAM disk memory range.
 * @param length Number of bytes to read.
 * @param buffer Destination buffer. Must be non-NULL when @p length is not 0.
 *
 * @return 0 on success, otherwise a negative IM_ERR_* value.
 *
 * @note Call after ramdisk_devices_init() and before ramdisk_devices_deinit().
 *       This bridge API keeps the legacy DFS block driver address convention:
 *       @p address is an absolute RAM address, not a logical block offset.
 *       The function is not intended for interrupt context.
 */
int ramdisk_device_block_read(uint32_t address, uint32_t length, void *buffer);

/**
 * @brief Write bytes to the active DFS RAM disk by absolute RAM address.
 *
 * @param address Absolute address inside the active RAM disk memory range.
 * @param length Number of bytes to write.
 * @param buffer Source buffer. Must be non-NULL when @p length is not 0.
 *
 * @return 0 on success, otherwise a negative IM_ERR_* value.
 *
 * @note Call after ramdisk_devices_init() and before ramdisk_devices_deinit().
 *       This bridge API keeps the legacy DFS block driver address convention:
 *       @p address is an absolute RAM address, not a logical block offset.
 *       The function is not intended for interrupt context.
 */
int ramdisk_device_block_write(uint32_t address, uint32_t length,
                               const void *buffer);

/**
 * @brief Erase bytes in the active DFS RAM disk by absolute RAM address.
 *
 * @param address Absolute address inside the active RAM disk memory range.
 * @param length Number of bytes to erase.
 *
 * @return 0 on success, otherwise a negative IM_ERR_* value.
 *
 * @note Call after ramdisk_devices_init() and before ramdisk_devices_deinit().
 *       This bridge API keeps the legacy DFS block driver address convention:
 *       @p address is an absolute RAM address, not a logical block offset.
 *       The function is not intended for interrupt context.
 */
int ramdisk_device_block_erase(uint32_t address, uint32_t length);

#endif /* IM_RAMDISK_DEVICES_H */
