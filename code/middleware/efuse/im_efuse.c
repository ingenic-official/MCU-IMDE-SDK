/**
 * @file im_efuse.c
 * @brief EFUSE middleware implementation; see include/im_efuse.h.
 */

#include "im_efuse.h"

#include <inttypes.h>

#include "hal_cpm.h"
#include "hal_efuse.h"
#include "im_log.h"

#define IM_EFUSE_LOG_PREFIX        "EFUSE: "

/* Segment holding one absolute OTP address. */
static const hal_efuse_segment_info_t *im_efuse_segment_at(
    uint32_t offset, uint32_t *segment_offset_out)
{
    hal_efuse_segment_id_t segment;

    for (segment = HAL_EFUSE_SEGMENT_CHIP_ID;
         segment < HAL_EFUSE_SEGMENT_ID_COUNT; segment++) {
        const hal_efuse_segment_info_t *info =
            hal_efuse_get_segment_info(segment);

        if ((info != NULL) && (offset >= info->start_byte) &&
            ((offset - info->start_byte) < info->size_bytes)) {
            if (segment_offset_out != NULL) {
                *segment_offset_out = offset - info->start_byte;
            }
            return info;
        }
    }
    return NULL;
}

static const hal_efuse_segment_info_t *im_efuse_segment_for_range(
    uint32_t offset, uint32_t size_bytes, hal_efuse_segment_id_t *segment_out,
    uint32_t *segment_offset_out)
{
    hal_efuse_segment_id_t segment;

    for (segment = HAL_EFUSE_SEGMENT_CHIP_ID;
         segment < HAL_EFUSE_SEGMENT_ID_COUNT; segment++) {
        const hal_efuse_segment_info_t *info =
            hal_efuse_get_segment_info(segment);

        if ((info != NULL) && (offset >= info->start_byte) &&
            ((offset - info->start_byte) < info->size_bytes) &&
            (size_bytes <= (info->size_bytes - (offset - info->start_byte)))) {
            *segment_out = segment;
            *segment_offset_out = offset - info->start_byte;
            return info;
        }
    }
    return NULL;
}

const char *im_efuse_segment_name(uint32_t offset)
{
    const hal_efuse_segment_info_t *info = im_efuse_segment_at(offset, NULL);

    return (info != NULL) ? info->name : NULL;
}

bool im_efuse_offset_is_writable(uint32_t offset)
{
    const hal_efuse_segment_info_t *info = im_efuse_segment_at(offset, NULL);

    return (info != NULL) && info->is_write_supported;
}

uint32_t im_efuse_offset_capacity(uint32_t offset)
{
    const hal_efuse_segment_info_t *info;
    uint32_t segment_offset = 0U;
    uint32_t capacity;

    info = im_efuse_segment_at(offset, &segment_offset);
    if (info == NULL) {
        return 0U;
    }

    capacity = info->size_bytes - segment_offset;
    if (capacity > IM_EFUSE_MAX_BYTES) {
        capacity = IM_EFUSE_MAX_BYTES;
    }
    return capacity;
}

