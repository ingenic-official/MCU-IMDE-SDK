#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "im_face_cfg.h"
#include "im_config.h"
#include "im_log.h"
#include "json_utils.h"
#include "board_led.h"
#include "face_ae.h"
#include "face_ir_ae.h"

// Face application config file path (recognition parameters and capture config share one JSON)
#define FACE_REC_PARAM_JSON_PATH "/fs/video/config/face_rec_param.json"

// Global face recognition parameter struct instance
static im_face_rec_param face_rec_param = {0};
static im_face_rec_param face_rec_factory_param = {0};
static im_face_rec_alg_param g_face_rec_alg_param = {0};

// Parameter load status flag (0 = not loaded, 1 = loaded)
static int g_face_rec_param_loaded = 0;

/* Face capture config cache and load status. */
static im_face_jpeginfo_config_t g_face_jpeginfo_cfg;
static int g_face_jpeginfo_cfg_loaded;

static int im_face_rec_clamp_ae_target(int value)
{
    if (value < IM_FACE_AE_TARGET_BRIGHTNESS_MIN) {
        return IM_FACE_AE_TARGET_BRIGHTNESS_MIN;
    }
    if (value > IM_FACE_AE_TARGET_BRIGHTNESS_MAX) {
        return IM_FACE_AE_TARGET_BRIGHTNESS_MAX;
    }

    return value;
}

/* Display source validity check */
static int im_face_rec_normalize_display_source(int source)
{
    if (source == IM_FACE_DISPLAY_SOURCE_IR || source == IM_FACE_DISPLAY_SOURCE_RGB) {
        return source;
    }

    return IM_FACE_DISPLAY_SOURCE_DEFAULT;
}

/* Liveness mode validity check: an out-of-range value comes from a hand-edited JSON file
 * or a stale UI control, and falls back to the factory mode. */
static im_face_liveness_mode_t im_face_rec_normalize_liveness_mode(im_face_liveness_mode_t mode)
{
    switch (mode) {
    case IM_FACE_LIVENESS_MODE_OFF:
    case IM_FACE_LIVENESS_MODE_IR:
    case IM_FACE_LIVENESS_MODE_RGB:
        return mode;
    default:
        return IM_FACE_LIVENESS_MODE_IR;
    }
}

static void im_face_json_set_number(cJSON *root, const char *name, int value)
{
    cJSON *item;

    if (root == NULL || name == NULL) {
        return;
    }

    item = cJSON_GetObjectItem(root, name);
    if (item != NULL && cJSON_IsNumber(item)) {
        cJSON_SetNumberValue(item, value);
    } else if (item == NULL) {
        cJSON_AddNumberToObject(root, name, value);
    }
}

/* Normalize params at the config layer to keep out-of-range values from UI or stored JSON. */
static void im_face_rec_normalize_param(im_face_rec_param *param)
{
    if (param == NULL) {
        return;
    }

    param->fill_light = param->fill_light != 0 ? 100 : 0;
    param->ir_fill_light = param->ir_fill_light != 0 ? 100 : 0;
    param->ir_ae_enabled = param->ir_ae_enabled ? 1 : 0;
    param->ir_target_brightness_normal = im_face_rec_clamp_ae_target(param->ir_target_brightness_normal);
    param->ir_target_brightness_low_light = im_face_rec_clamp_ae_target(param->ir_target_brightness_low_light);
    param->ir_target_brightness_high_light = im_face_rec_clamp_ae_target(param->ir_target_brightness_high_light);
    param->rgb_ae_enabled = param->rgb_ae_enabled ? 1 : 0;
    param->rgb_target_brightness_normal = im_face_rec_clamp_ae_target(param->rgb_target_brightness_normal);
    param->rgb_target_brightness_low_light = im_face_rec_clamp_ae_target(param->rgb_target_brightness_low_light);
    param->rgb_target_brightness_high_light = im_face_rec_clamp_ae_target(param->rgb_target_brightness_high_light);
    param->display_source = im_face_rec_normalize_display_source(param->display_source);
    param->liveness_mode = im_face_rec_normalize_liveness_mode(param->liveness_mode);
}

