/* UI slots are writable only after their read leases retire. The native
 * LVGL8/9 ports call render_begin before either clear or drawing can start. */
#include <stdbool.h>
#include <string.h>
#include <os.h>
#include "im_log.h"
#include "lv_port_overlay.h"
#include "lv_port_lvgl_mutex.h"

#define READ_SLOTS 8U

static lv_port_overlay_producer_config_t s_producer;
static bool s_bound, s_shared, s_accept_reads, s_faulted;
static bool s_legacy_bind_ok = true;
static int s_mode = LV_PORT_OVERLAY_MODE_DIRECT;
static int s_front = -1;
static int s_writer = -1;
static int s_update_status;
static lv_port_overlay_state_t s_state;
static uint32_t s_serial, s_next_token, s_generation;
static uint64_t s_version;
static uint32_t s_readers[2], s_ready_inflight, s_notify_inflight;
static bool s_ack_pending;
static struct {
    uint32_t token, generation;
    uint8_t index;
    bool active;
} s_reads[READ_SLOTS];
static void (*s_legacy_ready)(void);
static void (*s_notify)(void *);
static void *s_notify_data;

static uint32_t readers(void)
{
    return s_readers[0] + s_readers[1];
}

static bool idle(void)
{
    return !readers() && s_writer < 0 && !s_ready_inflight &&
        !s_ack_pending && s_state != LV_PORT_OVERLAY_ACQUIRED;
}

static void fill(lv_port_overlay_frame_t *f, int index)
{
    memset(f, 0, sizeof(*f));
    f->vaddr = s_producer.buffers[index];
    f->width = s_producer.width;
    f->height = s_producer.height;
    f->stride = s_producer.stride;
    f->data_size = (size_t)f->stride * f->height;
    f->buffer_index = (uint8_t)index;
    f->buffer_count = 2;
    f->serial = s_serial;
    f->content_version = s_version;
}

static void legacy_ready(void *unused)
{
    (void)unused;
    if (s_legacy_ready) {
        s_legacy_ready();
    }
}
/* Callback registration cannot change until this reference is dropped. */
static void run_ready(void (*cb)(void *), void *data)
{
    if (!cb) {
        return;
    }
    cb(data); /* Never take the GUI mutex here. */
    os_enter_critical();
    --s_ready_inflight;
    os_exit_critical();
}

int lv_port_overlay_bind_producer(const lv_port_overlay_producer_config_t *p)
{
    uint64_t bytes;
    if (!p || !p->buffers[0] || !p->buffers[1] ||
        p->buffers[0] == p->buffers[1] || !p->stride || !p->ready) {
        return -1;
    }
    bytes = (uint64_t)p->stride * p->height;
    if (p->guarded_full && (!p->width || !p->height ||
        (uint64_t)p->width * 4U > p->stride || bytes > SIZE_MAX ||
        bytes > p->capacity[0] || bytes > p->capacity[1])) {
        return -1;
    }
    os_enter_critical();
    if (s_bound || !idle() || s_notify || s_notify_inflight) {
        os_exit_critical();
        return -1;
    }
    s_producer = *p;
    s_bound = true;
    s_faulted = false;
    s_mode = LV_PORT_OVERLAY_MODE_DIRECT;
    s_writer = -1;
    s_front = -1;
    s_accept_reads = false;
    s_shared = false;
    s_state = LV_PORT_OVERLAY_IDLE;
    s_update_status = 0;
    ++s_generation;
    if (!s_generation) {
        ++s_generation;
    }
    memset(s_reads, 0, sizeof(s_reads));
    os_exit_critical();
    return 0;
}

int lv_port_overlay_unbind_producer(void)
{
    os_enter_critical();
    if (!idle() || s_notify || s_notify_inflight) {
        os_exit_critical();
        return -1;
    }
    memset(&s_producer, 0, sizeof(s_producer));
    s_faulted = false;
    s_accept_reads = false;
    s_shared = false;
    s_bound = false;
    s_mode = LV_PORT_OVERLAY_MODE_DIRECT;
    s_writer = -1;
    s_front = -1;
    s_update_status = 0;
    memset(s_reads, 0, sizeof(s_reads));
    os_exit_critical();
    return 0;
}