error_code_t im_efuse_open(im_efuse_handle_t *handle,
                           const hal_efuse_gpio_t *vddq)
{
    bool gate_enabled = false;
    uint32_t rate_hz = 0U;
    error_code_t ret;

    if ((handle == NULL) || handle->is_open) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_cpm_clk_is_enabled(HAL_CPM_ID_GATE_EFUSE, &gate_enabled);
    if (ret != IM_OK) {
        IM_LOGE(IM_EFUSE_LOG_PREFIX "EFUSE gate query failed ret=%d",
                (int)ret);
        return ret;
    }
    if (!gate_enabled) {
        ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_EFUSE);
        if (ret != IM_OK) {
            IM_LOGE(IM_EFUSE_LOG_PREFIX "EFUSE gate enable failed ret=%d",
                    (int)ret);
            return ret;
        }
        handle->gate_enabled = true;
    }

    ret = hal_efuse_handle_init(&handle->hal, hal_efuse_get_instance(), vddq);
    if (ret != IM_OK) {
        IM_LOGE(IM_EFUSE_LOG_PREFIX "handle init failed ret=%d", (int)ret);
        goto fail;
    }
    handle->is_open = true;
    handle->has_vddq = (vddq != NULL);

    ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_H2CLK, &rate_hz);
    if (ret != IM_OK) {
        IM_LOGE(IM_EFUSE_LOG_PREFIX "H2CLK rate query failed ret=%d",
                (int)ret);
        goto fail;
    }
    if (rate_hz == 0U) {
        IM_LOGE(IM_EFUSE_LOG_PREFIX "H2CLK rate unavailable");
        ret = IM_ERR_NOT_READY;
        goto fail;
    }

    ret = hal_efuse_set_timing(&handle->hal, rate_hz);
    if (ret != IM_OK) {
        IM_LOGE(IM_EFUSE_LOG_PREFIX "set timing failed ret=%d rate_hz=%" PRIu32,
                (int)ret, rate_hz);
        goto fail;
    }
    return IM_OK;

fail:
    (void)im_efuse_close(handle);
    return ret;
}

