#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#ifndef NO_QSTR
#include <os/os.h>
#include "im_cache.h"
#include "im_time.h"
#include "im_vf_capability.h"
#include "modimvf.h"
#endif

#include "py/obj.h"
#include "py/runtime.h"
#include "py/mperrno.h"

/* Callback state is C-owned: no pointer into the MicroPython GC heap. */
typedef struct mp_imvf_buffer {
    struct mp_imvf_buffer *next;
    /* DMA cache maintenance must not touch the list link. */
    uint8_t padding[IM_CACHE_MAX_LINE_SIZE_BYTES - sizeof(struct mp_imvf_buffer *)];
    uint8_t data[];
} mp_imvf_buffer_t;

static mp_imvf_buffer_t *g_imvf_buffers;
static DEFINE_MUTEX(g_imvf_lock);

/* Shared graph ownership and active users, independent of a capability. */
static im_vf_graph_t *g_imvf_graph;
static micropython_imvf_prepare_t g_imvf_prepare;
static unsigned int g_imvf_users;
static unsigned int g_imvf_started;

#ifdef CONFIG_IMVF_ENABLE_I2D
static bool g_imvf_i2d_ready;
#endif
#ifdef CONFIG_IMVF_ENABLE_SCALER
static bool g_imvf_scaler_ready;
#endif

#if defined(CONFIG_IMVF_ENABLE_CAMERA) || defined(CONFIG_IMVF_ENABLE_I2D) || defined(CONFIG_IMVF_ENABLE_SCALER)
static mp_imvf_buffer_t *mp_imvf_buffer_alloc(uint32_t size)
{
    const size_t align = IM_CACHE_MAX_LINE_SIZE_BYTES;
    if (size == 0 || size > SIZE_MAX - sizeof(mp_imvf_buffer_t) - (align - 1)) {
        return NULL;
    }
    size_t bytes = (sizeof(mp_imvf_buffer_t) + size + align - 1) & ~(align - 1);
    mp_imvf_buffer_t *buffer = sys_cache_aligned_malloc(bytes);
    if (buffer != NULL) {
        os_mutex_lock(&g_imvf_lock);
        buffer->next = g_imvf_buffers;
        g_imvf_buffers = buffer;
        os_mutex_unlock(&g_imvf_lock);
    }
    return buffer;
}
#endif

#ifdef CONFIG_IMVF_ENABLE_CAMERA
typedef struct {
    im_vf_graph_t *graph;
    im_vf_subscriber_t *subscriber;
    unsigned int fps;
    int claimed;
    mp_imvf_buffer_t *pending;
    uint32_t capacity;
    im_vf_image_t frame;
    int result;
} mp_camera_context_t;

static mp_camera_context_t g_cameras[IM_VF_CFG_MAX_CAMERAS];
static unsigned int g_camera_bound;
static uint8_t g_camera_ids[IM_VF_CFG_MAX_STREAMS];
#define MPCAMERA_READ_TIMEOUT_MS 3000U
#endif

#define MPIMVF_FOURCC(a, b, c, d) \
    ((uint32_t)(a) | ((uint32_t)(b) << 8) | ((uint32_t)(c) << 16) | ((uint32_t)(d) << 24))

/* Preserve the old SDK's pixel format numbers in the Python interface. */
static uint32_t mp_imvf_format(im_vf_pixel_format_t format)
{
    switch (format) {
    case IM_VF_FMT_NV12: return MPIMVF_FOURCC('N', 'V', '1', '2');
    case IM_VF_FMT_NV21: return MPIMVF_FOURCC('N', 'V', '2', '1');
    case IM_VF_FMT_GREY: return MPIMVF_FOURCC('G', 'R', 'E', 'Y');
    case IM_VF_FMT_YUYV: return MPIMVF_FOURCC('Y', 'U', 'Y', 'V');
    case IM_VF_FMT_RGB565: return MPIMVF_FOURCC('R', 'G', 'B', 'P');
    case IM_VF_FMT_ARGB8888: return MPIMVF_FOURCC('B', 'A', '2', '4');
    default: return 0;
    }
}

#ifdef CONFIG_IMVF_ENABLE_CAMERA
static int mp_camera_frame_cb(const im_vf_frame_t *frame, void *user_data)
{
    mp_camera_context_t *ctx = user_data;

    os_mutex_lock(&g_imvf_lock);
    if (ctx->pending != NULL && frame->camera_id == (unsigned int)(ctx - g_cameras)) {
        int ret = im_vf_img_copy_payload(&frame->image, ctx->pending->data,
            ctx->capacity);
        if (ret > 0) {
            ctx->frame = frame->image;
            ctx->frame.data_size = ret;
            ctx->frame.vaddr[0] = ctx->pending->data;
            for (unsigned int plane = 1; plane < 3; plane++) {
                uintptr_t offset = (uintptr_t)frame->image.vaddr[plane] -
                    (uintptr_t)frame->image.vaddr[0];
                ctx->frame.vaddr[plane] = frame->image.vaddr[plane] != NULL &&
                    offset < (uint32_t)ret ? ctx->pending->data + offset : NULL;
            }
        }
        ctx->result = ret > 0 ? 1 : ret;
        ctx->pending = NULL;
    }
    os_mutex_unlock(&g_imvf_lock);
    return IM_VF_OK;
}

