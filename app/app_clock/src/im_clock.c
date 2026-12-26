#include "im_config.h"
#include "im_clock_alarm.h"
#include "im_clock_schedule.h"

#include <stdatomic.h>

#include "im_af_player.h"
#include "im_log.h"
#include "im_time.h"
#include "im_time_service.h"
#include "os/thread.h"

#define CLOCK_MUSIC_PATH  "/fs/clock/audio/pcm/mono_s16le_16000.pcm"
#define CLOCK_RING_LIMIT_MS (3U * 60U * 1000U)

/* UI requests ringing; the worker owns the playback handle and player reference. */
static _Atomic uint32_t s_ring_deadline; /* Monotonic milliseconds; 0 means stop/idle. */
static unsigned int s_round_regular; /* UI task only: regular occurrences eligible for snooze. */

typedef enum {
    CLOCK_AUDIO_IDLE = 0, /* No active alarm playback. */
    CLOCK_AUDIO_WAITING,  /* Waiting to acquire audio or reopen the music. */
    CLOCK_AUDIO_PLAYING,  /* IMAF reports that the alarm task is running or draining. */
} clock_audio_state_t;
static atomic_int s_audio_state;

static uint32_t clock_round_remaining(uint32_t deadline)
{
    /* Unsigned subtraction also handles the 32-bit uptime counter wrapping. */
    uint32_t remaining = deadline - sys_time_get_ms();
    return deadline != 0U && remaining <= CLOCK_RING_LIMIT_MS ? remaining : 0U;
}

static uint32_t clock_active_round(void)
{
    uint32_t deadline = atomic_load(&s_ring_deadline);

    while (deadline != 0U && clock_round_remaining(deadline) == 0U) {
        if (atomic_compare_exchange_strong(&s_ring_deadline, &deadline, 0U)) {
            return 0U;
        }
    }
    return deadline;
}

static void clock_playback_worker(void *arg)
{
    im_af_player_handle_t handle = IM_AF_PLAYER_INVALID_HANDLE;
    uint32_t worker_round = 0U;
    bool owns_player = false;
    bool release_pending = false;
    bool failure_reported = false; /* false = report next failure, true = suppress repeated warnings. */

    (void)arg;
    os_thread_detach(NULL);
    for (;;) {
        uint32_t round = clock_active_round();

        if (release_pending || round == 0U || (worker_round != 0U && worker_round != round)) {
            if (handle != IM_AF_PLAYER_INVALID_HANDLE) {
                if (im_af_player_close(handle) != IM_AF_OK) {
                    os_msleep(1000);
                    continue;
                }
                handle = IM_AF_PLAYER_INVALID_HANDLE;
            }
            if (owns_player) {
                if (im_af_player_deinit() != IM_AF_OK) {
                    release_pending = true;
                    os_msleep(1000);
                    continue;
                }
                owns_player = false;
                release_pending = false;
            }
            atomic_store(&s_audio_state, CLOCK_AUDIO_IDLE);
            worker_round = 0U;
            failure_reported = false;
            if (round == 0U) {
                os_msleep(200);
            }
            continue;
        }
        worker_round = round;

        if (!owns_player) {
            im_af_player_cfg_t player_cfg;
            atomic_store(&s_audio_state, CLOCK_AUDIO_WAITING);
            int ret = im_af_player_cfg_default(&player_cfg);
            if (ret == IM_AF_OK) {
                ret = im_af_player_init(&player_cfg);
            }
            if (ret != 0) {
                if (!failure_reported) {
                    IM_LOGW("clock: alarm audio unavailable, ret=%d", ret);
                    failure_reported = true;
                }
                os_msleep(1000);
                continue;
            }
            failure_reported = false;
            owns_player = true;
            /* The user may have dismissed the dialog during backend startup. */
            if (clock_active_round() != round) {
                continue;
            }
        }

        if (handle != IM_AF_PLAYER_INVALID_HANDLE) {
            im_af_player_task_state_t state;
            int ret = im_af_player_get_state(handle, &state);

            if (ret != IM_AF_OK || state == IM_AF_PLAYER_COMPLETED ||
                state == IM_AF_PLAYER_STOPPED || state == IM_AF_PLAYER_ERROR) {
                if (im_af_player_close(handle) != IM_AF_OK) {
                    atomic_store(&s_audio_state, CLOCK_AUDIO_WAITING);
                    os_msleep(1000);
                    continue;
                }
                handle = IM_AF_PLAYER_INVALID_HANDLE;
            } else {
                atomic_store(&s_audio_state,
                             state == IM_AF_PLAYER_RUNNING || state == IM_AF_PLAYER_DRAINING
                                 ? CLOCK_AUDIO_PLAYING : CLOCK_AUDIO_WAITING);
            }
        }

        if (handle == IM_AF_PLAYER_INVALID_HANDLE && clock_active_round() == round) {
            im_af_player_task_cfg_t cfg;
            im_af_player_file_cfg_t file;
            im_af_player_handle_t next = IM_AF_PLAYER_INVALID_HANDLE;

            im_af_player_task_cfg_set_default(&cfg);
            im_af_player_file_cfg_set_default(&file);
            cfg.name = "clock_alarm";
            cfg.pri = IM_AF_PLAYER_PRI_URGENT;
            /* Open without starting so a dismissal during file I/O can cancel playback. */
            cfg.auto_start = false;
            cfg.auto_close = false;
            file.file_type = IM_AF_PLAYER_FILE_TYPE_PCM;
            file.pcm_format.sample_rate_hz = 16000U;
            file.pcm_format.channels = 1U;
            file.pcm_format.bits_per_sample = 16U;
            file.pcm_format.sample_format = IM_AF_SAMPLE_S16LE;
            atomic_store(&s_audio_state, CLOCK_AUDIO_WAITING);
            int ret = im_af_player_open_file(CLOCK_MUSIC_PATH, &file, &cfg, &next);
            if (ret != IM_AF_OK) {
                if (!failure_reported) {
                    IM_LOGW("clock: open alarm music failed, ret=%d", ret);
                    failure_reported = true;
                }
                os_msleep(1000);
                continue;
            }
            handle = next;
            if (clock_active_round() != round) {
                continue;
            }
            ret = im_af_player_start(handle);
            if (ret != IM_AF_OK) {
                if (!failure_reported) {
                    IM_LOGW("clock: start alarm playback failed, ret=%d", ret);
                    failure_reported = true;
                }
                if (im_af_player_close(handle) == IM_AF_OK) {
                    handle = IM_AF_PLAYER_INVALID_HANDLE;
                }
                os_msleep(1000);
                continue;
            }
            failure_reported = false;
        }
        uint32_t remaining = clock_round_remaining(round);
        if (remaining != 0U) {
            os_msleep(remaining < 200U ? remaining : 200U);
        }
    }
}

