/**
 * @file ai_assistant_audio_backend.c
 * @brief Manage the shared audio backend used by the assistant and the Audio page.
 *
 * The home screen and Audio page can share the backend. Before another app takes
 * ownership, release the player, capture, 3A, and KWS resources. On return to the
 * home screen, restart asynchronously after the departing page releases the player.
 */
#include <errno.h>
#include <string.h>
#include <unistd.h>

#include "im_config.h"
#include "im_log.h"
#include "os/mutex.h"
#include "os/thread.h"

#include "ai_assistant_audio_backend.h"
#include "im_af_player.h"
#include "ai_assistant.h"
#include "internal/ai_assistant_kws.h"
#include "os/os.h"
#include "os/thread_cond.h"
#include "im_af_cap.h"
#include "json_utils.h"

#define AI_ASSISTANT_3A_INI_PATH "/fs/ai_assistant/voxa.ini"
#define AI_ASSISTANT_VOLUME_JSON_PATH "/fs/system/volume.json"
#define AI_ASSISTANT_VOLUME_MAX_PERCENT 150
#define AI_KWS_START_TIMEOUT_MS 5000U
/** Schedule up to three startup attempts after the departing page releases the player. */
#define AI_RESTORE_RETRY_MS 100U
#define AI_RESTORE_TIMEOUT_MS 5000U
#define AI_RESTORE_MAX_ATTEMPTS 3U
#define AI_RESTORE_STACK_BYTES (12U * 1024U)

static int ai_assistant_volume_percent(const cJSON *audio, const char *key)
{
    const cJSON *item = cJSON_GetObjectItem(audio, key);
    int vol = 100;

    if (cJSON_IsNumber(item)) {
        vol = item->valueint;
    }
    if (vol < 0) {
        vol = 0;
    } else if (vol > AI_ASSISTANT_VOLUME_MAX_PERCENT) {
        vol = AI_ASSISTANT_VOLUME_MAX_PERCENT;
    }
    return vol;
}

/**
 * @brief Apply the configured startup playback and capture levels.
 * @pre The player and capture subsystems are initialized.
 */
static void ai_assistant_apply_volume(void)
{
    /* Convert the configured capture percentage to a hardware gain step. */
    static const uint32_t capture_gain[] = { 0u, 70u, 71u, 72u, 74u, 75u, 76u, 77u, 79u, 80u, 81u };
    cJSON *root = json_load(AI_ASSISTANT_VOLUME_JSON_PATH);
    const cJSON *audio;
    unsigned int level;
    uint32_t output;
    int player_ret;
    int cap_ret;

    if (root == NULL) {
        IM_LOGW("audio: cannot read %s", AI_ASSISTANT_VOLUME_JSON_PATH);
        return;
    }
    audio = cJSON_GetObjectItem(root, "audio");
    level = (unsigned int)ai_assistant_volume_percent(audio, "volume_in") / 10U;
    output = (uint32_t)ai_assistant_volume_percent(audio, "volume_out");
    json_release(root);

    if (level >= sizeof(capture_gain) / sizeof(capture_gain[0])) {
        level = sizeof(capture_gain) / sizeof(capture_gain[0]) - 1U;
    }
    player_ret = im_af_player_set_volume(output);
    cap_ret = im_af_cap_set_volume(capture_gain[level]);
    if (player_ret != IM_AF_OK && player_ret != IM_AF_ERR_BAD_STATE) {
        IM_LOGE("audio: set player volume failed: %d", player_ret);
    }
    if (cap_ret != IM_AF_OK && cap_ret != IM_AF_ERR_INVALID_PARAM) {
        IM_LOGE("audio: set capture volume failed: %d", cap_ret);
    }
}

/**
 * Initialize the player, capture, KWS, and cloud backend in that order. The Audio
 * page may continue in local mode if KWS or cloud initialization fails. Release initialized
 * resources in reverse order and retain any pending cleanup for retry.
 */