int im_face_rec_factory_config(void)
{
    face_rec_factory_param.fill_light = 0;
    face_rec_factory_param.ir_fill_light = 100;
    face_rec_factory_param.det_conf = 45;
    face_rec_factory_param.compare_th = 63;
    face_rec_factory_param.ir_alive_th = 50;
    face_rec_factory_param.rgb_alive_th = 50;
    face_rec_factory_param.yaw = 20.0f;
    face_rec_factory_param.pitch = 20.0f;
    face_rec_factory_param.roll = 20.0f;
    face_rec_factory_param.blur_score = 0.1f;
    face_rec_factory_param.ir_ae_enabled = IM_FACE_IR_AE_DEFAULT_ENABLED;
    face_rec_factory_param.ir_target_brightness_normal = IM_FACE_IR_AE_DEFAULT_TARGET_NORMAL;
    face_rec_factory_param.ir_target_brightness_low_light = IM_FACE_IR_AE_DEFAULT_TARGET_LOW_LIGHT;
    face_rec_factory_param.ir_target_brightness_high_light = IM_FACE_IR_AE_DEFAULT_TARGET_HIGH_LIGHT;
    face_rec_factory_param.rgb_ae_enabled = IM_FACE_RGB_AE_DEFAULT_ENABLED;
    face_rec_factory_param.rgb_target_brightness_normal = IM_FACE_RGB_AE_DEFAULT_TARGET_NORMAL;
    face_rec_factory_param.rgb_target_brightness_low_light = IM_FACE_RGB_AE_DEFAULT_TARGET_LOW_LIGHT;
    face_rec_factory_param.rgb_target_brightness_high_light = IM_FACE_RGB_AE_DEFAULT_TARGET_HIGH_LIGHT;
    face_rec_factory_param.rec_sound_enabled = 1;
    face_rec_factory_param.display_source = IM_FACE_DISPLAY_SOURCE_DEFAULT;
    face_rec_factory_param.liveness_mode = IM_FACE_LIVENESS_MODE_IR;

    return 0;
}

im_face_rec_param *im_get_face_rec_factory_config(void)
{
    return &face_rec_factory_param;
}

/**
 * Map a 0-100 value back to the 0-1 face detection threshold det_conf
 * Mapping rule: 75 → 0.3, strictly inverse of the forward mapping
 * @param mapped_value mapped value in the 0-100 range
 * @return the corresponding det_conf (0-1 range)
 */
float map_det_conf_to_alg_value(int mapped_value)
{
    // Boundary handling: values below 0 are treated as 0
    if (mapped_value < 0) {
        return 0.0f;
    }
    // Boundary handling: values above 100 are treated as 1
    if (mapped_value > 100) {
        return 1.0f;
    }

    float det_conf;
    if (mapped_value <= 75) {
        // 0~75 maps back to 0~0.3 (first inverse segment)
        det_conf = (float)mapped_value / 250.0f;
    } else {
        // 75~100 maps back to 0.3~1 (second inverse segment)
        det_conf = 0.3f + ((float)(mapped_value - 75) * 0.7f) / 25.0f;
    }

    // Clamp the result to 0-1 (guards against rounding error)
    return (det_conf < 0.0f) ? 0.0f : (det_conf > 1.0f) ? 1.0f : det_conf;
}

/**
 * Inverse conversion: map a value (-100 to 100) back to compare_th (0-2)
 * Key points: 100→0, 60→1.2, 0→2
 * @param mapped_value mapped value (-100 to 100)
 * @return the corresponding compare_th (0-2)
 */
float map_compare_th_to_alg_value(int mapped_value)
{
    // Boundary handling: values above 100 clamp to 100 (mapped back to 0)
    if (mapped_value > 100) {
        return 0.0f;
    }
    // Boundary handling: values below 0 clamp to 0 (mapped back to 2)
    if (mapped_value < 0) {
        return 2.0f;
    }

    float compare_th;
    if (mapped_value >= 60) {
        // First inverse segment: 100~60 → 0~1.2
        compare_th = 3.0f * (100.0f - (float)mapped_value) / 100.0f;
    } else {
        // Second inverse segment: 60~0 → 1.2~2
        compare_th = 1.2f + (60.0f - (float)mapped_value) / 75.0f;
    }

    // Clamp the result to the valid range (guards against rounding error)
    if (compare_th < 0.0f)
        return 0.0f;
    if (compare_th > 2.0f)
        return 2.0f;
    return compare_th;
}

