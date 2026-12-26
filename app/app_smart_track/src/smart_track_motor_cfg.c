#include <stdio.h>
#include "im_config.h"
#include "im_log.h"
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "smart_track_motor_cfg.h"
#if defined(CONFIG_APP_SMART_TRACK_PRODUCT)
#include "smart_track_model_loader.h"
#endif

/* The headless build has no filesystem: the INI is packed as the motor_cfg
 * entry of the raw Flash model image. */
#if defined(CONFIG_APP_SMART_TRACK_PRODUCT)
#define MOTOR_CFG_LOAD_FROM_FLASH 1
#else
#define MOTOR_CFG_LOAD_FROM_FS 1
#endif

static jz_smart_track_motor_config_t g_smart_track_motor_cfg;
static bool g_motor_cfg_inited;
static uint8_t g_motor_cfg_payload[MOTOR_CFG_MAX_PAYLOAD_SIZE + 1U];

static void jz_smart_track_motor_default_config(void)
{
    motor_control_config_t *control;
    motor_driver_config_t *driver;

    memset(&g_smart_track_motor_cfg, 0, sizeof(g_smart_track_motor_cfg));
    control = &g_smart_track_motor_cfg.motor_control;
    driver = &g_smart_track_motor_cfg.motor_driver;

    control->near_enter_width = 260;
    control->near_exit_width = 240;
    control->mid_near_enter_width = 130;
    control->mid_near_exit_width = 115;
    control->mid_far_enter_width = 85;
    control->mid_far_exit_width = 75;
    control->near_keep_height = 300;
    control->near_center_gain = 0.60f;
    control->near_center_diff = 60;
    control->lost_hold_frames = 30;
    control->lost_retrack = 1U;
    control->sweep_angle_deg = 65.0f;
    control->full_speed_diff = 200;
    control->slow_speed_offset = 100;
    control->speed_change_per_frame = 20;

    control->control_level_configs[CONTROL_LEVEL_NEAR] = (control_level_config_t){
        .name = "<1m",
        .speed = 85,
        .base_gain = 0.85f,
        .enter_ratio = 0.15f,
        .enter_cap = 20,
        .exit_ratio = 0.20f,
        .exit_cap = 30,
    };
    control->control_level_configs[CONTROL_LEVEL_MID_NEAR] = (control_level_config_t){
        .name = "1m~2m",
        .speed = 100,
        .base_gain = 0.80f,
        .enter_ratio = 0.15f,
        .enter_cap = 20,
        .exit_ratio = 0.30f,
        .exit_cap = 50,
    };
    control->control_level_configs[CONTROL_LEVEL_MID_FAR] = (control_level_config_t){
        .name = "2m~3m",
        .speed = 160,
        .base_gain = 0.70f,
        .enter_ratio = 0.20f,
        .enter_cap = 20,
        .exit_ratio = 0.35f,
        .exit_cap = 50,
    };
    control->control_level_configs[CONTROL_LEVEL_FAR] = (control_level_config_t){
        .name = ">3m",
        .speed = 250,
        .base_gain = 0.60f,
        .enter_ratio = 0.20f,
        .enter_cap = 20,
        .exit_ratio = 0.40f,
        .exit_cap = 50,
    };

    driver->left_direction = 1U;
    driver->right_steps_per_rev = 132000U;
    driver->left_steps_per_rev = 132800U;
    driver->slow_speed = 1000U;
    driver->speed_step = 20U;
    driver->start_duty_step = 1.0f;
    driver->start_move_duty = 12.0f;
    driver->stop_duty_step = 0.3f;
    driver->hold_duty = 1.0f;
    driver->precharge_ticks = 3U;
}

static char *jz_smart_track_motor_trim(char *text)
{
    char *end;

    while (*text != '\0' && isspace((unsigned char)*text)) {
        ++text;
    }

    end = text + strlen(text);
    while (end > text && isspace((unsigned char)end[-1])) {
        --end;
    }
    *end = '\0';
    return text;
}