bool im_clock_alarm_start(void)
{
    clock_schedule_load();
    if (os_thread_create("clock_alarm", 12U * 1024U, clock_playback_worker, NULL) == NULL) {
        IM_LOGE("clock: cannot create alarm worker");
        return false;
    }
    return true;
}

bool im_clock_alarm_check(struct tm *now)
{
    unsigned int regular_due;

    if (im_time_get_local_tm(now) != IM_OK) {
        return false;
    }

    uint32_t deadline = sys_time_get_ms() + CLOCK_RING_LIMIT_MS;
    bool due = clock_schedule_poll(now, &regular_due);

    if (clock_active_round() == 0U) {
        s_round_regular = 0U;
        if (due) {
            /* Keep zero reserved even when the uptime counter wraps. */
            atomic_store(&s_ring_deadline, deadline != 0U ? deadline : UINT32_MAX);
        }
    }
    s_round_regular |= regular_due;
    return true;
}

void im_clock_alarm_stop(void)
{
    atomic_store(&s_ring_deadline, 0U);
    s_round_regular = 0U;
}

bool im_clock_alarm_can_snooze(void)
{
    return s_round_regular != 0U && clock_active_round() != 0U;
}

bool im_clock_alarm_snooze(void)
{
    if (s_round_regular == 0U) {
        return false;
    }

    uint32_t deadline = atomic_exchange(&s_ring_deadline, 0U);
    bool snoozed = clock_round_remaining(deadline) != 0U;

    if (snoozed) {
        clock_schedule_snooze(s_round_regular);
    }
    s_round_regular = 0U;
    return snoozed;
}

clock_alarm_status_t im_clock_alarm_status(void)
{
    if (clock_active_round() != 0U) {
        return atomic_load(&s_audio_state) == CLOCK_AUDIO_PLAYING
            ? CLOCK_ALARM_RINGING : CLOCK_ALARM_WAITING;
    }
    return atomic_load(&s_audio_state) == CLOCK_AUDIO_IDLE
        ? CLOCK_ALARM_IDLE : CLOCK_ALARM_STOPPING;
}
