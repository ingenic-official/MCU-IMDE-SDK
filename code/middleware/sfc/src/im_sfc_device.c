/**
 * @file im_sfc_device.c
 * @brief SFC device registration and lifecycle management.
 */
#include "im_sfc_device.h"

#include <string.h>

#include "im_log.h"
#include "os/mutex.h"

#if defined(CONFIG_MIDDLEWARE_SFC_NOR)
#include "im_mtd_block.h"
#elif defined(CONFIG_MIDDLEWARE_SFC_NAND)
#include "im_mtd_raw.h"
#endif

#define IM_SFC_DEVICE_COUNT (1U)

typedef enum {
    IM_SFC_DEVICE_STATE_UNREGISTERED = 0U,
    IM_SFC_DEVICE_STATE_REGISTERED,
    IM_SFC_DEVICE_STATE_STARTING,
    IM_SFC_DEVICE_STATE_READY,
    IM_SFC_DEVICE_STATE_ERROR,
} im_sfc_device_state_t;

typedef struct {
    uint32_t device_id;
    im_sfc_device_config_t config;
    im_sfc_device_state_t state;
    struct mutex lock;
#if defined(CONFIG_MIDDLEWARE_SFC_NOR)
    im_sfc_nor_t nor;
#elif defined(CONFIG_MIDDLEWARE_SFC_NAND)
    im_sfc_nand_t nand;
#endif
    im_mtd_t mtd;
} im_sfc_device_t;

static im_sfc_device_t s_sfc_devices[IM_SFC_DEVICE_COUNT];

static im_sfc_device_t *im_sfc_device_lookup(uint32_t device_id)
{
    if (device_id >= IM_SFC_DEVICE_COUNT) {
        return NULL;
    }

    return &s_sfc_devices[device_id];
}

static im_sfc_device_t *im_sfc_device_ready(uint32_t device_id)
{
    im_sfc_device_t *device = im_sfc_device_lookup(device_id);

    return ((device != NULL) &&
            (device->state == IM_SFC_DEVICE_STATE_READY)) ? device : NULL;
}

static bool im_sfc_device_config_is_valid(const im_sfc_device_config_t *config)
{
    return (config->board.sample_delay_init <= HAL_SFC_SAMPLE_DELAY_CODE_MAX) &&
           (config->board.sample_delay_work <= HAL_SFC_SAMPLE_DELAY_CODE_MAX) &&
           (config->board.ce_inactive_level >= HAL_SFC_LEVEL_LOW) &&
           (config->board.ce_inactive_level <= HAL_SFC_LEVEL_HIGH) &&
           (config->board.hold_inactive_level >= HAL_SFC_LEVEL_LOW) &&
           (config->board.hold_inactive_level <= HAL_SFC_LEVEL_HIGH) &&
           (config->board.wp_inactive_level >= HAL_SFC_LEVEL_LOW) &&
           (config->board.wp_inactive_level <= HAL_SFC_LEVEL_HIGH);
}

static error_code_t im_sfc_device_cleanup(im_sfc_device_t *device)
{
    error_code_t first = IM_OK;
    error_code_t ret;

    if (device->mtd.state != IM_MTD_STATE_UNINITIALIZED) {
        ret = im_mtd_detach(&device->mtd);
        if ((first == IM_OK) && (ret != IM_OK)) {
            first = ret;
        }
    }

#if defined(CONFIG_MIDDLEWARE_SFC_NOR)
    if (device->nor.state != IM_SFC_NOR_STATE_UNINITIALIZED) {
        ret = im_sfc_nor_deinit(&device->nor);
        if ((first == IM_OK) && (ret != IM_OK)) {
            first = ret;
        }
    }
#elif defined(CONFIG_MIDDLEWARE_SFC_NAND)
    if (device->nand.state != IM_SFC_NAND_STATE_UNINITIALIZED) {
        ret = im_sfc_nand_deinit(&device->nand);
        if ((first == IM_OK) && (ret != IM_OK)) {
            first = ret;
        }
    }
#endif

    return first;
}