static void jz_smart_track_motor_strip_comment(char *text)
{
    char *p;

    for (p = text; *p != '\0'; ++p) {
        if (*p == '#' || *p == ';') {
            *p = '\0';
            return;
        }
    }
}

static int jz_smart_track_motor_parse_int(const char *text, int *value)
{
    char *end;
    long parsed;

    if (text == NULL || value == NULL) {
        return -1;
    }

    errno = 0;
    parsed = strtol(text, &end, 0);
    if (end == text || errno == ERANGE) {
        return -1;
    }
    end = jz_smart_track_motor_trim(end);
    if (*end != '\0' || parsed < (long)INT32_MIN || parsed > (long)INT32_MAX) {
        return -1;
    }

    *value = (int)parsed;
    return 0;
}

static int jz_smart_track_motor_parse_uint32(const char *text, uint32_t *value)
{
    char *end;
    unsigned long parsed;

    if (text == NULL || value == NULL || text[0] == '-') {
        return -1;
    }

    errno = 0;
    parsed = strtoul(text, &end, 0);
    if (end == text || errno == ERANGE) {
        return -1;
    }
    end = jz_smart_track_motor_trim(end);
    if (*end != '\0' || parsed > UINT32_MAX) {
        return -1;
    }

    *value = (uint32_t)parsed;
    return 0;
}

static int jz_smart_track_motor_parse_float(const char *text, float *value)
{
    char *end;
    double parsed;

    if (text == NULL || value == NULL) {
        return -1;
    }

    errno = 0;
    parsed = strtod(text, &end);
    if (end == text || errno == ERANGE || !isfinite(parsed)) {
        return -1;
    }
    end = jz_smart_track_motor_trim(end);
    if (*end != '\0') {
        return -1;
    }

    *value = (float)parsed;
    return 0;
}

static control_level_t jz_smart_track_motor_parse_level(const char *section)
{
    if (strcmp(section, "motor_control.near") == 0) {
        return CONTROL_LEVEL_NEAR;
    }
    if (strcmp(section, "motor_control.mid_near") == 0) {
        return CONTROL_LEVEL_MID_NEAR;
    }
    if (strcmp(section, "motor_control.mid_far") == 0) {
        return CONTROL_LEVEL_MID_FAR;
    }
    if (strcmp(section, "motor_control.far") == 0) {
        return CONTROL_LEVEL_FAR;
    }
    return CONTROL_LEVEL_INVALID;
}

static int jz_smart_track_motor_apply_control_key(motor_control_config_t *control,
                                                  const char *key,
                                                  const char *value)
{
    int int_value;
    float float_value;

    if (strcmp(key, "near_enter_width") == 0) {
        if (jz_smart_track_motor_parse_int(value, &int_value) < 0) return -1;
        control->near_enter_width = int_value;
        return 0;
    }
    if (strcmp(key, "near_exit_width") == 0) {
        if (jz_smart_track_motor_parse_int(value, &int_value) < 0) return -1;
        control->near_exit_width = int_value;
        return 0;
    }
    if (strcmp(key, "mid_near_enter_width") == 0) {
        if (jz_smart_track_motor_parse_int(value, &int_value) < 0) return -1;
        control->mid_near_enter_width = int_value;
        return 0;
    }
    if (strcmp(key, "mid_near_exit_width") == 0) {
        if (jz_smart_track_motor_parse_int(value, &int_value) < 0) return -1;
        control->mid_near_exit_width = int_value;
        return 0;
    }
    if (strcmp(key, "mid_far_enter_width") == 0) {
        if (jz_smart_track_motor_parse_int(value, &int_value) < 0) return -1;
        control->mid_far_enter_width = int_value;
        return 0;
    }
    if (strcmp(key, "mid_far_exit_width") == 0) {
        if (jz_smart_track_motor_parse_int(value, &int_value) < 0) return -1;
        control->mid_far_exit_width = int_value;
        return 0;
    }
    if (strcmp(key, "near_keep_height") == 0) {
        if (jz_smart_track_motor_parse_int(value, &int_value) < 0) return -1;
        control->near_keep_height = int_value;
        return 0;
    }
    if (strcmp(key, "near_center_gain") == 0) {
        if (jz_smart_track_motor_parse_float(value, &float_value) < 0) return -1;
        control->near_center_gain = float_value;
        return 0;
    }
    if (strcmp(key, "near_center_diff") == 0) {
        if (jz_smart_track_motor_parse_int(value, &int_value) < 0) return -1;
        control->near_center_diff = int_value;
        return 0;
    }
    if (strcmp(key, "lost_hold_frames") == 0) {
        if (jz_smart_track_motor_parse_int(value, &int_value) < 0) return -1;
        control->lost_hold_frames = int_value;
        return 0;
    }
    if (strcmp(key, "lost_retrack") == 0) {
        if (jz_smart_track_motor_parse_int(value, &int_value) < 0 ||
            (int_value != 0 && int_value != 1)) return -1;
        control->lost_retrack = (uint8_t)int_value;
        return 0;
    }
    if (strcmp(key, "sweep_angle_deg") == 0) {
        if (jz_smart_track_motor_parse_float(value, &float_value) < 0) return -1;
        control->sweep_angle_deg = float_value;
        return 0;
    }
    if (strcmp(key, "full_speed_diff") == 0) {
        if (jz_smart_track_motor_parse_int(value, &int_value) < 0) return -1;
        control->full_speed_diff = int_value;
        return 0;
    }
    if (strcmp(key, "slow_speed_offset") == 0) {
        if (jz_smart_track_motor_parse_int(value, &int_value) < 0) return -1;
        control->slow_speed_offset = int_value;
        return 0;
    }
    if (strcmp(key, "speed_change_per_frame") == 0) {
        if (jz_smart_track_motor_parse_int(value, &int_value) < 0) return -1;
        control->speed_change_per_frame = int_value;
        return 0;
    }

    return -1;
}

