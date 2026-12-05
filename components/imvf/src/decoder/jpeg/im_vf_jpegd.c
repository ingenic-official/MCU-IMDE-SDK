#include "im_vf_jpegd.h"
#include "im_vf_jpegd_backend.h"

#include <os/mutex.h>
#include <string.h>

typedef struct {
    const im_vf_jpegd_backend_ops_t *backend_ops;
    void *decoder_handle;
    uint32_t user_count;
    uint32_t frame_id;
} im_vf_jpegd_service_t;

/* Protect the shared handle/workspace through the whole synchronous decode. */
static DEFINE_MUTEX(g_jpegd_lock);
static im_vf_jpegd_service_t g_jpegd;

static int im_vf_jpegd_check_input(const void *jpeg, size_t size)
{
    if (!jpeg || size == 0 || size > IM_VF_CFG_JPEGD_MAX_INPUT_SIZE) {
        return IM_VF_ERR_INVALID_ARG;
    }
    return IM_VF_OK;
}

int im_vf_jpegd_init(void)
{
    const im_vf_jpegd_backend_ops_t *backend_ops;
    int ret;

    os_mutex_lock(&g_jpegd_lock);
    if (g_jpegd.user_count != 0U) {
        if (g_jpegd.user_count == UINT32_MAX) {
            os_mutex_unlock(&g_jpegd_lock);
            return IM_VF_ERR_BUSY;
        }
        g_jpegd.user_count++;
        os_mutex_unlock(&g_jpegd_lock);
        return IM_VF_OK;
    }

    backend_ops = im_vf_jpegd_backend_get_ops();
    if (!backend_ops || !backend_ops->init || !backend_ops->get_info ||
        !backend_ops->decode || !backend_ops->deinit) {
        os_mutex_unlock(&g_jpegd_lock);
        return IM_VF_ERR_BAD_STATE;
    }
    ret = backend_ops->init(&g_jpegd.decoder_handle);
    if (ret == IM_VF_OK && !g_jpegd.decoder_handle) {
        ret = IM_VF_ERR_BAD_STATE;
    }
    if (ret == IM_VF_OK) {
        g_jpegd.backend_ops = backend_ops;
        g_jpegd.user_count = 1U;
    } else {
        if (g_jpegd.decoder_handle) {
            backend_ops->deinit(g_jpegd.decoder_handle);
        }
        g_jpegd.decoder_handle = NULL;
    }
    os_mutex_unlock(&g_jpegd_lock);
    return ret;
}

int im_vf_jpegd_deinit(void)
{
    os_mutex_lock(&g_jpegd_lock);
    if (g_jpegd.user_count == 0U) {
        os_mutex_unlock(&g_jpegd_lock);
        return IM_VF_OK;
    }
    g_jpegd.user_count--;
    if (g_jpegd.user_count == 0U) {
        g_jpegd.backend_ops->deinit(g_jpegd.decoder_handle);
        memset(&g_jpegd, 0, sizeof(g_jpegd));
    }
    os_mutex_unlock(&g_jpegd_lock);
    return IM_VF_OK;
}

int im_vf_jpegd_get_info(const void *jpeg, size_t size,
                        im_vf_pixel_format_t format, im_vf_jpegd_info_t *info)
{
    int ret;

    if (!info) {
        return IM_VF_ERR_INVALID_ARG;
    }
    memset(info, 0, sizeof(*info));
    ret = im_vf_jpegd_check_input(jpeg, size);
    if (ret != IM_VF_OK) {
        return ret;
    }
    os_mutex_lock(&g_jpegd_lock);
    if (g_jpegd.user_count == 0U) {
        ret = IM_VF_ERR_BAD_STATE;
    } else {
        ret = g_jpegd.backend_ops->get_info(g_jpegd.decoder_handle,
                                           jpeg, size, format, info);
    }
    os_mutex_unlock(&g_jpegd_lock);
    return ret;
}

int im_vf_jpegd_decode(const void *jpeg, size_t size,
                      im_vf_image_t *image, size_t capacity)
{
    void *data;
    im_vf_pixel_format_t format;
    int ret;

    if (!image) {
        return IM_VF_ERR_INVALID_ARG;
    }
    data = image->vaddr[0];
    format = image->format;
    memset(image, 0, sizeof(*image));
    image->vaddr[0] = data;
    image->format = format;
    if (!data || capacity == 0) {
        return IM_VF_ERR_INVALID_ARG;
    }
    ret = im_vf_jpegd_check_input(jpeg, size);
    if (ret != IM_VF_OK) {
        return ret;
    }

    os_mutex_lock(&g_jpegd_lock);
    if (g_jpegd.user_count == 0U) {
        ret = IM_VF_ERR_BAD_STATE;
    } else {
        ret = g_jpegd.backend_ops->decode(g_jpegd.decoder_handle,
                                         jpeg, size, image, capacity);
        if (ret == IM_VF_OK) {
            image->frame_id = ++g_jpegd.frame_id;
        }
    }
    os_mutex_unlock(&g_jpegd_lock);
    return ret;
}