void lv_port_overlay_render_begin(void *pixels)
{
    bool reported = false;
    for (;;) {
        int index;
        os_enter_critical();
        index = pixels == s_producer.buffers[0] ? 0 :
            pixels == s_producer.buffers[1] ? 1 : -1;
        if (s_bound && s_producer.guarded_full && index >= 0 &&
            !s_faulted && !s_readers[index] && s_writer < 0) {
            /* FULL normally alternates away from front. If the native port
             * reuses front, withdraw it atomically before any pixel changes. */
            if (s_front == index) {
                s_front = -1;
            }
            s_writer = index;
            os_exit_critical();
            return;
        }
        if (!s_bound || !s_producer.guarded_full || index < 0) {
            s_faulted = true;
        }
        os_exit_critical();
        if (s_faulted && !reported) {
            IM_LOGE("LVGL render ownership fault; writes remain sealed");
            reported = true;
        }
        os_msleep(1U);
    }
}

int lv_port_overlay_publish(void *pixels)
{
    int index;
    void (*ack)(void *) = NULL;
    void (*notify)(void *) = NULL;
    void *ack_data = NULL;
    void *notify_data = NULL;
    os_enter_critical();
    index = pixels == s_producer.buffers[0] ? 0 :
        pixels == s_producer.buffers[1] ? 1 : -1;
    if (!s_bound || index < 0 || s_readers[index] || s_ack_pending ||
        (s_producer.guarded_full && s_writer != index)) {
        s_faulted = true;
        os_exit_critical();
        return -1;
    }
    s_writer = -1;
    s_front = index;
    ++s_serial;
    ++s_version;
    if (s_mode == LV_PORT_OVERLAY_MODE_OVERLAY) {
        s_update_status = 1;
        if (s_shared) {
            ack = s_producer.ready;
            ack_data = s_producer.ready_data;
            if (ack) {
                ++s_ready_inflight;
            }
        } else {
            s_state = LV_PORT_OVERLAY_PENDING;
            s_ack_pending = true;
        }
        notify = s_notify;
        notify_data = s_notify_data;
        if (notify) {
            ++s_notify_inflight;
        }
    }
    os_exit_critical();
    run_ready(ack, ack_data);
    if (notify) {
        notify(notify_data);
        os_enter_critical();
        --s_notify_inflight;
        os_exit_critical();
    }
    return 0;
}

int lv_port_overlay_enter_shared_locked(void)
{
    int ret = 0;
    os_enter_critical();
    if (!s_bound || !s_producer.guarded_full || s_faulted || !idle()) {
        ret = -1;
    } else {
        s_mode = LV_PORT_OVERLAY_MODE_OVERLAY;
        s_accept_reads = true;
        s_shared = true;
        s_update_status = 0;
    }
    os_exit_critical();
    return ret;
}

int lv_port_overlay_enter_shared(void)
{
    int ret;
    if (lv_port_lvgl_mutex_is_owner()) {
        return -1;
    }
    lv_port_lvgl_mutex_lock();
    ret = lv_port_overlay_enter_shared_locked();
    lv_port_lvgl_mutex_unlock();
    return ret;
}

int lv_port_overlay_enter(void)
{
    int ret = 0;
    if (lv_port_lvgl_mutex_is_owner()) {
        return -1;
    }
    lv_port_lvgl_mutex_lock();
    os_enter_critical();
    if (!s_bound || s_faulted || !idle()) {
        ret = -1;
    } else {
        s_mode = LV_PORT_OVERLAY_MODE_OVERLAY;
        s_accept_reads = false;
        s_shared = false;
        s_update_status = 0;
    }
    os_exit_critical();
    lv_port_lvgl_mutex_unlock();
    return ret;
}

