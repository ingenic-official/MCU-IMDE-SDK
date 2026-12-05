/*
 * Copyright 2025 Alibaba Group Holding Ltd.

 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at

 *     http://www.apache.org/licenses/LICENSE-2.0

 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "c_mmi_cmd.h"

const char *c_mm_cmd_application[] = {
    C_MM_CMD_APP_OPEN_NOTIFICATION_STR,
    C_MM_CMD_APP_EXIT_NOTIFICATION_STR,
    C_MM_CMD_APP_CLEAN_NOTIFICATION_STR,
    C_MM_CMD_APP_OPEN_PHOTOS_STR,
    C_MM_CMD_APP_QUIT_PHOTOS_STR,
    C_MM_CMD_APP_OPEN_PLAYER_STR,
    C_MM_CMD_APP_QUIT_PLAYER_STR,
    C_MM_CMD_APP_OPEN_APP_CENTER_STR,
    C_MM_CMD_APP_QUIT_APP_CENTER_STR,
    C_MM_CMD_APP_OPEN_PROMPTER_STR,
    C_MM_CMD_APP_QUIT_PROMPTER_STR,
    C_MM_CMD_APP_OPEN_APP_STR,
    C_MM_CMD_APP_QUIT_APP_STR,
    C_MM_CMD_APP_OPEN_SETTING_STR,
    C_MM_CMD_APP_QUIT_SETTING_STR,
    C_MM_CMD_APP_OPEN_SYSTEM_UPDATE_STR,
    C_MM_CMD_APP_QUIT_SYSTEM_UPDATE_STR,
    C_MM_CMD_APP_OPEN_DND_MODE_STR,
    C_MM_CMD_APP_QUIT_DND_MODE_STR,
    C_MM_CMD_APP_OPEN_AUTO_BRIGHTNESS_STR,
    C_MM_CMD_APP_QUIT_AUTO_BRIGHTNESS_STR,
    C_MM_CMD_APP_OPEN_VR_CALIBRATION_STR,
    C_MM_CMD_APP_QUIT_VR_CALIBRATION_STR
};

const char *c_mm_cmd_brightness[] = {
    "set_brightness",
    "increase_brightness",
    "increase_brightness_default",
    "decrease_brightness",
    "decrease_brightness_default"
};

const char *c_mm_cmd_camera[] = {
    "take_photo",
    "quick_burst",
    "open_camera",
    "quit_camera",
    "open_photo_mode",
    "quit_photo_mode",
    "open_camera_preview",
    "quit_camera_preview",
    "video_recording",
    "open_video_mode",
    "quit_video_mode"
};

const char *c_mm_cmd_device[] = {
    "shutdown",
    "quit",
    "back",
    "confirm",
    "cancel",
    "select",
    "check_battery"
};

const char *c_mm_cmd_multimedia[] = {
    "play",
    "start_over",
    "stop",
    "resume_play",
    "next",
    "previous",
    "change"
};

const char *c_mm_cmd_music[] = {
    "play_music",
    "play_daily_playlist",
    "play_my_collection",
    "play_randomly",
    "like",
    "unlike"
};

const char *c_mm_cmd_navigate[] = {
    "navigate",
    "quit_navigate"
};

const char *c_mm_cmd_recording[] = {
    "audio_recording",
    "quit_audio_recording",
    "stop_audio_recording"
};

const char *c_mm_cmd_screen[] = {
    "screen_off",
    "screen_shot",
    "screen_recording",
    "stop_screen_recording"
};

const char *c_mm_cmd_telephone[] = {
    "call",
    "confirm",
    "cancel",
    "open_call",
    "quit_call",
    "answer_call",
    "reject_phone",
    "update_contacts"
};

const char *c_mm_cmd_volume[] = {
    "set_volume",
    "increase_volume",
    "increase_volume_default",
    "decrease_volume",
    "decrease_volume_default",
    "mute",
    "unmute"
};

const char *c_mm_cmd_visual_vqa[] = {
    C_MM_CMD_VISUAL_VQA_STR
};

const char *c_mm_cmd_visual_video_chat[] = {
    C_MM_CMD_VISUAL_VIDEO_CALL_SWITCH_STR,
    C_MM_CMD_VISUAL_VIDEO_CALL_EXIT_STR,
    C_MM_CMD_VISUAL_VIDEO_CHAT_OPEN_STR,
    C_MM_CMD_VISUAL_VIDEO_CHAT_QUIT_STR
};

const char *c_mm_cmd_visual_omni[] = {
    C_MM_CMD_VISUAL_OMNI_OPEN,
    C_MM_CMD_VISUAL_OMNI_QUIT
};

char *c_mm_get_domain_name(char *cmd)
{
    uint8_t i;
    for (i = 0; i < ARRAY_SIZE(c_mm_cmd_music); i++) {
        if (strncmp(cmd, c_mm_cmd_music[i], C_MMI_CMD_STRING_MAX_LENGTH) == 0) {
            return C_MM_DOMAIN_MUSIC_STR;
        }
    }

    for (i = 0; i < ARRAY_SIZE(c_mm_cmd_telephone); i++) {
        if (strncmp(cmd, c_mm_cmd_telephone[i], C_MMI_CMD_STRING_MAX_LENGTH) == 0) {
            return C_MM_DOMAIN_TELEPHONE_STR;
        }
    }

    for (i = 0; i < ARRAY_SIZE(c_mm_cmd_visual_vqa); i++) {
        if (strncmp(cmd, c_mm_cmd_visual_vqa[i], C_MMI_CMD_STRING_MAX_LENGTH) == 0) {
            return C_MM_DOMAIN_VISUAL_VQA_STR;
        }
    }

    for (i = 0; i < ARRAY_SIZE(c_mm_cmd_visual_video_chat); i++) {
        if (strncmp(cmd, c_mm_cmd_visual_video_chat[i], C_MMI_CMD_STRING_MAX_LENGTH) == 0) {
            return C_MM_DOMAIN_VISUAL_VIDEO_CHAT_STR;
        }
    }

    for (i = 0; i < ARRAY_SIZE(c_mm_cmd_visual_omni); i++) {
        if (strncmp(cmd, c_mm_cmd_visual_omni[i], C_MMI_CMD_STRING_MAX_LENGTH) == 0) {
            return C_MM_DOMAIN_VISUAL_OMNI;
        }
    }

    return NULL;
}

const char *c_ao_cmd_application[] = {
    "CLOSE_device_or_app",
    "RESTART_device",
    "SHUTDOWN_assistant",
    "OPEN_device",
    "LAUNCH_app",
    "OPEN_notification",
    "EXIT_notification",
    "CLEAN_notification",
    "OPEN_setting",
    "EXIT_setting"
};

const char *c_ao_cmd_bluetooth[] = {
    "SCAN_bluetooth",
    "TURN_OFF_bluetooth",
    "TURN_ON_bluetooth",
    "DEVICE_LIST_bluetooth"
};

const char *c_ao_cmd_brightness[] = {
    "DECREASE_brightness",
    "CHANGE_brightness",
    "INCREASE_brightness",
    "INCREASE_DEFAULT_brightness",
    "DECREASE_DEFAULT_brightness",
};

const char *c_ao_cmd_camera[] = {
    "SET_camera",
    "PHOTO_camera",
    "QUICK_BURST_camera",
    "VIDEO_recording",
    "STOP_VIDEO_recording",
    "SWITCH_MODE_camera"
};

const char *c_ao_cmd_device[] = {
    "BACK",
    "CONFIRM",
    "CANCEL",
    "SELECT",
    "CHECK_battery"
};

const char *c_ao_cmd_map[] = {
    "ROUTE_map"
};

const char *c_ao_cmd_message[] = {
    "SEND_message",
    "VIEW_message",
    "SENDCONTACTS_message"
};

const char *c_ao_cmd_multimedia[] = {
    "RESUME_operation_on_device",
    "PAUSE_operation_on_device",
    "NEXT_resource",
    "REPLAY_resource",
    "PREVIOUS_resource",
    "CHANGE_resource"
};

const char *c_ao_cmd_music[] = {
    "PLAY_music",
    "PLAY_DAILYLIST_music",
    "PLAY_COLLECTION_music",
    "PLAY_RANDOM_music",
    "LIKE_music"
};

const char *c_ao_cmd_read[] = {
    "READ_screen"
};

const char *c_ao_cmd_recording[] = {
    "AUDIO_recording",
    "STOP_AUDIO_recording"
};

const char *c_ao_cmd_screen[] = {
    "START_recording",
    "STOP_recording",
    "SHOT_screen",
    "OFF_screen"
};

const char *c_ao_cmd_temperature[] = {
    "DECREASE_color_temperature",
    "CHANGE_color_temperature",
    "INCREASE_color_temperature"
};

const char *c_ao_cmd_video[] = {
    "PLAY_video"
};

const char *c_ao_cmd_volume[] = {
    "PLUS_volume",
    "MINUS_volume",
    "CHANGE_volume",
    "INCREASE_DEFAULT_volume",
    "DECREASE_DEFAULT_volume",
    "MUTE_volume",
    "UNMUTE_volume"
};

// const char *c_mm_cmd_omini[] = {
// const char *c_mm_cmd_translate[] = {

