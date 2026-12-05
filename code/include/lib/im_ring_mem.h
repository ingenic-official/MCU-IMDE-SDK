#ifndef IM_RING_MEM_H
#define IM_RING_MEM_H

#include <stddef.h>
#include <stdint.h>
#include <im_error.h>

/**
 * @file im_ring_mem.h
 * @brief Byte-oriented single-producer/single-consumer ring buffer.
 *
 * The ring is a fixed-size byte FIFO built on caller-provided storage. Write
 * and read positions are free-running byte counters that are never reduced, so
 * the stored-data offset is @c pos @c % @c mem_size and no power-of-two masking
 * is applied by these helpers.
 *
 * @note These helpers do not lock and do not use atomic accesses; the caller
 *       must serialize concurrent writers/readers. The USB audio callers hold
 *       their stream lock around every ring operation, and a ring must only
 *       ever have one writer and one reader.
 */

/**
 * @brief Ring buffer control block.
 */
struct ring_mem {
    unsigned long mem_addr;   /**< Backing storage base address as passed to im_ring_mem_init(). */
    size_t mem_size;          /**< Storage size in bytes; zero makes the ring unusable. */
    size_t write_pos;         /**< Free-running write counter; offset is write_pos % mem_size. */
    size_t read_pos;          /**< Free-running read counter; offset is read_pos % mem_size. */
    uint8_t *write_addr;      /**< CPU address used by im_ring_mem_write(); defaults to mem. */
    uint8_t *read_addr;       /**< CPU address used by im_ring_mem_read(); defaults to mem. */
};

/**
 * @brief Statically initialize a ring object over a caller-provided array.
 * @param ringname Name of the @c struct @c ring_mem object to define.
 * @param _array Backing array; its size becomes @c mem_size.
 */
#define DEFINE_RING_MEM(ringname, _array) \
    struct ring_mem ringname = { \
        .mem_addr = (unsigned long)(_array), \
        .mem_size = sizeof(_array), \
        .write_pos = 0, \
        .read_pos = 0, \
        .write_addr = (uint8_t *)(_array), \
        .read_addr = (uint8_t *)(_array), \
    }

/**
 * @brief Initialize a single-producer/single-consumer ring buffer.
 * @param ring Ring object, non-NULL.
 * @param mem Backing storage, non-NULL and valid while the ring is used.
 * @param size Storage size in bytes; nonzero power of two, at most SIZE_MAX/2.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if @p ring or @p mem is
 *         NULL. @p size is stored as given and is not range-checked here; a
 *         zero size leaves the ring permanently empty.
 * @note Reinitialization and virtual-address changes require both sides to stop.
 */
error_code_t im_ring_mem_init(struct ring_mem *ring, void *mem, size_t size);

/**
 * @brief Get the number of bytes available to read.
 * @param ring Ring object; may be NULL.
 * @return Bytes that can be handed to im_ring_mem_read() in one call, or 0 if
 *         @p ring is NULL, uninitialized, empty, or its positions are
 *         inconsistent. This is a byte count, never an error code.
 * @note The caller must hold whatever lock serializes the opposite side.
 */
size_t im_ring_mem_readable_size(const struct ring_mem *ring);

/**
 * @brief Get the number of bytes that can still be written.
 * @param ring Ring object; may be NULL.
 * @return Free space in bytes, i.e. @c mem_size minus the readable size, or 0
 *         if @p ring is NULL, uninitialized, or full. This is a byte count,
 *         never an error code.
 * @note The caller must hold whatever lock serializes the opposite side.
 */
size_t im_ring_mem_writable_size(const struct ring_mem *ring);