int lv_port_overlay_exit_locked(void)
{
    void (*ack)(void *) = NULL;
    void *data = NULL;
    os_enter_critical();
    if (readers() || s_writer >= 0 || s_ready_inflight ||
        s_state == LV_PORT_OVERLAY_ACQUIRED) {
        os_exit_critical();
        return -1;
    }
    if (s_ack_pending) {
        ack = s_producer.ready;
        data = s_producer.ready_data;
        s_ack_pending = false;
        if (ack) {
            ++s_ready_inflight;
        }
    }
    s_mode = LV_PORT_OVERLAY_MODE_DIRECT;
    s_accept_reads = false;
    s_shared = false;
    s_state = LV_PORT_OVERLAY_IDLE;
    s_update_status = 0;
    os_exit_critical();
    run_ready(ack, data);
    return 0;
}

int lv_port_overlay_exit_checked(void)
{
    /* Release a legacy pending flush before waiting for its GUI mutex. */
    if (lv_port_lvgl_mutex_is_owner()) {
        return -1;
    }
    os_enter_critical();
    if (readers() || s_writer >= 0 || s_ready_inflight ||
        s_state == LV_PORT_OVERLAY_ACQUIRED) {
        os_exit_critical();
        return -1;
    }
    s_accept_reads = false;
    os_exit_critical();
    lv_port_overlay_flush_ready();
    lv_port_lvgl_mutex_lock();
    int ret = lv_port_overlay_exit_locked();
    lv_port_lvgl_mutex_unlock();
    return ret;
}

void lv_port_overlay_exit(void)
{
    if (lv_port_overlay_exit_checked()) {
        IM_LOGW("LVGL overlay exit busy; retain buffers");
    }
}

void lv_port_overlay_set_mode(int mode)
{
    if (mode) {
        lv_port_overlay_exit();
    } else if (lv_port_overlay_enter()) {
        IM_LOGW("LVGL overlay enter busy");
    }
}

int lv_port_overlay_get_mode(void)
{
    int mode;
    os_enter_critical();
    mode = s_mode;
    os_exit_critical();
    return mode;
}

int lv_port_overlay_acquire_current(lv_port_overlay_frame_t *frame_out,
                                    uint32_t *token_out)
{
    unsigned i;
    if (!frame_out || !token_out) {
        return -1;
    }
    os_enter_critical();
    if (!s_bound || !s_shared || !s_accept_reads || s_faulted) {
        os_exit_critical();
        return -1;
    }
    if (s_front < 0) {
        os_exit_critical();
        return 0;
    }
    for (i = 0; i < READ_SLOTS; ++i) {
        if (!s_reads[i].active) {
            break;
        }
    }
    /* Never wrap a token into an old lease, including across reinitialization. */
    if (i == READ_SLOTS || s_next_token == UINT32_MAX) {
        os_exit_critical();
        return -1;
    }
    s_reads[i].token = ++s_next_token;
    s_reads[i].generation = s_generation;
    s_reads[i].active = true;
    s_reads[i].index = (uint8_t)s_front;
    ++s_readers[s_front];
    fill(frame_out, s_front);
    *token_out = s_reads[i].token;
    os_exit_critical();
    return 1;
}

int lv_port_overlay_release_current(uint32_t token)
{
    unsigned i;
    os_enter_critical();
    for (i = 0; i < READ_SLOTS; ++i) {
        if (token && s_reads[i].token == token &&
            s_reads[i].generation == s_generation) {
            break;
        }
    }
    if (i == READ_SLOTS) {
        os_exit_critical();
        return -1;
    }
    if (s_reads[i].active) {
        --s_readers[s_reads[i].index];
        s_reads[i].active = false;
    }
    os_exit_critical();
    return 0;
}

int lv_port_overlay_acquire_pending(lv_port_overlay_frame_t *f)
{
    if (!f) {
        return -1;
    }
    os_enter_critical();
    if (s_shared || s_mode || s_state != LV_PORT_OVERLAY_PENDING) {
        os_exit_critical();
        return 0;
    }
    s_state = LV_PORT_OVERLAY_ACQUIRED;
    fill(f, s_front);
    os_exit_critical();
    return 1;
}

int lv_port_overlay_release(uint32_t serial)
{
    os_enter_critical();
    if (s_shared || serial != s_serial || s_state != LV_PORT_OVERLAY_ACQUIRED) {
        os_exit_critical();
        return -1;
    }
    s_state = LV_PORT_OVERLAY_IDLE;
    s_update_status = 0;
    os_exit_critical();
    lv_port_overlay_flush_ready();
    return 0;
}

