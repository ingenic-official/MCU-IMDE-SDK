#include "im_vf_display_internal.h"

static im_vf_image_cache_t g_provider_cache[IM_VF_CFG_MAX_DISPLAYS][IM_VF_CFG_MAX_LAYERS];

int im_vf_display_cache_copy(im_vf_image_cache_t *cache, const im_vf_image_t *src)
{
    im_vf_image_t dst;
    uint32_t stride;
    uint32_t bytes;
    void *data;
    bool replace;
    int ret = im_vf_image_validate(src);
    if (ret != IM_VF_OK)
        return ret;
    stride = IM_VF_ALIGN_UP(im_vf_img_default_stride(src->format, src->width), 8U);
    bytes = im_vf_img_calc_size(src->format, src->width, src->height, stride);
    if (!bytes || src->width > UINT16_MAX || src->height > UINT16_MAX)
        return IM_VF_ERR_INVALID_ARG;
    replace = cache->capacity != bytes || cache->image.width != src->width ||
        cache->image.height != src->height || cache->image.format != src->format;
    data = replace ? im_vf_memalign(IM_VF_IPU_DMA_ALIGN, bytes) : cache->image.vaddr[0];
    if (data == NULL)
        return IM_VF_ERR_NO_MEMORY;
    dst = *src;
    dst.stride[0] = stride;
    dst.stride[1] = 0;
    dst.vaddr[0] = data;
    dst.vaddr[1] = dst.vaddr[2] = NULL;
    dst.data_size = bytes;
    if (src->format == IM_VF_FMT_NV12 || src->format == IM_VF_FMT_NV21) {
        dst.vaddr[1] = (uint8_t *)data + (size_t)stride * src->height;
        dst.stride[1] = stride;
    }
    ret = im_vf_image_copy(src, &dst);
    if (ret != IM_VF_OK) {
        if (replace)
            im_vf_free(data);
        return ret;
    }
    if (replace)
        im_vf_free(cache->image.vaddr[0]);
    cache->image = dst;
    cache->capacity = bytes;
    return IM_VF_OK;
}

void im_vf_display_cache_clear(im_vf_image_cache_t *cache)
{
    im_vf_free(cache->image.vaddr[0]);
    memset(cache, 0, sizeof(*cache));
}

static int release_one(const im_vf_display_cfg_t *cfg,
    const im_vf_display_acquired_layer_t *entry, im_vf_display_layer_release_state_t state)
{
    const im_vf_display_layer_provider_t *p = entry->provider;
    uint8_t id = cfg->layers[entry->layer_index].layer_id;
    if (!p)
        return IM_VF_OK;
    if (p->release_checked)
        return p->release_checked(cfg->display_id, id, &entry->buffer, state, p->user_data);
    p->release(cfg->display_id, id, &entry->buffer, state, p->user_data);
    return IM_VF_OK;
}

int im_vf_display_layers_acquire(im_vf_graph_t *graph, uint8_t di,
    const im_vf_display_cfg_t *cfg, im_vf_image_t images[],
    im_vf_display_acquired_layer_t out[], uint8_t *count)
{
    uint8_t i;
    (void)graph;
    *count = 0;
    for (i = 0; i < cfg->layer_count; i++) {
        const im_vf_display_layer_cfg_t *layer = &cfg->layers[i];
        const im_vf_display_layer_provider_t *p;
        im_vf_display_acquired_layer_t *a;
        int ret;
        if (!layer->enable || layer->source.type != IM_VF_DISPLAY_SOURCE_PROVIDER)
            continue;
        p = layer->source.provider.instance;
        if (!p || !p->acquire || (!p->release && !p->release_checked))
            return IM_VF_ERR_INVALID_ARG;
        a = &out[*count];
        memset(a, 0, sizeof(*a));
        a->layer_index = i;
        a->provider = p;
        ret = p->acquire(cfg->display_id, layer->layer_id, &a->buffer, p->user_data);
        if (ret == IM_VF_DISPLAY_LAYER_NO_UPDATE) {
            if (layer->source.provider.policy == IM_VF_BUFFER_COPY_ON_UPDATE &&
                g_provider_cache[di][i].capacity) {
                images[i] = g_provider_cache[di][i].image;
                continue;
            }
            return IM_VF_ERR_BUSY; /* BORROW never reuses a released pointer. */
        }
        if (ret != IM_VF_DISPLAY_LAYER_READY)
            return ret < 0 ? ret : IM_VF_ERR_INVALID_ARG;
        ++*count; /* Even invalid READY must be released by the caller. */
        ret = im_vf_image_validate(&a->buffer.image);
        if (ret != IM_VF_OK)
            return ret;
        images[i] = a->buffer.image;
    }
    return IM_VF_OK;
}