int micropython_camera_bind(im_vf_graph_t *graph, unsigned int camera_id,
    unsigned int stream_id, unsigned int fps)
{
    if (graph == NULL || camera_id >= IM_VF_CFG_MAX_CAMERAS || stream_id > UINT8_MAX) {
        return IM_VF_ERR_INVALID_ARG;
    }

    /* Initialize the mutex before the application starts capture callbacks. */
    os_mutex_lock(&g_imvf_lock);
    mp_camera_context_t *ctx = &g_cameras[camera_id];
    if (ctx->graph != NULL) {
        os_mutex_unlock(&g_imvf_lock);
        return IM_VF_ERR_BUSY;
    }

    im_vf_subscribe_cfg_t cfg = {
        .name = "micropython",
        .stream_id = stream_id,
        .frame_type = IM_VF_FRAME_CAM_RAW,
        .delivery = IM_VF_DELIVERY_APP_COPY,
        .frame_cb = mp_camera_frame_cb,
        .user_data = ctx,
    };
    int ret = im_vf_subscribe(graph, &cfg, &ctx->subscriber);
    if (ret == IM_VF_OK) {
        ctx->graph = graph;
        ctx->fps = fps;
    }
    os_mutex_unlock(&g_imvf_lock);
    return ret;
}

int micropython_camera_unbind(unsigned int camera_id)
{
    if (camera_id >= IM_VF_CFG_MAX_CAMERAS) {
        return IM_VF_ERR_INVALID_ARG;
    }

    mp_camera_context_t *ctx = &g_cameras[camera_id];
    if (ctx->claimed) {
        return IM_VF_ERR_BUSY;
    }
    if (ctx->graph != NULL) {
        int ret = im_vf_unsubscribe(ctx->graph, ctx->subscriber);
        if (ret != IM_VF_OK) {
            return ret;
        }
        memset(ctx, 0, sizeof(*ctx));
    }
    return IM_VF_OK;
}

#endif

int micropython_imvf_set_prepare(micropython_imvf_prepare_t prepare)
{
    if (g_imvf_graph != NULL) {
        return IM_VF_ERR_BUSY;
    }
    g_imvf_prepare = prepare;
    return IM_VF_OK;
}

static int mp_imvf_graph_deinit(void)
{
    int ret;

    if (g_imvf_graph == NULL) {
        return IM_VF_OK;
    }
    if (g_imvf_users != 0) {
        return IM_VF_ERR_BUSY;
    }
#ifdef CONFIG_IMVF_ENABLE_CAMERA
    if (g_camera_bound != 0) {
        ret = im_vf_graph_stop(g_imvf_graph);
        if (ret != IM_VF_OK) {
            return ret;
        }
    }
    while (g_camera_bound != 0) {
        ret = micropython_camera_unbind(g_camera_ids[g_camera_bound - 1]);
        if (ret != IM_VF_OK) {
            return ret;
        }
        g_camera_bound--;
    }
#endif
    ret = im_vf_graph_destroy(&g_imvf_graph);
    if (ret == IM_VF_OK) {
        g_imvf_started = 0;
    }
    return ret;
}

#ifdef CONFIG_IMVF_ENABLE_CAMERA
static int mp_imvf_graph_init(void)
{
    im_vf_graph_cfg_t cfg = {0};
    im_vf_graph_t *graph = NULL;
    int ret;

    if (g_imvf_graph != NULL) {
        return IM_VF_OK;
    }
    for (unsigned int i = 0; i < IM_VF_CFG_MAX_CAMERAS; i++) {
        if (g_cameras[i].graph != NULL) {
            return IM_VF_ERR_BUSY;
        }
    }
    if (g_imvf_prepare == NULL) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    ret = g_imvf_prepare(&cfg);
    if (ret != IM_VF_OK) {
        return ret;
    }
    ret = im_vf_graph_create(&graph);
    if (ret != IM_VF_OK) {
        return ret;
    }
    g_imvf_graph = graph;
    ret = im_vf_graph_init(graph, &cfg);
    if (ret != IM_VF_OK) {
        goto fail;
    }
    for (unsigned int i = 0; i < cfg.stream_count; i++) {
        if (!cfg.streams[i].camera.enable) {
            continue;
        }
        unsigned int camera_id = cfg.streams[i].camera.camera_id;
        /* The query API cannot report actual fps; keep unknown as zero. */
        ret = micropython_camera_bind(graph, camera_id, cfg.streams[i].stream_id, 0);
        if (ret != IM_VF_OK) {
            goto fail;
        }
        g_camera_ids[g_camera_bound++] = camera_id;
    }
    /* Start once so sources can query their actual layout. */
    ret = im_vf_graph_start(graph);
    if (ret == IM_VF_OK) {
        return ret;
    }
fail:
    (void)mp_imvf_graph_deinit();
    return ret;
}