int im_face_rec_param_to_alg_param(im_face_rec_param cfg)
{
    g_face_rec_alg_param.det_conf = (float)cfg.det_conf / 100.0f;
    g_face_rec_alg_param.compare_th = map_compare_th_to_alg_value(cfg.compare_th);
    g_face_rec_alg_param.ir_alive_th = (float)cfg.ir_alive_th / 100;
    g_face_rec_alg_param.rgb_alive_th = (float)cfg.rgb_alive_th / 100;

    IM_LOGI("fill_light:%d, ir_fill_light:%d, det_conf:%f %d, compare_th:%f %d ir_alive_th:%f %d rgb_alive_th:%f %d \n", cfg.fill_light, cfg.ir_fill_light,
                g_face_rec_alg_param.det_conf, cfg.det_conf, g_face_rec_alg_param.compare_th, cfg.compare_th,
                g_face_rec_alg_param.ir_alive_th, cfg.ir_alive_th,
                g_face_rec_alg_param.rgb_alive_th, cfg.rgb_alive_th);
    return 0;
}

im_face_rec_param *im_get_face_rec_config(void)
{
    return &face_rec_param;
}

im_face_rec_alg_param *im_get_face_rec_alg_config(void)
{
    return &g_face_rec_alg_param;
}

int im_save_face_rec_param(im_face_rec_param *param)
{
    cJSON *fill_light = NULL;
    cJSON *ir_fill_light = NULL;
    cJSON *det_conf = NULL;
    cJSON *compare_th = NULL;
    cJSON *rec_sound_enabled = NULL;
    cJSON *root;
    int ret;
    int rgb_ae_ret;
    int ir_ae_ret;

    // Parameter validation
    if (param == NULL) {
        IM_LOGE("param invalid\n");
        return -1;
    }
    im_face_rec_normalize_param(param);

    // Load the config file
    root = json_load(FACE_REC_PARAM_JSON_PATH);
    if (!root) {
        IM_LOGE("JSON data is NULL\n");
        return -1;
    }

    // Handle the fill light brightness
    if (cJSON_HasObjectItem(root, "fill_light")) {
        fill_light = cJSON_GetObjectItem(root, "fill_light");
        if (fill_light != NULL && cJSON_IsNumber(fill_light)) {
            if (fill_light->valueint != param->fill_light) {
                cJSON_SetNumberValue(fill_light, param->fill_light);
                face_rec_param.fill_light = param->fill_light;
            }
        }
    } else {
        cJSON_AddNumberToObject(root, "fill_light", param->fill_light);
        face_rec_param.fill_light = param->fill_light;
    }

    // Handle the IR fill light brightness
    if (cJSON_HasObjectItem(root, "ir_fill_light")) {
        ir_fill_light = cJSON_GetObjectItem(root, "ir_fill_light");
        if (ir_fill_light != NULL && cJSON_IsNumber(ir_fill_light)) {
            if (ir_fill_light->valueint != param->ir_fill_light) {
                cJSON_SetNumberValue(ir_fill_light, param->ir_fill_light);
                face_rec_param.ir_fill_light = param->ir_fill_light;
            }
        }
    } else {
        cJSON_AddNumberToObject(root, "ir_fill_light", param->ir_fill_light);
        face_rec_param.ir_fill_light = param->ir_fill_light;
    }

    // Handle the detection confidence parameter
    if (cJSON_HasObjectItem(root, "det_conf")) {
        det_conf = cJSON_GetObjectItem(root, "det_conf");
        if (det_conf != NULL && cJSON_IsNumber(det_conf)) {
            if (det_conf->valueint != param->det_conf) {
                cJSON_SetNumberValue(det_conf, param->det_conf);
                face_rec_param.det_conf = param->det_conf;
            }
        }
    } else {
        cJSON_AddNumberToObject(root, "det_conf", param->det_conf);
        face_rec_param.det_conf = param->det_conf;
    }

    // Handle the face comparison threshold parameter
    if (cJSON_HasObjectItem(root, "compare_th")) {
        compare_th = cJSON_GetObjectItem(root, "compare_th");
        if (compare_th != NULL && cJSON_IsNumber(compare_th)) {
            if (compare_th->valueint != param->compare_th) {
                cJSON_SetNumberValue(compare_th, param->compare_th);
                face_rec_param.compare_th = param->compare_th;
            }
        }
    } else {
        cJSON_AddNumberToObject(root, "compare_th", param->compare_th);
        face_rec_param.compare_th = param->compare_th;
    }

    // Handle the IR/RGB liveness thresholds (persisted separately)
    im_face_json_set_number(root, "ir_alive_th", param->ir_alive_th);
    face_rec_param.ir_alive_th = param->ir_alive_th;
    im_face_json_set_number(root, "rgb_alive_th", param->rgb_alive_th);
    face_rec_param.rgb_alive_th = param->rgb_alive_th;

    /* The AE switches belong to this file: they are the application's own state and decide
     * whether AE runs at all. The three scene targets of both instances stay in the instance
     * INIs, which the AE save path persists through im_ae_set_sample_param(). */
    im_face_json_set_number(root, "ir_ae_enabled", param->ir_ae_enabled);
    face_rec_param.ir_ae_enabled = param->ir_ae_enabled;
    face_rec_param.ir_target_brightness_normal = param->ir_target_brightness_normal;
    face_rec_param.ir_target_brightness_low_light = param->ir_target_brightness_low_light;
    face_rec_param.ir_target_brightness_high_light = param->ir_target_brightness_high_light;
    im_face_json_set_number(root, "rgb_ae_enabled", param->rgb_ae_enabled);
    face_rec_param.rgb_ae_enabled = param->rgb_ae_enabled;
    face_rec_param.rgb_target_brightness_normal = param->rgb_target_brightness_normal;
    face_rec_param.rgb_target_brightness_low_light = param->rgb_target_brightness_low_light;
    face_rec_param.rgb_target_brightness_high_light = param->rgb_target_brightness_high_light;

    // Handle the recognition sound switch
    if (cJSON_HasObjectItem(root, "rec_sound_enabled")) {
        rec_sound_enabled = cJSON_GetObjectItem(root, "rec_sound_enabled");
        if (rec_sound_enabled != NULL && cJSON_IsNumber(rec_sound_enabled)) {
            if (rec_sound_enabled->valueint != param->rec_sound_enabled) {
                cJSON_SetNumberValue(rec_sound_enabled, param->rec_sound_enabled);
                face_rec_param.rec_sound_enabled = param->rec_sound_enabled;
            }
        }
    } else {
        cJSON_AddNumberToObject(root, "rec_sound_enabled", param->rec_sound_enabled);
        face_rec_param.rec_sound_enabled = param->rec_sound_enabled;
    }

    // Handle the LCD display source
    im_face_json_set_number(root, "display_source", param->display_source);
    face_rec_param.display_source = param->display_source;

    /* The JSON layer stores integers, so the enum is written through as its numeric value. */
    im_face_json_set_number(root, "liveness_mode", (int)param->liveness_mode);
    face_rec_param.liveness_mode = param->liveness_mode;

    // Save the config and release resources
    ret = json_save(FACE_REC_PARAM_JSON_PATH, root);
    json_release(root);
    if (ret != 0) {
        IM_LOGE("face config save failed: %d\n", ret);
        return ret;
    }

    im_face_rec_param_to_alg_param(face_rec_param);
    rgb_ae_ret = im_face_ae_set_param(&face_rec_param);
    ir_ae_ret = im_face_ir_ae_on_param_changed();
    if (rgb_ae_ret != 0 || ir_ae_ret != 0) {
        IM_LOGE("AE params not persisted: rgb=%d ir=%d\n",
                     rgb_ae_ret, ir_ae_ret);
        return -1;
    }

    IM_LOGI("det_conf:%d, compare_th:%f %d ir_alive_th:%f %d rgb_alive_th:%f %d \n",
                 param->det_conf,
                 map_compare_th_to_alg_value(param->compare_th), param->compare_th, (float)param->ir_alive_th / 100,
                 param->ir_alive_th, (float)param->rgb_alive_th / 100, param->rgb_alive_th);

    return 0;
}