static void im_sfc_device_apply_board_config(im_sfc_device_t *device,
                                             im_sfc_config_t *sfc_config)
{
    const im_sfc_board_config_t *board = &device->config.board;

    sfc_config->device_config.sample_delay = board->sample_delay_init;
    sfc_config->device_config.ce_inactive_level = board->ce_inactive_level;
    sfc_config->device_config.hold_inactive_level = board->hold_inactive_level;
    sfc_config->device_config.wp_inactive_level = board->wp_inactive_level;
}

error_code_t im_sfc_device_config_default(im_sfc_device_config_t *config_out)
{
    if (config_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    (void)memset(config_out, 0, sizeof(*config_out));
    config_out->board.sample_delay_init = IM_SFC_DEFAULT_SAMPLE_DELAY;
    config_out->board.sample_delay_work = IM_SFC_DEFAULT_SAMPLE_DELAY;
    config_out->board.ce_inactive_level = HAL_SFC_LEVEL_HIGH;
    config_out->board.hold_inactive_level = HAL_SFC_LEVEL_HIGH;
    config_out->board.wp_inactive_level = HAL_SFC_LEVEL_HIGH;

    return IM_OK;
}

error_code_t im_sfc_device_register(uint32_t device_id,
                                    const im_sfc_device_config_t *config)
{
    im_sfc_device_t *device = im_sfc_device_lookup(device_id);

    if (device == NULL) {
        return IM_ERR_NO_DEVICE;
    }
    if (config == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!im_sfc_device_config_is_valid(config)) {
        return IM_ERR_INVALID_PARAM;
    }

    if (device->state != IM_SFC_DEVICE_STATE_UNREGISTERED) {
        return IM_ERR_ALREADY_REGISTERED;
    }

    device->device_id = device_id;
    device->config = *config;
    os_mutex_init(&device->lock);
    device->state = IM_SFC_DEVICE_STATE_REGISTERED;

    return IM_OK;
}

error_code_t im_sfc_device_config_get(uint32_t device_id,
                                      im_sfc_device_config_t *config_out)
{
    im_sfc_device_t *device = im_sfc_device_lookup(device_id);

    if (config_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (device == NULL) {
        return IM_ERR_NO_DEVICE;
    }
    if (device->state == IM_SFC_DEVICE_STATE_UNREGISTERED) {
        return IM_ERR_NOT_FOUND;
    }

    /* The registered description is immutable, so publishing a copy does not
     * need the lifecycle lock (and this also works before the scheduler runs). */
    *config_out = device->config;

    return IM_OK;
}

static error_code_t im_sfc_device_start_locked(im_sfc_device_t *device)
{
    error_code_t ret;

    if (device->state == IM_SFC_DEVICE_STATE_READY) {
        return IM_OK;
    }
    if (device->state == IM_SFC_DEVICE_STATE_ERROR) {
        ret = im_sfc_device_cleanup(device);
        if (ret != IM_OK) {
            return ret;
        }
        device->state = IM_SFC_DEVICE_STATE_REGISTERED;
    }
    if (device->state != IM_SFC_DEVICE_STATE_REGISTERED) {
        return IM_ERR_NOT_FOUND;
    }

    device->state = IM_SFC_DEVICE_STATE_STARTING;

#if defined(CONFIG_MIDDLEWARE_SFC_NOR)
    im_sfc_nor_config_t config;

    ret = im_sfc_nor_config_default(&config);
    if (ret == IM_OK) {
        im_sfc_device_apply_board_config(device, &config.sfc_config);
        config.sample_delay_work = device->config.board.sample_delay_work;
        if (device->config.clock_rate_hz != 0U) {
            config.clock_rate_hz = device->config.clock_rate_hz;
        }
        if (device->config.param_offset != 0U) {
            config.param_offset = device->config.param_offset;
        }
        ret = im_sfc_nor_init(&device->nor, &config);
    }
    if (ret == IM_OK) {
        ret = im_mtd_block_attach(&device->mtd, &device->nor);
    }
#elif defined(CONFIG_MIDDLEWARE_SFC_NAND)
    im_sfc_nand_config_t config;

    ret = im_sfc_nand_config_default(&config);
    if (ret == IM_OK) {
        im_sfc_device_apply_board_config(device, &config.sfc_config);
        config.sample_delay_work = device->config.board.sample_delay_work;
        if (device->config.clock_rate_hz != 0U) {
            config.clock_rate_hz = device->config.clock_rate_hz;
        }
        if (device->config.param_offset != 0U) {
            config.param_offset = device->config.param_offset;
        }
        ret = im_sfc_nand_init(&device->nand, &config);
    }
    if (ret == IM_OK) {
        ret = im_mtd_raw_attach(&device->mtd, &device->nand);
    }
#else
    ret = IM_ERR_UNSUPPORTED;
#endif

    if (ret != IM_OK) {
        (void)im_sfc_device_cleanup(device);
        device->state = IM_SFC_DEVICE_STATE_ERROR;
        IM_LOGE("sfc device %lu start failed ret=%d",
                (unsigned long)device->device_id, (int)ret);
    } else {
        device->state = IM_SFC_DEVICE_STATE_READY;
    }

    return ret;
}

error_code_t im_sfc_device_start(uint32_t device_id)
{
    im_sfc_device_t *device = im_sfc_device_lookup(device_id);
    error_code_t ret;

    if (device == NULL) {
        return IM_ERR_NO_DEVICE;
    }
    if (device->state == IM_SFC_DEVICE_STATE_UNREGISTERED) {
        return IM_ERR_NOT_FOUND;
    }

    os_mutex_lock(&device->lock);
    ret = im_sfc_device_start_locked(device);
    os_mutex_unlock(&device->lock);

    return ret;
}

error_code_t im_sfc_device_stop(uint32_t device_id)
{
    im_sfc_device_t *device = im_sfc_device_lookup(device_id);
    error_code_t ret;

    if (device == NULL) {
        return IM_ERR_NO_DEVICE;
    }
    if (device->state == IM_SFC_DEVICE_STATE_UNREGISTERED) {
        return IM_ERR_NOT_FOUND;
    }

    os_mutex_lock(&device->lock);
    if (device->state == IM_SFC_DEVICE_STATE_STARTING) {
        ret = IM_ERR_BUSY;
    } else if (device->state == IM_SFC_DEVICE_STATE_REGISTERED) {
        ret = IM_OK;
    } else {
        ret = im_sfc_device_cleanup(device);
        device->state = (ret == IM_OK) ? IM_SFC_DEVICE_STATE_REGISTERED :
                                         IM_SFC_DEVICE_STATE_ERROR;
    }
    os_mutex_unlock(&device->lock);

    return ret;
}

#if defined(CONFIG_MIDDLEWARE_SFC_NOR)
im_sfc_nor_t *im_sfc_device_nor_get(uint32_t device_id)
{
    im_sfc_device_t *device = im_sfc_device_ready(device_id);

    return (device != NULL) ? &device->nor : NULL;
}
#elif defined(CONFIG_MIDDLEWARE_SFC_NAND)
im_sfc_nand_t *im_sfc_device_nand_get(uint32_t device_id)
{
    im_sfc_device_t *device = im_sfc_device_ready(device_id);

    return (device != NULL) ? &device->nand : NULL;
}
#endif

im_mtd_t *im_sfc_device_mtd_get(uint32_t device_id)
{
    im_sfc_device_t *device = im_sfc_device_ready(device_id);

    return (device != NULL) ? &device->mtd : NULL;
}