static int jz_smart_track_motor_apply_level_key(control_level_config_t *level,
                                                const char *key,
                                                const char *value)
{
    int int_value;
    float float_value;

    if (strcmp(key, "speed") == 0) {
        if (jz_smart_track_motor_parse_int(value, &int_value) < 0) return -1;
        level->speed = int_value;
        return 0;
    }
    if (strcmp(key, "base_gain") == 0) {
        if (jz_smart_track_motor_parse_float(value, &float_value) < 0) return -1;
        level->base_gain = float_value;
        return 0;
    }
    if (strcmp(key, "enter_ratio") == 0) {
        if (jz_smart_track_motor_parse_float(value, &float_value) < 0) return -1;
        level->enter_ratio = float_value;
        return 0;
    }
    if (strcmp(key, "enter_cap") == 0) {
        if (jz_smart_track_motor_parse_int(value, &int_value) < 0) return -1;
        level->enter_cap = int_value;
        return 0;
    }
    if (strcmp(key, "exit_ratio") == 0) {
        if (jz_smart_track_motor_parse_float(value, &float_value) < 0) return -1;
        level->exit_ratio = float_value;
        return 0;
    }
    if (strcmp(key, "exit_cap") == 0) {
        if (jz_smart_track_motor_parse_int(value, &int_value) < 0) return -1;
        level->exit_cap = int_value;
        return 0;
    }

    return -1;
}

