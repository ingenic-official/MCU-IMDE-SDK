#include "hal_player.h"
#include "c_utils.h"
#include <assert.h>

extern uint8_t _log_level;

__attribute__((weak)) int32_t hal_player_start(void)
{
    UTIL_LOG_E("dummy");
    //assert(0);
    return 0;
}

__attribute__((weak)) int32_t hal_player_stop(void)
{
    UTIL_LOG_E("dummy");
    //assert(0);
    return 0;

}

__attribute__((weak)) int32_t hal_player_update(c_decoder_info_t *decoder)
{
    UTIL_LOG_E("dummy");
    //assert(0);
    return 0;
}

__attribute__((weak)) uint8_t hal_player_is_work(void)
{
    UTIL_LOG_E("dummy");
    //assert(0);
    return 0;
}

__attribute__((weak)) uint8_t hal_player_check(c_decoder_format_t *format)
{
    UTIL_LOG_E("dummy");
    //assert(0);
    return 0;
}

__attribute__((weak)) int32_t hal_player_register_tts_event_cb(hal_player_tts_event_cb cb, void *user_data)
{
    (void)cb;
    (void)user_data;
    return 0;
}