typedef enum {
    VOICEBACKEND_IDLE = 0,
    VOICEBACKEND_RESTORING,
    VOICEBACKEND_STARTING, /**< The startup task owns the resources and waits for KWS without holding the lock. */
    VOICEBACKEND_RESTORE_CANCELLING, /**< Cancellation requested; the startup task must complete cleanup. */
    VOICEBACKEND_LOCAL_READY, /**< Audio capture and playback are available without cloud services. */
    VOICEBACKEND_READY,
    VOICEBACKEND_CLEANUP_HOLD, /**< Cleanup is incomplete; resources cannot be reassigned. */
} voicebackend_state_t;

enum {
    VOICEBACKEND_RELEASE_PLAYER = 1U << 0,
    VOICEBACKEND_RELEASE_CAPTURE = 1U << 1,
    VOICEBACKEND_RELEASE_KWS = 1U << 2,
    VOICEBACKEND_RELEASE_CLOUD = 1U << 3,
};

typedef enum {
    AI_AUDIO_USER_ASSISTANT = 1U << 0,
    AI_AUDIO_USER_PAGE = 1U << 1,
} ai_audio_user_t;

/** Serialize ownership changes during startup, shutdown, and recovery. */
static DEFINE_MUTEX(g_state_lock);
static DEFINE_THREADCOND(g_restore_done);
static voicebackend_state_t g_voicebackend_state = VOICEBACKEND_IDLE;
/** Ownership mask: each AI_AUDIO_USER_* bit is 1 while its client holds a reference. */
static unsigned int g_voicebackend_owners;
/** Resources managed by this module. Clear each bit only after successful release. */
static unsigned int g_voicebackend_pending_release;

static int im_ai_assistant_audio_stop_locked(void);

bool im_ai_assistant_audio_is_owned(void)
{
    bool shareable;

    os_mutex_lock(&g_state_lock);
    shareable = (g_voicebackend_state == VOICEBACKEND_READY);
    os_mutex_unlock(&g_state_lock);
    return shareable;
}

static int im_ai_assistant_audio_start_locked(ai_audio_user_t user)
{
    im_af_player_cfg_t player_cfg;
    im_af_cap_cfg_t cap_cfg;
    int ret;

    /*
    * If the player is exclusively held by another application, or the previous
    * user has not yet finished releasing it, keep waiting.
    * Do not directly attach to a player on a different playback path, such as
    * Bluetooth.
    */
    if (im_af_player_is_initialized()) {
        return -EBUSY;
    }

    if (access(AI_ASSISTANT_3A_INI_PATH, R_OK) != 0) {
        return -errno;
    }

    ret = im_af_player_cfg_default(&player_cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }
    player_cfg.stream_buffer_ms = 2000u;
    player_cfg.stream_start_threshold_ms = 40u;
    player_cfg.use_aic_path = true;
    player_cfg.enable_decoder = true;
    player_cfg.enable_fmt_conv = true;
    ret = im_af_player_init(&player_cfg);
    if (ret != IM_AF_OK) {
        return ret == IM_AF_ERR_BUSY ? -EBUSY : ret;
    }
    g_voicebackend_pending_release |= VOICEBACKEND_RELEASE_PLAYER;

    im_af_cap_cfg_default(&cap_cfg);
    cap_cfg.loop_enabled = true;
    cap_cfg.audio_3a.enabled = true;
    memcpy(cap_cfg.audio_3a.ini_path, AI_ASSISTANT_3A_INI_PATH, sizeof(AI_ASSISTANT_3A_INI_PATH));
    cap_cfg.cap_output_mask = IM_AF_CAP_OUTPUT_CAP | IM_AF_CAP_OUTPUT_LOOP |
                              IM_AF_CAP_OUTPUT_PROCESSED | IM_AF_CAP_OUTPUT_PROCESSED_FOR_VI;
    ret = im_af_cap_init(&cap_cfg);
    if (ret != IM_AF_OK) {
        goto out_cleanup;
    }
    g_voicebackend_pending_release |= VOICEBACKEND_RELEASE_CAPTURE;

    ai_assistant_apply_volume();
    ret = im_af_cap_start();
    if (ret != IM_AF_OK) {
        goto out_cleanup;
    }

    /** A KWS startup timeout does not guarantee the worker has exited. */
    g_voicebackend_pending_release |= VOICEBACKEND_RELEASE_KWS;
    g_voicebackend_state = VOICEBACKEND_STARTING;
    os_mutex_unlock(&g_state_lock);
    ret = im_va_kws_start(AI_KWS_START_TIMEOUT_MS);
    os_mutex_lock(&g_state_lock);
    if (g_voicebackend_state == VOICEBACKEND_RESTORE_CANCELLING) {
        ret = -ECANCELED;
        goto out_cleanup;
    }
    if (ret != 0) {
        if (user != AI_AUDIO_USER_ASSISTANT) {
            IM_LOGW("audio: KWS unavailable, ret=%d; keeping local audio", ret);
            g_voicebackend_state = VOICEBACKEND_LOCAL_READY;
            return 0;
        }
        goto out_cleanup;
    }

    g_voicebackend_pending_release |= VOICEBACKEND_RELEASE_CLOUD;
    ret = im_va_service_start();
    if (ret != 0) {
        if (user != AI_AUDIO_USER_ASSISTANT) {
            /** An unsuccessful or disabled cloud startup leaves no running cloud backend. */
            g_voicebackend_pending_release &= ~VOICEBACKEND_RELEASE_CLOUD;
            IM_LOGW("audio: cloud backend unavailable, ret=%d; keeping local audio", ret);
            g_voicebackend_state = VOICEBACKEND_LOCAL_READY;
            return 0;
        }
        goto out_cleanup;
    }

    g_voicebackend_state = VOICEBACKEND_READY;
    return IM_AF_OK;

out_cleanup:
    /** Release the acquired resources and return the startup error. */
    g_voicebackend_state = VOICEBACKEND_CLEANUP_HOLD;
    (void)im_ai_assistant_audio_stop_locked();
    return ret;
}