static int jz_smart_track_motor_apply_driver_key(motor_driver_config_t *driver,
                                                 const char *key,
                                                 const char *value)
{
    int int_value;
    uint32_t uint_value;
    float float_value;

    if (strcmp(key, "left_direction") == 0) {
        if (jz_smart_track_motor_parse_int(value, &int_value) < 0 ||
            (int_value != 0 && int_value != 1)) return -1;
        driver->left_direction = (uint8_t)int_value;
        return 0;
    }
    if (strcmp(key, "right_steps_per_rev") == 0) {
        if (jz_smart_track_motor_parse_uint32(value, &uint_value) < 0) return -1;
        driver->right_steps_per_rev = uint_value;
        return 0;
    }
    if (strcmp(key, "left_steps_per_rev") == 0) {
        if (jz_smart_track_motor_parse_uint32(value, &uint_value) < 0) return -1;
        driver->left_steps_per_rev = uint_value;
        return 0;
    }
    if (strcmp(key, "slow_speed") == 0) {
        if (jz_smart_track_motor_parse_uint32(value, &uint_value) < 0 ||
            uint_value > UINT16_MAX) return -1;
        driver->slow_speed = (uint16_t)uint_value;
        return 0;
    }
    if (strcmp(key, "manual_speed") == 0) {
        if (jz_smart_track_motor_parse_uint32(value, &uint_value) < 0 ||
            uint_value < MOTOR_CFG_TCU_PERIOD_MIN || uint_value > MOTOR_CFG_TCU_PERIOD_MAX) {
            return -1;
        }
        driver->manual_period_us = (uint16_t)uint_value;
        return 0;
    }
    if (strcmp(key, "speed_step") == 0) {
        if (jz_smart_track_motor_parse_uint32(value, &uint_value) < 0 ||
            uint_value > UINT16_MAX) return -1;
        driver->speed_step = (uint16_t)uint_value;
        return 0;
    }
    if (strcmp(key, "start_duty_step") == 0) {
        if (jz_smart_track_motor_parse_float(value, &float_value) < 0) return -1;
        driver->start_duty_step = float_value;
        return 0;
    }
    if (strcmp(key, "start_move_duty") == 0) {
        if (jz_smart_track_motor_parse_float(value, &float_value) < 0) return -1;
        driver->start_move_duty = float_value;
        return 0;
    }
    if (strcmp(key, "stop_duty_step") == 0) {
        if (jz_smart_track_motor_parse_float(value, &float_value) < 0) return -1;
        driver->stop_duty_step = float_value;
        return 0;
    }
    if (strcmp(key, "hold_duty") == 0) {
        if (jz_smart_track_motor_parse_float(value, &float_value) < 0) return -1;
        driver->hold_duty = float_value;
        return 0;
    }
    if (strcmp(key, "precharge_ticks") == 0) {
        if (jz_smart_track_motor_parse_uint32(value, &uint_value) < 0 ||
            uint_value > UINT8_MAX) return -1;
        driver->precharge_ticks = (uint8_t)uint_value;
        return 0;
    }

    return -1;
}

static int jz_smart_track_motor_apply_ini_key(jz_smart_track_motor_config_t *config,
                                              const char *section,
                                              const char *key,
                                              const char *value)
{
    control_level_t level_id;

    if (strcmp(section, "motor_control") == 0) {
        return jz_smart_track_motor_apply_control_key(&config->motor_control, key, value);
    }

    level_id = jz_smart_track_motor_parse_level(section);
    if (level_id != CONTROL_LEVEL_INVALID) {
        return jz_smart_track_motor_apply_level_key(
            &config->motor_control.control_level_configs[level_id], key, value);
    }

    if (strcmp(section, "motor_driver") == 0) {
        return jz_smart_track_motor_apply_driver_key(&config->motor_driver, key, value);
    }

    return -1;
}

static int jz_smart_track_motor_config_parse_ini(jz_smart_track_motor_config_t *config,
                                                 char *payload,
                                                 uint32_t payload_size)
{
    char *line = payload;
    char *next;
    char *separator;
    char *section = NULL;
    char *key;
    char *value;

    if (config == NULL || payload == NULL || payload_size == 0U) {
        return -1;
    }

    payload[payload_size] = '\0';
    while (*line != '\0') {
        next = strchr(line, '\n');
        if (next != NULL) {
            *next = '\0';
            ++next;
        }

        jz_smart_track_motor_strip_comment(line);
        line = jz_smart_track_motor_trim(line);
        if (*line != '\0') {
            if (line[0] == '[') {
                size_t length = strlen(line);
                if (length < 3U || line[length - 1U] != ']') {
                    section = NULL;
                } else {
                    line[length - 1U] = '\0';
                    section = jz_smart_track_motor_trim(line + 1);
                    if (strcmp(section, "motor_control") != 0 &&
                        strcmp(section, "motor_driver") != 0 &&
                        jz_smart_track_motor_parse_level(section) == CONTROL_LEVEL_INVALID) {
                        section = NULL;
                    }
                }
            } else {
                separator = strchr(line, '=');
                if (separator != NULL && section != NULL) {
                    *separator = '\0';
                    key = jz_smart_track_motor_trim(line);
                    value = jz_smart_track_motor_trim(separator + 1);
                    if (*key != '\0' && *value != '\0') {
                        /* Defaults remain in effect for unknown or invalid items. */
                        (void)jz_smart_track_motor_apply_ini_key(config, section, key, value);
                    }
                }
            }
        }

        if (next == NULL) {
            break;
        }
        line = next;
    }

    return 0;
}