error_code_t im_efuse_close(im_efuse_handle_t *handle)
{
    error_code_t ret = IM_OK;
    error_code_t cleanup_ret;

    if (handle == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    /* A session whose open failed after enabling the gate still has to release
     * it, so close walks the resources instead of trusting is_open alone. */
    if (!handle->is_open && !handle->gate_enabled) {
        return IM_ERR_NOT_READY;
    }

    if (handle->is_open) {
        /* The HAL drives the caller's VDDQ pin low; the pin itself stays owned
         * by the caller, which releases it after this call. */
        ret = hal_efuse_handle_deinit(&handle->hal);
        handle->is_open = false;
    }
    handle->has_vddq = false;

    if (handle->gate_enabled) {
        cleanup_ret = hal_cpm_clk_disable(HAL_CPM_ID_GATE_EFUSE);
        if (ret == IM_OK) {
            ret = cleanup_ret;
        }
        handle->gate_enabled = false;
    }
    return ret;
}

error_code_t im_efuse_read(im_efuse_handle_t *handle, uint32_t offset,
                           uint8_t *buf_out, uint32_t size_bytes)
{
    hal_efuse_segment_id_t segment;
    uint32_t segment_offset = 0U;
    error_code_t ret;

    if ((handle == NULL) || !handle->is_open || (buf_out == NULL) ||
        (size_bytes == 0U) || (size_bytes > IM_EFUSE_MAX_BYTES) ||
        (im_efuse_segment_for_range(offset, size_bytes, &segment,
                                    &segment_offset) == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_efuse_read(&handle->hal, segment, segment_offset, size_bytes,
                         buf_out);
    if (ret != IM_OK) {
        IM_LOGE(IM_EFUSE_LOG_PREFIX "read failed ret=%d offset=0x%" PRIx32
                " size=%" PRIu32, (int)ret, offset, size_bytes);
    }
    return ret;
}

error_code_t im_efuse_read_chip_id(uint32_t buf_size_bytes,
                                  uint8_t *chip_id_out)
{
    const hal_efuse_segment_info_t *info =
        hal_efuse_get_segment_info(HAL_EFUSE_SEGMENT_CHIP_ID);
    const uint32_t chip_id_size = info->size_bytes;
    im_efuse_handle_t handle = {0};
    error_code_t ret;
    error_code_t close_ret;

    /* The width of the Chip ID is a HAL segment property; take it from there
     * instead of a middleware constant so chip variants need no change here.
     * An empty descriptor or one wider than a single transfer cannot be served. */
    if ((chip_id_size == 0U) || (chip_id_size > IM_EFUSE_MAX_BYTES)) {
        IM_LOGE(IM_EFUSE_LOG_PREFIX "CHIP_ID segment size %" PRIu32
                " is out of range", chip_id_size);
        return IM_ERR_UNSUPPORTED;
    }
    if ((chip_id_out == NULL) || (buf_size_bytes < chip_id_size)) {
        return IM_ERR_INVALID_PARAM;
    }

    /* Prepare clock and timing through a read-only session, without a VDDQ pin. */
    ret = im_efuse_open(&handle, NULL);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_efuse_read_segment(&handle.hal, HAL_EFUSE_SEGMENT_CHIP_ID,
                                 chip_id_out, chip_id_size);

    /* Always release the session, preserving a read failure as the primary error. */
    close_ret = im_efuse_close(&handle);
    if ((ret == IM_OK) && (close_ret != IM_OK)) {
        ret = close_ret;
    }
    return ret;
}

error_code_t im_efuse_write(im_efuse_handle_t *handle, uint32_t offset,
                            const uint8_t *buf, uint32_t size_bytes)
{
    const hal_efuse_segment_info_t *segment_info;
    hal_efuse_segment_id_t segment;
    uint32_t segment_offset = 0U;
    error_code_t ret;

    if ((handle == NULL) || !handle->is_open || (buf == NULL) ||
        (size_bytes == 0U) || (size_bytes > IM_EFUSE_MAX_BYTES)) {
        return IM_ERR_INVALID_PARAM;
    }

    /* The documented contract is checked here, not left to the HAL: a range
     * must sit in one writable segment, and programming needs the VDDQ pin the
     * caller supplied at open (a read-only session can only read). */
    segment_info = im_efuse_segment_for_range(offset, size_bytes, &segment,
                                              &segment_offset);
    if (segment_info == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!segment_info->is_write_supported) {
        IM_LOGE(IM_EFUSE_LOG_PREFIX "segment %s is not programmable",
                segment_info->name);
        return IM_ERR_UNSUPPORTED;
    }
    if (!handle->has_vddq) {
        IM_LOGE(IM_EFUSE_LOG_PREFIX "session has no VDDQ pin, cannot program");
        return IM_ERR_NOT_READY;
    }

    ret = hal_efuse_write(&handle->hal, segment, buf, segment_offset,
                          size_bytes);
    if (ret != IM_OK) {
        IM_LOGE(IM_EFUSE_LOG_PREFIX "write failed ret=%d offset=0x%" PRIx32
                " size=%" PRIu32, (int)ret, offset, size_bytes);
    }
    return ret;
}

error_code_t im_efuse_dump(im_efuse_dump_cb_t emit, void *ctx)
{
    im_efuse_handle_t handle = {0};
    hal_efuse_segment_id_t segment;
    error_code_t ret;
    error_code_t close_ret;

    if (emit == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    /* Read-only session: no VDDQ pin, so no GPIO is touched. */
    ret = im_efuse_open(&handle, NULL);
    if (ret != IM_OK) {
        return ret;
    }

    for (segment = HAL_EFUSE_SEGMENT_CHIP_ID;
         segment < HAL_EFUSE_SEGMENT_ID_COUNT; segment++) {
        const hal_efuse_segment_info_t *info =
            hal_efuse_get_segment_info(segment);
        uint8_t data[IM_EFUSE_MAX_BYTES];

        if ((info == NULL) || (info->size_bytes == 0U) ||
            (info->size_bytes > IM_EFUSE_MAX_BYTES)) {
            continue;
        }

        ret = hal_efuse_read_segment(&handle.hal, segment, data,
                                     info->size_bytes);
        if (ret != IM_OK) {
            IM_LOGE(IM_EFUSE_LOG_PREFIX "dump %s failed ret=%d", info->name,
                    (int)ret);
            break;
        }
        emit(ctx, info->name, info->start_byte, data, info->size_bytes);
    }

    close_ret = im_efuse_close(&handle);
    if ((ret == IM_OK) && (close_ret != IM_OK)) {
        ret = close_ret;
    }
    return ret;
}