static int im_ai_assistant_audio_stop_locked(void)
{
    int ret;

    if (g_voicebackend_state == VOICEBACKEND_IDLE) {
        return 0;
    }

    g_voicebackend_state = VOICEBACKEND_CLEANUP_HOLD;
    if ((g_voicebackend_pending_release & VOICEBACKEND_RELEASE_CLOUD) != 0U) {
        ret = im_va_service_stop();
        if (ret != 0) {
            IM_LOGE("voice assistant: backend stop failed, ret=%d", ret);
            return ret;
        }
        g_voicebackend_pending_release &= ~VOICEBACKEND_RELEASE_CLOUD;
    }

    if ((g_voicebackend_pending_release & VOICEBACKEND_RELEASE_KWS) != 0U) {
        ret = im_va_kws_stop();
        if (ret != 0) {
            /** Retain capture resources until the KWS worker exits. */
            IM_LOGD("voice assistant: KWS stop timed out; keeping audio resources");
            return -EBUSY;
        }
        g_voicebackend_pending_release &= ~VOICEBACKEND_RELEASE_KWS;
    }

    if ((g_voicebackend_pending_release & VOICEBACKEND_RELEASE_CAPTURE) != 0U) {
        /** Stop this owner's stream reference before releasing its cap session. */
        ret = im_af_cap_stop();
        if (ret == IM_AF_OK) {
            ret = im_af_cap_deinit();
        }
        if (ret != IM_AF_OK) {
            IM_LOGE("voice assistant: capture release failed, ret=%d", ret);
            return ret;
        }
        g_voicebackend_pending_release &= ~VOICEBACKEND_RELEASE_CAPTURE;
    }

    if ((g_voicebackend_pending_release & VOICEBACKEND_RELEASE_PLAYER) != 0U) {
        ret = im_af_player_deinit();
        if (ret != IM_AF_OK) {
            IM_LOGE("voice assistant: player release failed, ret=%d", ret);
            return ret;
        }
        g_voicebackend_pending_release &= ~VOICEBACKEND_RELEASE_PLAYER;
    }

    g_voicebackend_state = VOICEBACKEND_IDLE;
    return 0;
}