static int jz_smart_track_motor_control_level_config_valid(const control_level_config_t *level_config)
{
    if (level_config == NULL || level_config->name == NULL || level_config->speed <= 0 ||
        level_config->base_gain < 0.0f || level_config->enter_ratio < 0.0f ||
        level_config->exit_ratio < 0.0f || level_config->enter_cap < 0 || level_config->exit_cap < 0) {
        IM_LOGE("motor control level config invalid\n");
        return -1;
    }

    return 0;
}

static int jz_smart_track_motor_config_valid(const jz_smart_track_motor_config_t *config)
{
    const motor_control_config_t *control;
    const motor_driver_config_t *driver;
    int i;

    if (config == NULL) {
        return -1;
    }

    control = &config->motor_control;
    driver = &config->motor_driver;

    if (control->sweep_angle_deg <= 0.0f ||
        control->near_enter_width < control->mid_near_enter_width ||
        control->mid_near_enter_width < control->mid_far_enter_width ||
        control->mid_far_enter_width <= 0 ||
        control->near_exit_width < control->mid_near_exit_width ||
        control->mid_near_exit_width < control->mid_far_exit_width ||
        control->mid_far_exit_width <= 0 ||
        control->near_enter_width < control->near_exit_width ||
        control->mid_near_enter_width < control->mid_near_exit_width ||
        control->mid_far_enter_width < control->mid_far_exit_width ||
        control->near_center_gain < 0.0f ||
        control->near_center_diff < 0 ||
        control->lost_hold_frames < 0 ||
        control->lost_retrack > 1U ||
        control->full_speed_diff <= 0 ||
        control->slow_speed_offset < 0 ||
        control->speed_change_per_frame <= 0 ||
        driver->left_direction > 1U ||
        driver->right_steps_per_rev == 0 ||
        driver->left_steps_per_rev == 0 ||
        driver->slow_speed < MOTOR_CFG_TCU_PERIOD_MIN ||
        driver->speed_step == 0 ||
        !isfinite(driver->start_duty_step) ||
        !isfinite(driver->start_move_duty) ||
        !isfinite(driver->stop_duty_step) ||
        !isfinite(driver->hold_duty) ||
        driver->start_duty_step < (100.0f / MOTOR_CFG_DUTY_SCALE_MAX) ||
        driver->start_duty_step > 100.0f ||
        driver->start_move_duty < 0.0f || driver->start_move_duty > 100.0f ||
        driver->stop_duty_step < (100.0f / MOTOR_CFG_DUTY_SCALE_MAX) ||
        driver->stop_duty_step > 100.0f ||
        driver->hold_duty < 0.0f || driver->hold_duty > 100.0f) {
        IM_LOGE("motor config invalid\n");
        return -1;
    }

    for (i = CONTROL_LEVEL_NEAR; i < CONTROL_LEVEL_MAX; ++i) {
        if (jz_smart_track_motor_control_level_config_valid(&control->control_level_configs[i]) < 0) {
            return -1;
        }
    }

    return 0;
}