static int load_face_rec_param(void)
{
    cJSON *fill_light = NULL;
    cJSON *ir_fill_light = NULL;
    cJSON *det_conf = NULL;
    cJSON *compare_th = NULL;
    cJSON *ir_alive_th = NULL;
    cJSON *rgb_alive_th = NULL;
    cJSON *rec_sound_enabled = NULL;
    cJSON *display_source = NULL;
    cJSON *liveness_mode = NULL;
    cJSON *ir_ae_enabled = NULL;
    cJSON *rgb_ae_enabled = NULL;
    cJSON *root;

    // Load the config file
    root = json_load(FACE_REC_PARAM_JSON_PATH);
    if (!root) {
        IM_LOGE("JSON data is NULL\n");
        return -1;
    }

    // Read the fill light brightness
    if (cJSON_HasObjectItem(root, "fill_light")) {
        fill_light = cJSON_GetObjectItem(root, "fill_light");
        if (fill_light != NULL && cJSON_IsNumber(fill_light)) {
            face_rec_param.fill_light = fill_light->valueint;
        }
    }

    // Read the IR fill light brightness
    if (cJSON_HasObjectItem(root, "ir_fill_light")) {
        ir_fill_light = cJSON_GetObjectItem(root, "ir_fill_light");
        if (ir_fill_light != NULL && cJSON_IsNumber(ir_fill_light)) {
            face_rec_param.ir_fill_light = ir_fill_light->valueint;
        }
    }

    // Read the detection confidence
    if (cJSON_HasObjectItem(root, "det_conf")) {
        det_conf = cJSON_GetObjectItem(root, "det_conf");
        if (det_conf != NULL && cJSON_IsNumber(det_conf)) {
            face_rec_param.det_conf = det_conf->valueint;
        }
    }

    // Read the face comparison threshold
    if (cJSON_HasObjectItem(root, "compare_th")) {
        compare_th = cJSON_GetObjectItem(root, "compare_th");
        if (compare_th != NULL && cJSON_IsNumber(compare_th)) {
            face_rec_param.compare_th = compare_th->valueint;
        }
    }

    // Read the IR liveness threshold
    if (cJSON_HasObjectItem(root, "ir_alive_th")) {
        ir_alive_th = cJSON_GetObjectItem(root, "ir_alive_th");
        if (ir_alive_th != NULL && cJSON_IsNumber(ir_alive_th)) {
            face_rec_param.ir_alive_th = ir_alive_th->valueint;
        }
    }

    // Read the RGB liveness threshold
    if (cJSON_HasObjectItem(root, "rgb_alive_th")) {
        rgb_alive_th = cJSON_GetObjectItem(root, "rgb_alive_th");
        if (rgb_alive_th != NULL && cJSON_IsNumber(rgb_alive_th)) {
            face_rec_param.rgb_alive_th = rgb_alive_th->valueint;
        }
    }

    /* The AE switches live in this file, so they are read here; the three scene targets of
     * both instances stay in the instance INIs and the setting page pulls them from the AE
     * instances when it is created. A file without these keys keeps the factory switches. */
    if (cJSON_HasObjectItem(root, "ir_ae_enabled")) {
        ir_ae_enabled = cJSON_GetObjectItem(root, "ir_ae_enabled");
        if (ir_ae_enabled != NULL && cJSON_IsNumber(ir_ae_enabled)) {
            face_rec_param.ir_ae_enabled = ir_ae_enabled->valueint;
        }
    }

    if (cJSON_HasObjectItem(root, "rgb_ae_enabled")) {
        rgb_ae_enabled = cJSON_GetObjectItem(root, "rgb_ae_enabled");
        if (rgb_ae_enabled != NULL && cJSON_IsNumber(rgb_ae_enabled)) {
            face_rec_param.rgb_ae_enabled = rgb_ae_enabled->valueint;
        }
    }

    // Read the recognition sound switch
    if (cJSON_HasObjectItem(root, "rec_sound_enabled")) {
        rec_sound_enabled = cJSON_GetObjectItem(root, "rec_sound_enabled");
        if (rec_sound_enabled != NULL && cJSON_IsNumber(rec_sound_enabled)) {
            face_rec_param.rec_sound_enabled = rec_sound_enabled->valueint;
        }
    }

    // Read the LCD display source
    if (cJSON_HasObjectItem(root, "display_source")) {
        display_source = cJSON_GetObjectItem(root, "display_source");
        if (display_source != NULL && cJSON_IsNumber(display_source)) {
            face_rec_param.display_source = display_source->valueint;
        }
    }

    /* An out-of-range stored value is rejected by im_face_rec_normalize_param() below. */
    if (cJSON_HasObjectItem(root, "liveness_mode")) {
        liveness_mode = cJSON_GetObjectItem(root, "liveness_mode");
        if (liveness_mode != NULL && cJSON_IsNumber(liveness_mode)) {
            face_rec_param.liveness_mode = (im_face_liveness_mode_t)liveness_mode->valueint;
        }
    }

    im_face_rec_normalize_param(&face_rec_param);

    // Release resources
    json_release(root);

    return 0;
}