/**
 * @brief Store bytes into the ring for a later read.
 *
 * At most @p size bytes are copied; the copy stops early when the ring fills
 * up, and the write position advances by the number of bytes actually stored.
 * Wrapping is handled internally, so one call may split the copy across the
 * end of the storage.
 *
 * @param ring Ring object, non-NULL and initialized.
 * @param buf Source buffer, or NULL to advance the write position without
 *            copying, committing up to @p size bytes of whatever the backing
 *            storage already contains. Any other value must be readable for
 *            the returned number of bytes.
 * @param size Maximum number of bytes to store (byte count, not samples or
 *             frames); 0 stores nothing.
 * @return Number of bytes stored, in the range 0 to @p size. 0 means nothing
 *         was stored (NULL/uninitialized ring, @p size is 0, or the ring is
 *         full); with a NULL @p buf this is the number of bytes committed.
 *         There is no error code and no negative return value. Callers that
 *         must detect truncation should compare the result to @p size.
 * @note Single producer only. Callers must hold the same lock used by the
 *       reading side (the USB audio callers hold their stream lock).
 */
size_t im_ring_mem_write(struct ring_mem *ring, const void *buf, size_t size);

/**
 * @brief Take bytes out of the ring.
 *
 * At most @p size bytes are copied; the copy stops early when the ring runs
 * dry, and the read position advances by the number of bytes actually taken.
 * Wrapping is handled internally, so one call may split the copy across the
 * end of the storage.
 *
 * @p buf may be NULL to discard data: the read position is advanced by up to
 * @p size bytes without copying anything. The USB audio callers use this to
 * drop stale samples when a playback request would overrun the ring.
 *
 * @param ring Ring object, non-NULL and initialized.
 * @param buf Destination buffer, or NULL to discard up to @p size bytes
 *            without copying. Any other value must be writable for the
 *            returned number of bytes.
 * @param size Maximum number of bytes to take (byte count, not samples or
 *             frames); 0 takes nothing.
 * @return Number of bytes taken, in the range 0 to @p size. 0 means nothing
 *         was taken (NULL/uninitialized ring, @p size is 0, or the ring is
 *         empty); with a NULL @p buf this is the number of bytes discarded.
 *         There is no error code and no negative return value. Callers that
 *         must detect underrun should compare the result to @p size.
 * @note Single consumer only. Callers must hold the same lock used by the
 *       writing side (the USB audio callers hold their stream lock).
 */
size_t im_ring_mem_read(struct ring_mem *ring, void *buf, size_t size);

/**
 * @brief Override the CPU address used for writes.
 *
 * Needed when the CPU-side address for writes differs from the storage base
 * passed to im_ring_mem_init(), for example with an alias or DMA buffer. Only
 * the pointer is replaced; the size, positions, and buffer contents are left
 * untouched.
 *
 * @param ring Ring object; NULL is ignored.
 * @param write_addr New write-side base address, indexed by
 *                   @c write_pos @c % @c mem_size. NULL clears it, after which
 *                   im_ring_mem_write() returns 0 until it is set again.
 * @note Must be called while both sides are stopped, before resuming ring
 *       traffic.
 */
void im_ring_mem_set_virt_addr_for_write(struct ring_mem *ring, void *write_addr);

/**
 * @brief Override the CPU address used for reads.
 * @param ring Ring object; NULL is ignored.
 * @param read_addr New read-side base address, indexed by
 *                  @c read_pos @c % @c mem_size. NULL clears it, after which
 *                  im_ring_mem_read() returns 0 until it is set again.
 * @note Must be called while both sides are stopped, before resuming ring
 *       traffic.
 */
void im_ring_mem_set_virt_addr_for_read(struct ring_mem *ring, void *read_addr);

/**
 * @brief Drop all readable data, leaving the ring empty.
 *
 * Sets the read position to the current write position, so every byte becomes
 * writable again and im_ring_mem_readable_size() reports 0. The backing storage
 * contents are not modified. Positions are not reset to zero.
 *
 * @param ring Ring object; NULL is ignored.
 * @note The caller must serialize this against concurrent writers/readers.
 */
void im_ring_mem_clean(struct ring_mem *ring);

#endif /* IM_RING_MEM_H */