#if defined(MOTOR_CFG_LOAD_FROM_FLASH)
static int jz_smart_track_motor_config_load_flash(void)
{
    smart_track_model_buf_t model = {0};
    uint32_t length;
    int ret;
    error_code_t err;

    err = smart_track_model_flash_init();
    if (err != IM_OK) {
        IM_LOGE("motor config flash init failed ret=%d\n", (int)err);
        return -1;
    }

    err = smart_track_model_load(SMART_TRACK_MODEL_NAME_MOTOR_CFG, &model);
    if (err != IM_OK) {
        IM_LOGE("motor config entry load failed ret=%d\n", (int)err);
        return -1;
    }

    length = model.size;
    if (length == 0U || length > MOTOR_CFG_MAX_PAYLOAD_SIZE ||
        memchr(model.data, '\0', length) != NULL) {
        IM_LOGE("motor config entry invalid, size=%lu\n",
                (unsigned long)length);
        smart_track_model_unload(&model);
        return -1;
    }

    memcpy(g_motor_cfg_payload, model.data, length);
    g_motor_cfg_payload[length] = '\0';
    smart_track_model_unload(&model);

    ret = jz_smart_track_motor_config_parse_ini(&g_smart_track_motor_cfg,
                                                (char *)g_motor_cfg_payload,
                                                length);
    return ret;
}
#else
static int jz_smart_track_motor_config_load_file(void)
{
    FILE *file;
    size_t length;

    file = fopen(MOTOR_CFG_INI_PATH, "rb");
    if (file == NULL) {
        return -1;
    }

    length = fread(g_motor_cfg_payload, 1U, MOTOR_CFG_MAX_PAYLOAD_SIZE, file);
    fclose(file);

    if (length == 0U ||
        memchr(g_motor_cfg_payload, '\0', length) != NULL) {
        IM_LOGE("motor config file invalid\n");
        return -1;
    }

    return jz_smart_track_motor_config_parse_ini(&g_smart_track_motor_cfg,
                                                 (char *)g_motor_cfg_payload,
                                                 (uint32_t)length);
}
#endif

int jz_smart_track_motor_config_init(void)
{
    motor_driver_config_t *driver = &g_smart_track_motor_cfg.motor_driver;
    int ret;

    if (g_motor_cfg_inited) {
        return 0;
    }

    jz_smart_track_motor_default_config();
#if defined(MOTOR_CFG_LOAD_FROM_FLASH)
    ret = jz_smart_track_motor_config_load_flash();
    if (ret < 0 || jz_smart_track_motor_config_valid(&g_smart_track_motor_cfg) < 0) {
        IM_LOGI("motor config flash entry unavailable or invalid, use default config\n");
        jz_smart_track_motor_default_config();
    } else {
        IM_LOGI("motor config loaded from flash entry %s\n",
                SMART_TRACK_MODEL_NAME_MOTOR_CFG);
    }
#elif MOTOR_CFG_LOAD_FROM_FS
    ret = jz_smart_track_motor_config_load_file();
    if (ret < 0 || jz_smart_track_motor_config_valid(&g_smart_track_motor_cfg) < 0) {
        IM_LOGI("motor config file unavailable or invalid, use default config\n");
        jz_smart_track_motor_default_config();
    } else {
        IM_LOGI("motor config loaded from %s\n", MOTOR_CFG_INI_PATH);
    }
#else
    (void)ret;
#endif
    if (jz_smart_track_motor_config_valid(&g_smart_track_motor_cfg) < 0) {
        return -1;
    }

    if (driver->manual_period_us == 0U) {
        driver->manual_period_us = driver->slow_speed;
    }
    g_motor_cfg_inited = true;
    return 0;
}

int jz_smart_track_motor_config_restore_default(void)
{
#if defined(MOTOR_CFG_LOAD_FROM_FLASH)
    /* The Flash entry is part of the programmable model image; restoring the
     * defaults means rebuilding that image with tools/pack_smart_track_bin.py. */
    IM_LOGE("motor config is stored in the Flash image and cannot be removed "
            "at run time\n");
    return -1;
#else
    /* Restoring means dropping the customer file: the next init falls back to
     * the compiled-in defaults. */
    return (remove(MOTOR_CFG_INI_PATH) == 0) ? 0 : -1;
#endif
}

const jz_smart_track_motor_config_t *jz_smart_track_motor_config_get(void)
{
    if (!g_motor_cfg_inited && jz_smart_track_motor_config_init() < 0) {
        IM_LOGE("motor config not init\n");
        return NULL;
    }

    return &g_smart_track_motor_cfg;
}
