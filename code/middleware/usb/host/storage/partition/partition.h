#ifndef _USB_MSD_PARTITION_H_
#define _USB_MSD_PARTITION_H_

#include <usb/host_mass_storage.h>

/*
 * Hooks required by the usb-storage driver (see
 * code/include/usb/host_mass_storage.h). partition.c bridges a raw LUN to the
 * SDK storage/DFS stack; it is only built with
 * CONFIG_USB_HOST_MASS_STORAGE_AUTO_MOUNT. Without that option the application
 * implements these two functions itself.
 */

/**
 * Bind a discovered USB mass-storage LUN to the SDK storage/DFS stack.
 *
 * The hook is called from the driver's scan thread after @p dev has been
 * initialized and marked as bound. It registers the raw block device, parses
 * and publishes partitions, and may mount filesystems; consequently it may
 * block and must not be called from interrupt context.
 *
 * @param[in] dev  Driver-owned, initialized LUN descriptor. It must be
 *                 non-NULL, have an index in [0, USB_STORAGE_MAX_LUNS), and
 *                 remain valid until this function returns. The descriptor
 *                 must be in the driver's bind-pending state; callers must
 *                 not pass an arbitrary or already-released descriptor.
 * @return 0 on success; otherwise a negative errno value. -EINVAL indicates
 *         an invalid @p dev or LUN index, -ENOMEM allocation failure, and
 *         other negative values report registration/publication failures
 *         (for example -EEXIST, -EBUSY, -ENODEV, -ENOENT, or -EIO).
 * @note If this function succeeds, the driver will later call
 *       usb_host_mass_storage_unlink() for the same descriptor before it is
 *       released.
 */
int usb_host_mass_storage_link_bind(struct usb_storage_device *dev);

/**
 * Unlink a USB mass-storage LUN from the SDK storage/DFS stack.
 *
 * The hook is called from the driver's disconnect thread after USB transfers
 * have been stopped. It may unmount filesystems, unregister devices, and
 * reclaim resources, so it may block and must not be called from interrupt
 * context.
 *
 * @param[in] dev  The same driver-owned, initialized descriptor previously
 *                 passed successfully to usb_host_mass_storage_link_bind().
 *                 It must be non-NULL, have a valid LUN index, and remain
 *                 valid for the duration of this call. Passing an arbitrary,
 *                 released, or already-unbound descriptor is invalid.
 * @return This function has no return value. It always completes the driver's
 *         unbind notification; callers must not access @p dev after return.
 * @note The driver waits for the unbind notification for at most
 *       USB_STORAGE_UNBIND_WAIT_TIMEOUT. If cleanup exceeds that limit, the
 *       driver force-releases the descriptor and any subsequent access is
 *       invalid.
 */
void usb_host_mass_storage_unlink(struct usb_storage_device *dev);

#endif /* _USB_MSD_PARTITION_H_ */