im_face_rec_param *im_get_face_rec_param(void)
{
    // Load the config on first call
    if (!g_face_rec_param_loaded) {
        im_face_rec_factory_config();
        memcpy(&face_rec_param, &face_rec_factory_param, sizeof(im_face_rec_param));
        if (load_face_rec_param() == 0) {
            IM_LOGI("first load face recognition parameters\n");
            g_face_rec_param_loaded = 1;
        }
    }

    return &face_rec_param;
}

int im_face_rec_param_init(void)
{
    im_face_rec_param *param = im_get_face_rec_param();
    im_face_rec_param_to_alg_param(*param);
    board_led_set(BOARD_LED_WHITE, param->fill_light != 0);
#ifdef CONFIG_SOC_SERIES_G32S10
    usleep(50);
    /* Only the IR mode opens the IR camera and its fill light; off and RGB modes keep it dark. */
    if (param->liveness_mode == IM_FACE_LIVENESS_MODE_IR) {
        board_led_set(BOARD_LED_IR, param->ir_fill_light != 0);
    } else {
        board_led_set(BOARD_LED_IR, false);
    }
#endif

    return 0;
}

void im_set_rec_sound_enabled(int enabled)
{
    face_rec_param.rec_sound_enabled = enabled ? 1 : 0;
    IM_LOGI("Recognition sound %s\n", face_rec_param.rec_sound_enabled ? "enabled" : "disabled");
}

