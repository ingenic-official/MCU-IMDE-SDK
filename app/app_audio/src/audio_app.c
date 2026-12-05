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
#ifdef CONFIG_COMPONENT_ALIYUN_SDK
#include "aliyun.h"
#endif
#include "im_log.h"

#define IM_AUDIO_3A_INI_PATH "/fs/audio/config/voxa.ini"

static volatile audio_run_status_t audio_status = AUDIO_RUN_INIT;

/**
 * @brief Seed the SDK software clock for record file naming.
 *
 * The old software RTC started at the beginning of the compile year.
 * components/time stays invalid until it is set by NTP or the application,
 * so apply the same compile-year default when the clock is still invalid.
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

int im_audio_app_start(void)
{
    im_af_player_cfg_t player_cfg;
    im_af_cap_cfg_t cap_cfg;

    if (audio_status != AUDIO_RUN_INIT) {
        IM_LOGI("audio already started\n");
        return -1;
    }
    audio_status = AUDIO_RUN_RUNNING;

    im_audio_run_status_lock_init();

    im_af_player_cfg_default(&player_cfg);

    
    player_cfg.stream_buffer_ms          = 2000u;  /* Default: 2000 ms. */
    player_cfg.stream_start_threshold_ms = 40u;  /* Default: 40 ms. */

    player_cfg.use_aic_path = true;
    player_cfg.enable_fmt_conv = true;
    player_cfg.enable_decoder = true;
    im_af_player_init(&player_cfg);
    im_af_cap_cfg_default(&cap_cfg);

    cap_cfg.loop_enabled = true;
    cap_cfg.audio_3a.enabled = true;
    memcpy(cap_cfg.audio_3a.ini_path, IM_AUDIO_3A_INI_PATH, sizeof(IM_AUDIO_3A_INI_PATH));   /* 3A configuration path. */

    cap_cfg.cap_output_mask = IM_AF_CAP_OUTPUT_CAP |
                              IM_AF_CAP_OUTPUT_LOOP |
                              IM_AF_CAP_OUTPUT_PROCESSED |
                              IM_AF_CAP_OUTPUT_PROCESSED_FOR_VI;
    im_af_cap_init(&cap_cfg);
    im_audio_apply_volume();
    im_af_cap_start();

    im_audio_time_init();
    im_audio_record_start();
#ifdef CONFIG_COMPONENT_ALGORITHM_KWS
    im_audio_kws_start();
#endif
    im_audio_background_start();
#ifdef CONFIG_COMPONENT_ALIYUN_SDK
    im_aliyun_init();
#endif

    return 0;
}

int im_audio_app_stop(void)
{
    if (audio_status == AUDIO_RUN_INIT) {
        IM_LOGI("audio already stopped\n");
        return 0;
    }

#ifdef CONFIG_COMPONENT_ALIYUN_SDK
    im_aliyun_uninit();
#endif
#ifdef CONFIG_COMPONENT_ALGORITHM_KWS
    im_audio_kws_stop();
#endif
    im_audio_background_stop();
    im_audio_record_stop();

    im_af_cap_stop();
    im_af_cap_deinit();
    im_af_player_deinit();

    audio_status = AUDIO_RUN_INIT;

    return 0;
}