#endif

static void mp_imvf_buffer_free(mp_imvf_buffer_t *buffer)
{
    os_mutex_lock(&g_imvf_lock);
    mp_imvf_buffer_t **link = &g_imvf_buffers;
    while (*link != NULL && *link != buffer) {
        link = &(*link)->next;
    }
    if (*link != NULL) {
        *link = buffer->next;
        sys_cache_free(buffer);
    }
    os_mutex_unlock(&g_imvf_lock);
}

void micropython_imvf_cleanup(void)
{
    os_mutex_lock(&g_imvf_lock);
#ifdef CONFIG_IMVF_ENABLE_CAMERA
    for (unsigned int i = 0; i < IM_VF_CFG_MAX_CAMERAS; i++) {
        g_cameras[i].pending = NULL;
        g_cameras[i].claimed = 0;
    }
#endif
    while (g_imvf_buffers != NULL) {
        mp_imvf_buffer_t *buffer = g_imvf_buffers;
        g_imvf_buffers = buffer->next;
        sys_cache_free(buffer);
    }
    g_imvf_users = 0;
    g_imvf_started = 0;
    os_mutex_unlock(&g_imvf_lock);

    int ret = mp_imvf_graph_deinit();
    if (ret != IM_VF_OK) {
        printf("micropython: IMVF cleanup failed, ret=%d; graph retained\n", ret);
    }
#ifdef CONFIG_IMVF_ENABLE_I2D
    if (g_imvf_i2d_ready) {
        ret = im_vf_i2d_deinit();
        g_imvf_i2d_ready = ret != IM_VF_OK;
        if (ret != IM_VF_OK) {
            printf("micropython: I2D cleanup failed, ret=%d\n", ret);
        }
    }
#endif
#ifdef CONFIG_IMVF_ENABLE_SCALER
    if (g_imvf_scaler_ready) {
        ret = im_vf_scaler_deinit();
        g_imvf_scaler_ready = ret != IM_VF_OK;
        if (ret != IM_VF_OK) {
            printf("micropython: scaler cleanup failed, ret=%d\n", ret);
        }
    }
#endif
}

typedef struct {
    mp_obj_base_t base;
    im_vf_image_t frame;
    mp_imvf_buffer_t *buffer;
    int released;
} mp_imvf_frame_obj_t;

static const mp_obj_type_t mp_imvf_frame_type;

static void mp_imvf_frame_release_internal(mp_imvf_frame_obj_t *self)
{
    if (!self->released) {
        mp_imvf_buffer_free(self->buffer);
        self->buffer = NULL;
        self->released = 1;
    }
}

#if defined(CONFIG_IMVF_ENABLE_I2D) || defined(CONFIG_IMVF_ENABLE_SCALER)
static void mp_imvf_check_result(int ret)
{
    switch (ret) {
    case IM_VF_OK: return;
    case IM_VF_ERR_INVALID_ARG: mp_raise_OSError(MP_EINVAL);
    case IM_VF_ERR_NOT_SUPPORTED: mp_raise_OSError(MP_EOPNOTSUPP);
    case IM_VF_ERR_NO_MEMORY: mp_raise_OSError(MP_ENOMEM);
    case IM_VF_ERR_BUSY: mp_raise_OSError(MP_EBUSY);
    case IM_VF_ERR_NOT_FOUND: mp_raise_OSError(MP_ENODEV);
    case IM_VF_ERR_TIMEOUT: mp_raise_OSError(MP_ETIMEDOUT);
    default: mp_raise_OSError(MP_EIO);
    }
}

static mp_imvf_frame_obj_t *mp_imvf_frame_source(mp_obj_t obj)
{
    if (!mp_obj_is_type(obj, &mp_imvf_frame_type)) {
        mp_raise_TypeError(MP_ERROR_TEXT("expected an imvf.Frame"));
    }
    mp_imvf_frame_obj_t *frame = MP_OBJ_TO_PTR(obj);
    if (frame->released) {
        mp_raise_OSError(MP_EINVAL);
    }
    /* The first processing bindings use the Camera's NV12 format. */
    if (frame->frame.format != IM_VF_FMT_NV12) {
        mp_raise_OSError(MP_EOPNOTSUPP);
    }
    if ((frame->frame.width % 8U) != 0 || (frame->frame.height % 16U) != 0) {
        mp_raise_OSError(MP_EINVAL);
    }
    return frame;
}