/* ===== Face capture config persistence ===== */

static void im_face_jpeginfo_cfg_default(im_face_jpeginfo_config_t *config)
{
    if (!config) {
        return;
    }

    memset(config, 0, sizeof(*config));
    config->save_path = IM_FACE_JPEGINFO_SAVE_PATH_SD;
    config->pic_type = IM_FACE_JPEGINFO_PIC_TYPE_JPEG;
    config->pic_count = IM_FACE_JPEGINFO_PIC_COUNT_DEFAULT;
}

static int im_face_jpeginfo_cfg_valid_save_path(uint8_t save_path)
{
    return (save_path == IM_FACE_JPEGINFO_SAVE_PATH_FLASH ||
            save_path == IM_FACE_JPEGINFO_SAVE_PATH_SD);
}

static int im_face_jpeginfo_cfg_valid_pic_type(uint8_t pic_type)
{
    return (pic_type == IM_FACE_JPEGINFO_PIC_TYPE_JPEG ||
            pic_type == IM_FACE_JPEGINFO_PIC_TYPE_NV12 ||
            pic_type == IM_FACE_JPEGINFO_PIC_TYPE_BOTH);
}

static void im_face_jpeginfo_cfg_sanitize(im_face_jpeginfo_config_t *config)
{
    if (!config) {
        return;
    }

    if (!im_face_jpeginfo_cfg_valid_save_path(config->save_path)) {
        config->save_path = IM_FACE_JPEGINFO_SAVE_PATH_SD;
    }

    if (!im_face_jpeginfo_cfg_valid_pic_type(config->pic_type)) {
        config->pic_type = IM_FACE_JPEGINFO_PIC_TYPE_JPEG;
    }
}

