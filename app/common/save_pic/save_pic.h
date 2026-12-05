#ifndef SAVE_PIC_H
#define SAVE_PIC_H

#include <stddef.h>

/**
 * Save one raw frame to a .raw file on the SD card.
 * Failures are logged inside this function; the caller ignores the return value.
 *
 * @param name Filename prefix, chosen by the caller to reflect the business meaning.
 * @param data Start address of the raw image data.
 * @param size Size of the raw image data.
 * @param w Image width.
 * @param h Image height.
 */
void im_save_pic_save_raw(const char *name, const void *data, size_t size, int w, int h);

#endif