static mp_imvf_frame_obj_t *mp_imvf_frame_alloc(const mp_imvf_frame_obj_t *src,
    mp_int_t width, mp_int_t height)
{
    /* Aligned NV12 rows keep hardware and cache accesses inside the payload. */
    if (width < 8 || width > 3840 || height < 16 || height > 3840 ||
        width % 8 != 0 || height % 16 != 0) {
        mp_raise_OSError(MP_EINVAL);
    }
    mp_imvf_frame_obj_t *dst = mp_obj_malloc_with_finaliser(mp_imvf_frame_obj_t,
        &mp_imvf_frame_type);
    dst->released = 1;
    dst->frame = src->frame;
    dst->frame.width = width;
    dst->frame.height = height;
    dst->frame.stride[0] = width;
    dst->frame.stride[1] = width;
    dst->frame.stride[2] = 0;
    dst->frame.data_size = im_vf_img_calc_size(IM_VF_FMT_NV12, width, height, width);
    dst->buffer = mp_imvf_buffer_alloc(dst->frame.data_size);
    if (dst->buffer == NULL) {
        mp_raise_OSError(MP_ENOMEM);
    }
    dst->frame.vaddr[0] = dst->buffer->data;
    dst->frame.vaddr[1] = dst->buffer->data + (size_t)width * height;
    dst->frame.vaddr[2] = NULL;
    dst->released = 0;
    return dst;
}
#endif

#ifdef CONFIG_IMVF_ENABLE_I2D
static mp_obj_t mp_imvf_i2d(mp_obj_t frame_in, mp_obj_t rotation_in)
{
    mp_imvf_frame_obj_t *src = mp_imvf_frame_source(frame_in);
    mp_int_t rotation = mp_obj_get_int(rotation_in);
    if (rotation < 0 || rotation > 270 || rotation % 90 != 0 ||
        src->frame.width > 3840 || src->frame.height > 2160) {
        mp_raise_OSError(MP_EINVAL);
    }
    bool swap = rotation == 90 || rotation == 270;
    mp_imvf_frame_obj_t *dst = mp_imvf_frame_alloc(src,
        swap ? src->frame.height : src->frame.width,
        swap ? src->frame.width : src->frame.height);
    int ret = IM_VF_OK;
    if (!g_imvf_i2d_ready) {
        ret = im_vf_i2d_init();
        g_imvf_i2d_ready = ret == IM_VF_OK;
    }
    if (ret == IM_VF_OK) {
        im_vf_i2d_process_params_t params = {
            .rotation = (im_vf_rotation_t)(rotation / 90),
            .dst_format = IM_VF_FMT_INVALID,
        };
        ret = im_vf_i2d_process(&src->frame, &dst->frame, &params);
    }
    if (ret != IM_VF_OK) {
        mp_imvf_frame_release_internal(dst);
        mp_imvf_check_result(ret);
    }
    return MP_OBJ_FROM_PTR(dst);
}
static MP_DEFINE_CONST_FUN_OBJ_2(mp_imvf_i2d_obj, mp_imvf_i2d);
#endif

#ifdef CONFIG_IMVF_ENABLE_SCALER
static mp_obj_t mp_imvf_scaler(mp_obj_t frame_in, mp_obj_t width_in, mp_obj_t height_in)
{
    mp_imvf_frame_obj_t *src = mp_imvf_frame_source(frame_in);
    mp_int_t width = mp_obj_get_int(width_in);
    mp_int_t height = mp_obj_get_int(height_in);
    if (src->frame.width > 1920 || src->frame.height > 1440 ||
        width > 1920 || height < 32 || height > 1440) {
        mp_raise_OSError(MP_EINVAL);
    }
    mp_imvf_frame_obj_t *dst = mp_imvf_frame_alloc(src, width, height);
    int ret = IM_VF_OK;
    if (!g_imvf_scaler_ready) {
        ret = im_vf_scaler_init();
        g_imvf_scaler_ready = ret == IM_VF_OK;
    }
    if (ret == IM_VF_OK) {
        ret = im_vf_scaler_process(&src->frame, &dst->frame);
    }
    if (ret != IM_VF_OK) {
        mp_imvf_frame_release_internal(dst);
        mp_imvf_check_result(ret);
    }
    return MP_OBJ_FROM_PTR(dst);
}
static MP_DEFINE_CONST_FUN_OBJ_3(mp_imvf_scaler_obj, mp_imvf_scaler);
#endif

#ifdef CONFIG_IMVF_ENABLE_CAMERA
typedef struct {
    mp_obj_base_t base;
    mp_camera_context_t *camera;
    im_vf_camera_info_t info;
    int index;
    int started;
    int closed;
    mp_imvf_buffer_t *read_buffer;
    uint32_t read_started;
} mp_camera_obj_t;

static const mp_obj_type_t mp_camera_type;

static void mp_camera_check(mp_camera_obj_t *self)
{
    if (self->closed || self->camera == NULL) {
        mp_raise_OSError(MP_ENODEV);
    }
}