/**
 * @brief Acquire a backend reference with g_state_lock held.
 *
 * If the final release fails, the owner retains its reference and must retry cleanup
 * before another consumer can acquire the backend.
 */
static int im_ai_assistant_audio_acquire_locked(ai_audio_user_t user)
{
    int ret;

    if (g_voicebackend_owners == 0U) {
        if (g_voicebackend_state != VOICEBACKEND_IDLE) {
            ret = im_ai_assistant_audio_stop_locked();
            if (ret != 0) {
                return ret;
            }
        }
        ret = im_ai_assistant_audio_start_locked(user);
        os_thread_cond_broadcast(&g_restore_done);
        if (ret != 0) {
            return ret;
        }
    } else if (g_voicebackend_state == VOICEBACKEND_LOCAL_READY) {
        /** Local audio is usable by the Audio page without the cloud backend. */
        if (user == AI_AUDIO_USER_ASSISTANT) {
            return -EBUSY;
        }
    } else if (g_voicebackend_state != VOICEBACKEND_READY) {
        return -EBUSY;
    }

    g_voicebackend_owners |= (unsigned int)user;
    return 0;
}

static int im_ai_assistant_audio_release_locked(ai_audio_user_t user)
{
    unsigned int remaining = g_voicebackend_owners & ~(unsigned int)user;

    if (remaining == 0U) {
        /** Retry cleanup if a startup attempt left resources allocated. */
        int ret = im_ai_assistant_audio_stop_locked();

        if (ret != 0) {
            return ret;
        }
    }

    g_voicebackend_owners = remaining;
    return 0;
}

/**
 * @brief Wait for an active startup from a background task.
 *
 * The caller holds g_state_lock on entry and return. The condition wait releases
 * the lock so the startup task can complete initialization or cancellation.
 */
static int im_ai_assistant_audio_wait_restore_locked(bool cancel)
{
    const uint64_t deadline = timeout_to_systick_us(AI_RESTORE_TIMEOUT_MS);

    while (g_voicebackend_state == VOICEBACKEND_RESTORING ||
           g_voicebackend_state == VOICEBACKEND_STARTING ||
           g_voicebackend_state == VOICEBACKEND_RESTORE_CANCELLING) {
        if (cancel) {
            g_voicebackend_state = VOICEBACKEND_RESTORE_CANCELLING;
        }
        if (systick_us_to_timeout(deadline) == 0U) {
            return -ETIMEDOUT;
        }
        os_thread_cond_wait_until(&g_restore_done, &g_state_lock, deadline);
    }
    return 0;
}

int im_ai_assistant_audio_acquire_for_page(void)
{
    int ret;

    os_mutex_lock(&g_state_lock);
    /** Reuse an existing page reference without acquiring it twice. */
    ret = im_ai_assistant_audio_wait_restore_locked(false);
    if (ret == 0) {
        ret = im_ai_assistant_audio_acquire_locked(AI_AUDIO_USER_PAGE);
    }
    os_mutex_unlock(&g_state_lock);
    return ret;
}

int im_ai_assistant_audio_release_for_page(void)
{
    int ret = 0;

    os_mutex_lock(&g_state_lock);
    if ((g_voicebackend_owners & AI_AUDIO_USER_PAGE) != 0U) {
        ret = im_ai_assistant_audio_release_locked(AI_AUDIO_USER_PAGE);
    }
    os_mutex_unlock(&g_state_lock);
    return ret;
}