void lv_port_overlay_flush_ready(void)
{
    void (*ack)(void *) = NULL;
    void *data = NULL;
    os_enter_critical();
    if (!s_shared && s_ack_pending && s_state != LV_PORT_OVERLAY_ACQUIRED) {
        s_ack_pending = false;
        s_state = LV_PORT_OVERLAY_IDLE;
        ack = s_producer.ready;
        data = s_producer.ready_data;
        if (ack) {
            ++s_ready_inflight;
        }
    }
    os_exit_critical();
    run_ready(ack, data);
}

int lv_port_overlay_get_current_frame(lv_port_overlay_frame_t *f)
{
    if (!f) {
        return -1;
    }
    os_enter_critical();
    if (!s_bound || s_front < 0) {
        os_exit_critical();
        return -1;
    }
    fill(f, s_front);
    os_exit_critical();
    return 0;
}

void *lv_port_overlay_get_ui_buf(void)
{
    void *p;
    os_enter_critical();
    p = s_front < 0 ? NULL : s_producer.buffers[s_front];
    os_exit_critical();
    return p;
}

uint32_t lv_port_overlay_active_readers(void)
{
    uint32_t n;
    os_enter_critical();
    n = readers();
    os_exit_critical();
    return n;
}

int lv_port_overlay_can_deinit(void)
{
    bool ok;
    os_enter_critical();
    ok = idle() && !s_notify && !s_notify_inflight;
    os_exit_critical();
    return ok;
}

int lv_port_overlay_get_update_status(void)
{
    int n;
    os_enter_critical();
    n = s_update_status;
    os_exit_critical();
    return n;
}

int lv_port_overlay_set_update_status(int n)
{
    os_enter_critical();
    s_update_status = !!n;
    os_exit_critical();
    return 0;
}

int lv_port_overlay_bind_notify(void (*notify)(void *), void *data)
{
    if (!notify) {
        return -1;
    }
    os_enter_critical();
    if (s_notify || s_notify_inflight || !s_bound) {
        os_exit_critical();
        return -1;
    }
    s_notify = notify;
    s_notify_data = data;
    os_exit_critical();
    return 0;
}

int lv_port_overlay_clear_notify(uint64_t deadline_us)
{
    for (;;) {
        bool done;
        os_enter_critical();
        s_notify = NULL;
        done = s_notify_inflight == 0;
        if (done) {
            s_notify_data = NULL;
        }
        os_exit_critical();
        if (done) {
            return 0;
        }
        if (!systick_us_to_timeout(deadline_us)) {
            return -1;
        }
        os_msleep(1U);
    }
}

void lv_port_overlay_set_notify(void (*notify)(void *), void *data)
{
    int ret = notify ? lv_port_overlay_bind_notify(notify, data) :
        lv_port_overlay_clear_notify(timeout_to_systick_us(0));
    if (ret) {
        IM_LOGW("LVGL notify binding busy; retry checked operation");
    }
}

void lv_port_overlay_on_flush(void *pixels)
{
    if (lv_port_overlay_publish(pixels)) {
        IM_LOGE("LVGL flush ownership violation");
    }
}

void lv_port_overlay_set_buffers(void *a, void *b, uint32_t stride)
{
    lv_port_overlay_producer_config_t p = {0};
    int ret;
    if (!a && !b) {
        ret = lv_port_overlay_unbind_producer();
    } else {
        p.buffers[0] = a;
        p.buffers[1] = b;
        p.stride = stride;
        p.ready = legacy_ready;
        ret = lv_port_overlay_bind_producer(&p);
    }
    s_legacy_bind_ok = ret == 0;
    if (ret) {
        IM_LOGW("LVGL buffer binding busy; original registration retained");
    }
}

void lv_port_overlay_bind_ready_cb(void (*cb)(void))
{
    os_enter_critical();
    if (s_legacy_bind_ok && idle() &&
        (!s_bound || !s_producer.guarded_full)) {
        s_legacy_ready = cb;
    }
    os_exit_critical();
}