static mp_obj_t mp_camera_make_new(const mp_obj_type_t *type, size_t n_args, size_t n_kw, const mp_obj_t *args)
{
    mp_arg_check_num(n_args, n_kw, 0, 1, false);

    int index = n_args >= 1 ? mp_obj_get_int(args[0]) : 0;
    if (index < 0 || index >= IM_VF_CFG_MAX_CAMERAS) {
        mp_raise_OSError(MP_ENODEV);
    }

    mp_camera_context_t *camera = &g_cameras[index];
    if (camera->claimed) {
        mp_raise_OSError(MP_EBUSY);
    }

    /* Allocate before acquiring hardware; a GC failure must not strand it. */
    mp_camera_obj_t *self = mp_obj_malloc_with_finaliser(mp_camera_obj_t, type);
    self->camera = NULL;
    self->index = index;
    self->started = 0;
    self->closed = 1;
    self->read_buffer = NULL;

    if (camera->graph == NULL) {
        int ret = mp_imvf_graph_init();
        if (ret != IM_VF_OK) {
            mp_raise_OSError(ret == IM_VF_ERR_BUSY ? MP_EBUSY : MP_EIO);
        }
    }
    if (im_vf_camera_query_info(camera->graph, index, &self->info) != IM_VF_OK) {
        (void)mp_imvf_graph_deinit();
        mp_raise_OSError(MP_EIO);
    }
    self->camera = camera;
    self->closed = 0;
    camera->claimed = 1;
    if (camera->graph == g_imvf_graph) {
        g_imvf_users++;
    }

    return MP_OBJ_FROM_PTR(self);
}

