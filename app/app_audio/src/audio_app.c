/**
 * @file audio_app.c
 * @brief Audio application lifecycle and audio backend selection.
 */

#include <stdio.h>
#include <string.h>

#include "im_config.h"
#include "audio_app.h"
#include "audio_background.h"
#ifdef CONFIG_COMPONENT_ALGORITHM_KWS
#include "audio_kws.h"
#endif
#include "audio_record.h"
#include "audio_run_status_ctrl.h"
#include "im_audio_cfg.h"
#include "im_af_cap.h"
#include "im_af_player.h"
#include "im_time_service.h"
#ifdef CONFIG_APP_AI_ASSISTANT
#include "ai_assistant_audio_backend.h"
#elif defined(CONFIG_COMPONENT_ALIYUN_SDK)
#include "aliyun.h"
#include "aliyun_business.h"
#endif
#include "im_log.h"

#define IM_AUDIO_3A_INI_PATH "/fs/audio/config/voxa.ini"

static volatile audio_run_status_t audio_status = AUDIO_RUN_INIT;

/**
 * @brief Set an initial clock value for naming recordings.
 * Leave a valid clock unchanged. Otherwise use January 1 of the build year.
 */
static void im_audio_time_init(void)
{
    struct tm tm = {0};
    int year = 0;

    im_time_service_init(NULL);
    if (im_time_clock_is_valid()) {
        return;
    }

    if (sscanf(__DATE__, "%*s %*d %d", &year) != 1) {
        year = 2026;
    }
    tm.tm_year = year - 1900;
    tm.tm_mon = 0;
    tm.tm_mday = 1;

    if (im_time_set_local_tm(&tm) != IM_OK) {
        IM_LOGW("audio time init failed\n");
    }
}

bool im_audio_app_is_busy(void)
{
    if (audio_status != AUDIO_RUN_INIT) {
        IM_LOGI("audio is busy\n");
        return true;
    }

    return false;
}

#ifndef CONFIG_APP_AI_ASSISTANT
#ifdef CONFIG_COMPONENT_ALIYUN_SDK
/** Tracks the page-owned Aliyun session: true after successful initialization; false when not owned. */
static bool g_audio_aliyun_started;
static const im_audio_kws_core_ops_t g_audio_aliyun_kws_ops = {
    .on_wakeup_response_play_end = im_aliyun_on_wakeup_ready,
    .on_audio_frame = im_aliyun_on_pcm_frame,
};
#endif

/** @brief Initialize the player and capture services for standalone Audio mode. */
static int im_audio_page_start_audio(void)
{
    im_af_player_cfg_t player_cfg;
    im_af_cap_cfg_t cap_cfg;
    int ret = im_af_player_cfg_default(&player_cfg);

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
        return ret;
    }
    im_af_cap_cfg_default(&cap_cfg);

    cap_cfg.loop_enabled = true;
    cap_cfg.audio_3a.enabled = true;
    memcpy(cap_cfg.audio_3a.ini_path, IM_AUDIO_3A_INI_PATH, sizeof(IM_AUDIO_3A_INI_PATH));

    cap_cfg.cap_output_mask = IM_AF_CAP_OUTPUT_CAP |
                              IM_AF_CAP_OUTPUT_LOOP |
                              IM_AF_CAP_OUTPUT_PROCESSED |
                              IM_AF_CAP_OUTPUT_PROCESSED_FOR_VI;
    ret = im_af_cap_init(&cap_cfg);
    if (ret != IM_AF_OK) {
        im_af_player_deinit();
        return ret;
    }
    im_audio_apply_volume();
    ret = im_af_cap_start();
    if (ret != IM_AF_OK) {
        im_af_cap_deinit();
        im_af_player_deinit();
        return ret;
    }
    return 0;
}

#endif

int im_audio_app_start(void)
{
#ifdef CONFIG_APP_AI_ASSISTANT
    int ret;
#endif

    if (audio_status != AUDIO_RUN_INIT) {
        IM_LOGI("audio already started\n");
        return -1;
    }
    im_audio_run_status_lock_init();
#ifdef CONFIG_APP_AI_ASSISTANT
    ret = im_ai_assistant_audio_acquire_for_page();
    if (ret != 0) {
        return ret;
    }
#else
    int start_ret = im_audio_page_start_audio();
    if (start_ret != 0) {
        return start_ret;
    }
#endif
    audio_status = AUDIO_RUN_RUNNING;

    im_audio_time_init();
    im_audio_record_start();
#ifndef CONFIG_APP_AI_ASSISTANT
#ifdef CONFIG_COMPONENT_ALGORITHM_KWS
    im_audio_kws_start();
#endif
#ifdef CONFIG_COMPONENT_ALIYUN_SDK
    int aliyun_ret = im_aliyun_init_with_status();
    if (aliyun_ret == ALIYUN_INIT_OK) {
        g_audio_aliyun_started = true;
        im_audio_kws_core_register_ops(&g_audio_aliyun_kws_ops, NULL);
    } else {
        IM_LOGW("audio: Aliyun unavailable, ret=%d; keeping local audio", aliyun_ret);
    }
#endif
#endif
    im_audio_background_start();
    return 0;
}

int im_audio_app_stop(void)
{
#ifdef CONFIG_APP_AI_ASSISTANT
    int ret;
#endif

    if (audio_status == AUDIO_RUN_INIT) {
        IM_LOGI("audio already stopped\n");
        return 0;
    }

#ifdef CONFIG_APP_AI_ASSISTANT
    /** Stop page-owned workers before releasing the shared audio reference.
     * A failure leaves the page open for retry. */
    if (audio_status != AUDIO_RUN_STOP) {
        ret = im_audio_background_stop();
        if (ret != 0) {
            return ret;
        }
        ret = im_audio_record_stop();
        if (ret != 0) {
            return ret;
        }
        audio_status = AUDIO_RUN_STOP;
    }
    ret = im_ai_assistant_audio_release_for_page();
    if (ret != 0) {
        return ret;
    }
#else
#ifdef CONFIG_COMPONENT_ALGORITHM_KWS
    int kws_ret = im_audio_kws_stop();
    if (kws_ret != 0) {
        return kws_ret;
    }
#endif
#ifdef CONFIG_COMPONENT_ALIYUN_SDK
    if (g_audio_aliyun_started) {
        int ret;

        im_audio_kws_core_unregister_ops(&g_audio_aliyun_kws_ops);
        ret = im_aliyun_uninit();
        if (ret != 0) {
            return ret;
        }
        g_audio_aliyun_started = false;
    }
#endif
    im_audio_background_stop();
    im_audio_record_stop();
    int cap_ret = im_af_cap_stop();
    if (cap_ret != IM_AF_OK) {
        return cap_ret;
    }
    cap_ret = im_af_cap_deinit();
    if (cap_ret != IM_AF_OK) {
        return cap_ret;
    }
    int player_ret = im_af_player_deinit();
    if (player_ret != IM_AF_OK) {
        return player_ret;
    }
#endif
    audio_status = AUDIO_RUN_INIT;

    return 0;
}