static void im_ai_assistant_audio_restore_thread(void *arg)
{
    unsigned int waited_ms = 0;
    unsigned int attempts = 0;
    int ret = -EBUSY;

    (void)arg;
    os_thread_detach(NULL);

    for (;;) {
        os_mutex_lock(&g_state_lock);
        if (g_voicebackend_state == VOICEBACKEND_RESTORE_CANCELLING) {
            g_voicebackend_state = VOICEBACKEND_IDLE;
            os_thread_cond_broadcast(&g_restore_done);
            os_mutex_unlock(&g_state_lock);
            return;
        }

        /** Join a shared player, or wait for a departing page's exclusive player. */
        g_voicebackend_state = VOICEBACKEND_IDLE;
        ret = im_ai_assistant_audio_acquire_locked(AI_AUDIO_USER_ASSISTANT);
        if (ret == 0) {
            os_mutex_unlock(&g_state_lock);
            return;
        }
        if (g_voicebackend_state != VOICEBACKEND_IDLE) {
            /** Retain the pending cleanup state until resources are released. */
            os_mutex_unlock(&g_state_lock);
            IM_LOGD("voice assistant: restore failed with cleanup pending, ret=%d", ret);
            return;
        }
        if (ret != -EBUSY) {
            ++attempts;
            /** Do not retry after cancellation or when cloud service is disabled by configuration. */
            if (ret == -ECANCELED || ret == VA_SERVICE_START_CONFIG_DISABLED) {
                os_mutex_unlock(&g_state_lock);
                return;
            }
            if (attempts >= AI_RESTORE_MAX_ATTEMPTS) {
                os_mutex_unlock(&g_state_lock);
                IM_LOGW("voice assistant: restore stopped after %u attempts, ret=%d",
                        attempts, ret);
                return;
            }
        }
        g_voicebackend_state = VOICEBACKEND_RESTORING;

        if (waited_ms >= AI_RESTORE_TIMEOUT_MS) {
            g_voicebackend_state = VOICEBACKEND_IDLE;
            os_thread_cond_broadcast(&g_restore_done);
            os_mutex_unlock(&g_state_lock);
            IM_LOGD("voice assistant: restore timed out after %u ms, ret=%d", waited_ms, ret);
            return;
        }
        os_mutex_unlock(&g_state_lock);
        os_msleep(AI_RESTORE_RETRY_MS);
        waited_ms += AI_RESTORE_RETRY_MS;
    }
}

int im_ai_assistant_audio_backend_stop(void)
{
    int ret;

    os_mutex_lock(&g_state_lock);
    ret = im_ai_assistant_audio_wait_restore_locked(true);
    if (ret == 0) {
        ret = im_ai_assistant_audio_release_locked(AI_AUDIO_USER_ASSISTANT);
    }
    os_mutex_unlock(&g_state_lock);
    return ret;
}

int im_ai_assistant_audio_backend_start(void)
{
    thread_ptr_t thread;
    int ret = 0;

    os_mutex_lock(&g_state_lock);
    if (g_voicebackend_state == VOICEBACKEND_RESTORING ||
        g_voicebackend_state == VOICEBACKEND_STARTING ||
        (g_voicebackend_state == VOICEBACKEND_READY && (g_voicebackend_owners & AI_AUDIO_USER_ASSISTANT) != 0U)) {
        os_mutex_unlock(&g_state_lock);
        return 0;
    }
    if (g_voicebackend_state == VOICEBACKEND_READY) {
        /** If Audio owns a ready backend, add the assistant reference without starting a worker. */
        ret = im_ai_assistant_audio_acquire_locked(AI_AUDIO_USER_ASSISTANT);
        os_mutex_unlock(&g_state_lock);
        return ret;
    }
    if (g_voicebackend_state != VOICEBACKEND_IDLE) {
        os_mutex_unlock(&g_state_lock);
        return -EBUSY;
    }

    g_voicebackend_state = VOICEBACKEND_RESTORING;
    thread = os_thread_create("va_restore", AI_RESTORE_STACK_BYTES,
                              im_ai_assistant_audio_restore_thread, NULL);
    if (thread == NULL) {
        g_voicebackend_state = VOICEBACKEND_IDLE;
        IM_LOGE("voice assistant: restore thread create failed");
        ret = -ENOMEM;
    }
    os_mutex_unlock(&g_state_lock);
    return ret;
}