static mp_obj_t mp_camera_start(mp_obj_t self_in)
{
    mp_camera_obj_t *self = MP_OBJ_TO_PTR(self_in);

    mp_camera_check(self);

    if (!self->started) {
        if (self->camera->graph == g_imvf_graph && g_imvf_started == 0 &&
            im_vf_graph_start(g_imvf_graph) != IM_VF_OK) {
            mp_raise_OSError(MP_EIO);
        }
        if (im_vf_camera_query_info(self->camera->graph, self->index, &self->info) != IM_VF_OK) {
            mp_raise_OSError(MP_EIO);
        }

        if (self->camera->graph == g_imvf_graph) {
            g_imvf_started++;
        }
        self->started = 1;
    }

    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(mp_camera_start_obj, mp_camera_start);

/* Detach under the callback mutex before freeing a pending/completed copy. */
static void mp_camera_cancel_read(mp_camera_obj_t *self)
{
    mp_imvf_buffer_t *buffer = self->read_buffer;
    if (buffer != NULL) {
        os_mutex_lock(&g_imvf_lock);
        self->camera->pending = NULL;
        self->camera->result = 0;
        os_mutex_unlock(&g_imvf_lock);
        self->read_buffer = NULL;
        mp_imvf_buffer_free(buffer);
    }
}

static void mp_camera_stop_internal(mp_camera_obj_t *self)
{
    mp_camera_cancel_read(self);
    if (self->started) {
        if (self->camera->graph == g_imvf_graph) {
            /* One Camera must not stop another active Camera's graph. */
            if (g_imvf_started == 1 &&
                im_vf_graph_stop(g_imvf_graph) != IM_VF_OK) {
                mp_raise_OSError(MP_EIO);
            }
            g_imvf_started--;
        }
        self->started = 0;
    }
}

static mp_obj_t mp_camera_stop(mp_obj_t self_in)
{
    mp_camera_obj_t *self = MP_OBJ_TO_PTR(self_in);

    mp_camera_check(self);
    mp_camera_stop_internal(self);

    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(mp_camera_stop_obj, mp_camera_stop);

static mp_obj_t mp_camera_close(mp_obj_t self_in)
{
    mp_camera_obj_t *self = MP_OBJ_TO_PTR(self_in);

    if (!self->closed && self->camera) {
        mp_camera_stop_internal(self);
        self->camera->claimed = 0;
        if (self->camera->graph == g_imvf_graph) {
            g_imvf_users--;
        }
        self->camera = NULL;
        self->closed = 1;
    }

    int ret = mp_imvf_graph_deinit();
    if (ret != IM_VF_OK && ret != IM_VF_ERR_BUSY) {
        mp_raise_OSError(MP_EIO);
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(mp_camera_close_obj, mp_camera_close);

static mp_obj_t mp_camera_info(mp_obj_t self_in)
{
    mp_camera_obj_t *self = MP_OBJ_TO_PTR(self_in);
    mp_obj_t dict;

    mp_camera_check(self);

    if (im_vf_camera_query_info(self->camera->graph, self->index, &self->info) != IM_VF_OK) {
        mp_raise_OSError(MP_EIO);
    }

    dict = mp_obj_new_dict(0);
    mp_obj_dict_store(dict, MP_OBJ_NEW_QSTR(MP_QSTR_index), mp_obj_new_int(self->index));
    mp_obj_dict_store(dict, MP_OBJ_NEW_QSTR(MP_QSTR_width), mp_obj_new_int_from_uint(self->info.width));
    mp_obj_dict_store(dict, MP_OBJ_NEW_QSTR(MP_QSTR_height), mp_obj_new_int_from_uint(self->info.height));
    mp_obj_dict_store(dict, MP_OBJ_NEW_QSTR(MP_QSTR_fps), mp_obj_new_int_from_uint(self->camera->fps));
    mp_obj_dict_store(dict, MP_OBJ_NEW_QSTR(MP_QSTR_format), mp_obj_new_int_from_uint(mp_imvf_format(self->info.pixel_format)));
    mp_obj_dict_store(dict, MP_OBJ_NEW_QSTR(MP_QSTR_line_length), mp_obj_new_int_from_uint(self->info.line_length));
    mp_obj_dict_store(dict, MP_OBJ_NEW_QSTR(MP_QSTR_frame_size), mp_obj_new_int_from_uint(self->info.frame_size));
    mp_obj_dict_store(dict, MP_OBJ_NEW_QSTR(MP_QSTR_frame_align_size), mp_obj_new_int_from_uint(self->info.frame_align_size));

    return dict;
}
static MP_DEFINE_CONST_FUN_OBJ_1(mp_camera_info_obj, mp_camera_info);

static mp_obj_t mp_camera_read(size_t n_args, const mp_obj_t *args, mp_map_t *kw_args)
{
    enum {
        ARG_copy,
    };
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_copy, MP_ARG_BOOL, {.u_bool = false} },
    };

    mp_camera_obj_t *self = MP_OBJ_TO_PTR(args[0]);
    mp_arg_val_t vals[MP_ARRAY_SIZE(allowed_args)];
    im_vf_image_t frame;
    int ret;

    mp_arg_parse_all(n_args - 1, args + 1, kw_args, MP_ARRAY_SIZE(allowed_args), allowed_args, vals);

    mp_camera_check(self);

    if (!self->started) {
        mp_raise_OSError(MP_EPERM);
    }
    if (self->read_buffer != NULL) {
        mp_raise_OSError(MP_EBUSY);
    }

    if (im_vf_camera_query_info(self->camera->graph, self->index, &self->info) != IM_VF_OK ||
        self->info.frame_size == 0 || self->info.frame_size > SIZE_MAX - sizeof(mp_imvf_buffer_t)) {
        mp_raise_OSError(MP_EIO);
    }

    /* Allocate the Python wrapper before acquiring C-owned frame storage. */
    mp_imvf_frame_obj_t *frame_obj = NULL;
    if (!vals[ARG_copy].u_bool) {
        frame_obj = mp_obj_malloc_with_finaliser(mp_imvf_frame_obj_t, &mp_imvf_frame_type);
        frame_obj->released = 1;
    }
    mp_imvf_buffer_t *buffer = mp_imvf_buffer_alloc(self->info.frame_size);
    if (buffer == NULL) {
        mp_raise_OSError(MP_ENOMEM);
    }

    mp_camera_context_t *ctx = self->camera;
    os_mutex_lock(&g_imvf_lock);
    ctx->pending = buffer;
    ctx->capacity = self->info.frame_size;
    ctx->result = 0;
    os_mutex_unlock(&g_imvf_lock);

    uint32_t started = sys_time_get_ms();
    do {
        os_mutex_lock(&g_imvf_lock);
        ret = ctx->result;
        if (ret == 0 && (uint32_t)(sys_time_get_ms() - started) >= MPCAMERA_READ_TIMEOUT_MS) {
            ctx->pending = NULL;
            ret = IM_VF_ERR_TIMEOUT;
        }
        if (ret > 0) {
            frame = ctx->frame;
        }
        os_mutex_unlock(&g_imvf_lock);
        if (ret == 0) {
            os_msleep(1);
        }
    } while (ret == 0);

    if (ret < 0) {
        mp_imvf_buffer_free(buffer);
        mp_raise_OSError(ret == IM_VF_ERR_TIMEOUT ? MP_ETIMEDOUT : MP_EIO);
    }

    if (vals[ARG_copy].u_bool) {
        mp_obj_t obj;
        nlr_buf_t nlr;

        if (nlr_push(&nlr) != 0) {
            mp_imvf_buffer_free(buffer);
            nlr_jump(nlr.ret_val);
        }

        obj = mp_obj_new_bytes((const byte *)frame.vaddr[0], frame.data_size);
        nlr_pop();
        mp_imvf_buffer_free(buffer);
        return obj;
    }

    frame_obj->frame = frame;
    frame_obj->buffer = buffer;
    frame_obj->released = 0;

    return MP_OBJ_FROM_PTR(frame_obj);
}
static MP_DEFINE_CONST_FUN_OBJ_KW(mp_camera_read_obj, 1, mp_camera_read);

/* First call arms one C-owned copy. Poll returns None until that copy completes.
 * No frame-wait loop or Python object is used by the capture callback. */
static mp_obj_t mp_camera_read_nowait(mp_obj_t self_in)
{
    mp_camera_obj_t *self = MP_OBJ_TO_PTR(self_in);
    mp_camera_check(self);
    if (!self->started) {
        mp_raise_OSError(MP_EPERM);
    }
    mp_camera_context_t *ctx = self->camera;
    if (self->read_buffer == NULL) {
        if (im_vf_camera_query_info(ctx->graph, self->index, &self->info) != IM_VF_OK ||
            self->info.frame_size == 0 || self->info.frame_size > SIZE_MAX - sizeof(mp_imvf_buffer_t)) {
            mp_raise_OSError(MP_EIO);
        }
        mp_imvf_buffer_t *buffer = mp_imvf_buffer_alloc(self->info.frame_size);
        if (buffer == NULL) {
            mp_raise_OSError(MP_ENOMEM);
        }
        self->read_buffer = buffer;
        self->read_started = sys_time_get_ms();
        os_mutex_lock(&g_imvf_lock);
        ctx->pending = buffer;
        ctx->capacity = self->info.frame_size;
        ctx->result = 0;
        os_mutex_unlock(&g_imvf_lock);
        return mp_const_none;
    }

    im_vf_image_t frame;
    os_mutex_lock(&g_imvf_lock);
    int ret = ctx->result;
    if (ret == 0 && (uint32_t)(sys_time_get_ms() - self->read_started) >= MPCAMERA_READ_TIMEOUT_MS) {
        ctx->pending = NULL;
        ret = IM_VF_ERR_TIMEOUT;
    }
    if (ret > 0) {
        frame = ctx->frame;
    }
    os_mutex_unlock(&g_imvf_lock);
    if (ret == 0) {
        return mp_const_none;
    }
    if (ret < 0) {
        mp_camera_cancel_read(self);
        mp_raise_OSError(ret == IM_VF_ERR_TIMEOUT ? MP_ETIMEDOUT : MP_EIO);
    }

    /* Allocation failure leaves the completed copy attached for retry/close. */
    mp_imvf_frame_obj_t *obj = mp_obj_malloc_with_finaliser(mp_imvf_frame_obj_t,
        &mp_imvf_frame_type);
    obj->frame = frame;
    obj->buffer = self->read_buffer;
    obj->released = 0;
    self->read_buffer = NULL;
    return MP_OBJ_FROM_PTR(obj);
}
static MP_DEFINE_CONST_FUN_OBJ_1(mp_camera_read_nowait_obj, mp_camera_read_nowait);

#endif

static mp_obj_t mp_imvf_frame_release(mp_obj_t self_in)
{
    mp_imvf_frame_obj_t *self = MP_OBJ_TO_PTR(self_in);

    mp_imvf_frame_release_internal(self);

    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(mp_imvf_frame_release_obj, mp_imvf_frame_release);

static mp_obj_t mp_imvf_frame_width(mp_obj_t self_in)
{
    mp_imvf_frame_obj_t *self = MP_OBJ_TO_PTR(self_in);

    return mp_obj_new_int_from_uint(self->frame.width);
}
static MP_DEFINE_CONST_FUN_OBJ_1(mp_imvf_frame_width_obj, mp_imvf_frame_width);

static mp_obj_t mp_imvf_frame_height(mp_obj_t self_in)
{
    mp_imvf_frame_obj_t *self = MP_OBJ_TO_PTR(self_in);

    return mp_obj_new_int_from_uint(self->frame.height);
}
static MP_DEFINE_CONST_FUN_OBJ_1(mp_imvf_frame_height_obj, mp_imvf_frame_height);

static mp_obj_t mp_imvf_frame_format(mp_obj_t self_in)
{
    mp_imvf_frame_obj_t *self = MP_OBJ_TO_PTR(self_in);

    return mp_obj_new_int_from_uint(mp_imvf_format(self->frame.format));
}
static MP_DEFINE_CONST_FUN_OBJ_1(mp_imvf_frame_format_obj, mp_imvf_frame_format);

static mp_obj_t mp_imvf_frame_size(mp_obj_t self_in)
{
    mp_imvf_frame_obj_t *self = MP_OBJ_TO_PTR(self_in);

    return mp_obj_new_int_from_uint(self->frame.data_size);
}
static MP_DEFINE_CONST_FUN_OBJ_1(mp_imvf_frame_size_obj, mp_imvf_frame_size);

static mp_obj_t mp_imvf_frame_sequence(mp_obj_t self_in)
{
    mp_imvf_frame_obj_t *self = MP_OBJ_TO_PTR(self_in);

    return mp_obj_new_int_from_uint(self->frame.frame_id);
}
static MP_DEFINE_CONST_FUN_OBJ_1(mp_imvf_frame_sequence_obj, mp_imvf_frame_sequence);

static mp_obj_t mp_imvf_frame_timestamp(mp_obj_t self_in)
{
    mp_imvf_frame_obj_t *self = MP_OBJ_TO_PTR(self_in);

    return mp_obj_new_int_from_ull(self->frame.timestamp);
}
static MP_DEFINE_CONST_FUN_OBJ_1(mp_imvf_frame_timestamp_obj, mp_imvf_frame_timestamp);

static mp_obj_t mp_imvf_frame_unary_op(mp_unary_op_t op, mp_obj_t self_in)
{
    mp_imvf_frame_obj_t *self = MP_OBJ_TO_PTR(self_in);

    switch (op) {
    case MP_UNARY_OP_LEN:
        return mp_obj_new_int_from_uint(self->released ? 0 : self->frame.data_size);

    default:
        return MP_OBJ_NULL;
    }
}

static mp_int_t mp_imvf_frame_get_buffer(mp_obj_t self_in, mp_buffer_info_t *bufinfo, mp_uint_t flags)
{
    mp_imvf_frame_obj_t *self = MP_OBJ_TO_PTR(self_in);

    if ((flags & MP_BUFFER_WRITE) || self->released) {
        return 1;
    }

    bufinfo->buf = self->frame.vaddr[0];
    bufinfo->len = self->frame.data_size;
    bufinfo->typecode = 'B';

    return 0;
}

static const mp_rom_map_elem_t mp_imvf_frame_locals_table[] = {
    { MP_ROM_QSTR(MP_QSTR_release), MP_ROM_PTR(&mp_imvf_frame_release_obj) },
    { MP_ROM_QSTR(MP_QSTR___del__), MP_ROM_PTR(&mp_imvf_frame_release_obj) },
    { MP_ROM_QSTR(MP_QSTR_width), MP_ROM_PTR(&mp_imvf_frame_width_obj) },
    { MP_ROM_QSTR(MP_QSTR_height), MP_ROM_PTR(&mp_imvf_frame_height_obj) },
    { MP_ROM_QSTR(MP_QSTR_format), MP_ROM_PTR(&mp_imvf_frame_format_obj) },
    { MP_ROM_QSTR(MP_QSTR_size), MP_ROM_PTR(&mp_imvf_frame_size_obj) },
    { MP_ROM_QSTR(MP_QSTR_sequence), MP_ROM_PTR(&mp_imvf_frame_sequence_obj) },
    { MP_ROM_QSTR(MP_QSTR_timestamp), MP_ROM_PTR(&mp_imvf_frame_timestamp_obj) },
};
static MP_DEFINE_CONST_DICT(mp_imvf_frame_locals, mp_imvf_frame_locals_table);

static MP_DEFINE_CONST_OBJ_TYPE(
    mp_imvf_frame_type,
    MP_QSTR_Frame,
    MP_TYPE_FLAG_NONE,
    unary_op, mp_imvf_frame_unary_op,
    buffer, mp_imvf_frame_get_buffer,
    locals_dict, &mp_imvf_frame_locals
);

#ifdef CONFIG_IMVF_ENABLE_CAMERA
static const mp_rom_map_elem_t mp_camera_locals_table[] = {
    { MP_ROM_QSTR(MP_QSTR_start), MP_ROM_PTR(&mp_camera_start_obj) },
    { MP_ROM_QSTR(MP_QSTR_stop), MP_ROM_PTR(&mp_camera_stop_obj) },
    { MP_ROM_QSTR(MP_QSTR_close), MP_ROM_PTR(&mp_camera_close_obj) },
    { MP_ROM_QSTR(MP_QSTR___del__), MP_ROM_PTR(&mp_camera_close_obj) },
    { MP_ROM_QSTR(MP_QSTR_info), MP_ROM_PTR(&mp_camera_info_obj) },
    { MP_ROM_QSTR(MP_QSTR_read), MP_ROM_PTR(&mp_camera_read_obj) },
    { MP_ROM_QSTR(MP_QSTR_read_nowait), MP_ROM_PTR(&mp_camera_read_nowait_obj) },
};
static MP_DEFINE_CONST_DICT(mp_camera_locals, mp_camera_locals_table);

static MP_DEFINE_CONST_OBJ_TYPE(
    mp_camera_type,
    MP_QSTR_Camera,
    MP_TYPE_FLAG_NONE,
    make_new, mp_camera_make_new,
    locals_dict, &mp_camera_locals
);

#endif

static const mp_rom_map_elem_t mp_module_imvf_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_imvf) },
    { MP_ROM_QSTR(MP_QSTR_Frame), MP_ROM_PTR(&mp_imvf_frame_type) },
#ifdef CONFIG_IMVF_ENABLE_CAMERA
    { MP_ROM_QSTR(MP_QSTR_Camera), MP_ROM_PTR(&mp_camera_type) },
#endif
#ifdef CONFIG_IMVF_ENABLE_I2D
    { MP_ROM_QSTR(MP_QSTR_i2d), MP_ROM_PTR(&mp_imvf_i2d_obj) },
#endif
#ifdef CONFIG_IMVF_ENABLE_SCALER
    { MP_ROM_QSTR(MP_QSTR_scaler), MP_ROM_PTR(&mp_imvf_scaler_obj) },
#endif
};
static MP_DEFINE_CONST_DICT(mp_module_imvf_globals, mp_module_imvf_globals_table);

const mp_obj_module_t mp_module_imvf = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&mp_module_imvf_globals,
};

MP_REGISTER_MODULE(MP_QSTR_imvf, mp_module_imvf);