static int im_face_jpeginfo_cfg_set_number(cJSON *root, const char *key, int value)
{
    cJSON *item;

    if (!root || !key) {
        return -1;
    }

    item = cJSON_GetObjectItem(root, key);
    if (item && cJSON_IsNumber(item)) {
        if (item->valueint != value) {
            cJSON_SetNumberValue(item, value);
        }
        return 0;
    }

    if (item) {
        cJSON_DeleteItemFromObject(root, key);
    }
    cJSON_AddNumberToObject(root, key, value);
    return 0;
}

int im_face_jpeginfo_cfg_save(const im_face_jpeginfo_config_t *config)
{
    im_face_jpeginfo_config_t cfg;
    cJSON *root;
    int ret;

    if (!config) {
        IM_LOGE("param invalid\n");
        return -1;
    }

    cfg = *config;
    im_face_jpeginfo_cfg_sanitize(&cfg);

    root = json_load(FACE_REC_PARAM_JSON_PATH);
    if (!root) {
        IM_LOGE("JSON data is NULL\n");
        return -1;
    }

    im_face_jpeginfo_cfg_set_number(root, "save_path", cfg.save_path);
    im_face_jpeginfo_cfg_set_number(root, "pic_type", cfg.pic_type);
    im_face_jpeginfo_cfg_set_number(root, "pic_count", cfg.pic_count);

    ret = json_save(FACE_REC_PARAM_JSON_PATH, root);
    json_release(root);

    if (ret == 0) {
        g_face_jpeginfo_cfg = cfg;
        g_face_jpeginfo_cfg_loaded = 1;
    }

    return ret;
}

static int im_face_jpeginfo_cfg_load(void)
{
    cJSON *root;
    cJSON *item;

    root = json_load(FACE_REC_PARAM_JSON_PATH);
    if (!root) {
        IM_LOGE("JSON data is NULL\n");
        return -1;
    }

    item = cJSON_GetObjectItem(root, "save_path");
    if (item && cJSON_IsNumber(item)) {
        g_face_jpeginfo_cfg.save_path = (uint8_t)item->valueint;
    }

    item = cJSON_GetObjectItem(root, "pic_type");
    if (item && cJSON_IsNumber(item)) {
        g_face_jpeginfo_cfg.pic_type = (uint8_t)item->valueint;
    }

    item = cJSON_GetObjectItem(root, "pic_count");
    if (item && cJSON_IsNumber(item)) {
        int value = item->valueint;

        if (value < 0) {
            value = 0;
        }
        if (value > (int)IM_FACE_JPEGINFO_PIC_COUNT_MAX) {
            value = (int)IM_FACE_JPEGINFO_PIC_COUNT_DEFAULT;
        }

        g_face_jpeginfo_cfg.pic_count = (uint16_t)value;
    }

    im_face_jpeginfo_cfg_sanitize(&g_face_jpeginfo_cfg);
    json_release(root);
    return 0;
}

im_face_jpeginfo_config_t *im_face_jpeginfo_cfg_get(void)
{
    if (!g_face_jpeginfo_cfg_loaded) {
        im_face_jpeginfo_cfg_default(&g_face_jpeginfo_cfg);
        if (im_face_jpeginfo_cfg_load() == 0) {
            IM_LOGI("first load face jpeginfo config\n");
        }
        g_face_jpeginfo_cfg_loaded = 1;
    }

    return &g_face_jpeginfo_cfg;
}