/* Called under the display execution lock. Successfully copied leases leave
 * the hardware release list immediately, so they can never be released twice. */
int im_vf_display_provider_copy(im_vf_graph_t *graph, uint8_t di,
    const im_vf_display_cfg_t *cfg, im_vf_image_t images[],
    im_vf_display_acquired_layer_t out[], uint8_t *count)
{
    uint8_t n = 0;
    (void)graph;
    while (n < *count) {
        im_vf_display_acquired_layer_t a = out[n];
        const im_vf_display_layer_cfg_t *layer = &cfg->layers[a.layer_index];
        im_vf_image_cache_t *cache = &g_provider_cache[di][a.layer_index];
        int ret;
        if (layer->source.provider.policy != IM_VF_BUFFER_COPY_ON_UPDATE) {
            n++;
            continue;
        }
        if (!cache->capacity || !a.buffer.content_version ||
            cache->version != a.buffer.content_version) {
            ret = im_vf_display_cache_copy(cache, &a.buffer.image);
            if (ret != IM_VF_OK)
                return ret;
            cache->version = a.buffer.content_version;
        }
        ret = release_one(cfg, &a, IM_VF_DISPLAY_LAYER_CONSUMED);
        if (ret != IM_VF_OK)
            return ret;
        images[a.layer_index] = cache->image;
        memmove(&out[n], &out[n + 1], (*count - n - 1U) * sizeof(*out));
        --*count;
    }
    return IM_VF_OK;
}

int im_vf_display_layers_release(const im_vf_display_cfg_t *cfg,
    im_vf_display_acquired_layer_t out[], uint8_t count,
    im_vf_display_layer_release_state_t state)
{
    uint8_t i;
    int first = IM_VF_OK;
    for (i = 0; i < count; i++) {
        int ret = release_one(cfg, &out[i], state);
        if (ret == IM_VF_OK)
            out[i].provider = NULL;
        if (first == IM_VF_OK && ret != IM_VF_OK)
            first = ret;
    }
    return first;
}

void im_vf_display_provider_cache_clear(void)
{
    uint8_t i;
    uint8_t j;
    for (i = 0; i < IM_VF_CFG_MAX_DISPLAYS; i++)
        for (j = 0; j < IM_VF_CFG_MAX_LAYERS; j++)
            im_vf_display_cache_clear(&g_provider_cache[i][j]);
}

size_t im_vf_display_provider_cache_bytes(void)
{
    size_t n = 0;
    uint8_t i;
    uint8_t j;
    for (i = 0; i < IM_VF_CFG_MAX_DISPLAYS; i++)
        for (j = 0; j < IM_VF_CFG_MAX_LAYERS; j++)
            n += g_provider_cache[i][j].capacity;
    return n;
}

int im_vf_display_update_layer_buffer(im_vf_graph_t *graph, uint8_t display_id,
    uint8_t layer_id, const im_vf_display_layer_buffer_t *buffer)
{
    uint8_t i;
    uint8_t j;
    int ret;
    if (buffer == NULL || im_vf_image_validate(&buffer->image) != IM_VF_OK)
        return IM_VF_ERR_INVALID_ARG;
    ret = im_vf_graph_enter(graph);
    if (ret != IM_VF_OK)
        return ret;
    /* Static images borrow memory; dynamic buffers require provider leases. */
    if (graph->running) {
        IM_LOGE("[IM_VF_DISP] image update requires stopped Graph display=%u layer=%u",
                display_id, layer_id);
        im_vf_graph_leave(graph);
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    os_mutex_lock(&graph->lock);
    ret = IM_VF_ERR_NOT_FOUND;
    for (i = 0; i < graph->cfg.display_count; i++)
        for (j = 0; j < graph->cfg.displays[i].layer_count; j++)
            if (graph->cfg.displays[i].display_id == display_id &&
                graph->cfg.displays[i].layers[j].layer_id == layer_id) {
                im_vf_display_layer_cfg_t *layer = &graph->cfg.displays[i].layers[j];
                if (layer->source.type != IM_VF_DISPLAY_SOURCE_IMAGE) {
                    IM_LOGE("[IM_VF_DISP] image update requires IMAGE source display=%u layer=%u type=%d",
                            display_id, layer_id, layer->source.type);
                    ret = IM_VF_ERR_BAD_STATE;
                } else {
                    layer->source.image = buffer->image;
                    ret = IM_VF_OK;
                }
            }
    os_mutex_unlock(&graph->lock);
    im_vf_graph_leave(graph);
    return ret;
}
