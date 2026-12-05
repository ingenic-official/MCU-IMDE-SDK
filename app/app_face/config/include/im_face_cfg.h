#ifndef IM_FACE_PARAM_H
#define IM_FACE_PARAM_H

#include "im_config.h"
#include "face_jpeginfo.h"

/* Valid range of the Face AE target brightness, shared by config layer, UI and runtime AE. */
#define IM_FACE_AE_TARGET_BRIGHTNESS_MIN 0
#define IM_FACE_AE_TARGET_BRIGHTNESS_MAX 255
/* IR AE default target brightness. */
#define IM_FACE_IR_AE_DEFAULT_ENABLED 1
#define IM_FACE_IR_AE_DEFAULT_TARGET_NORMAL 100
#define IM_FACE_IR_AE_DEFAULT_TARGET_LOW_LIGHT 60
#define IM_FACE_IR_AE_DEFAULT_TARGET_HIGH_LIGHT 125
/* RGB AE default target brightness. */
#define IM_FACE_RGB_AE_DEFAULT_ENABLED 1
#define IM_FACE_RGB_AE_DEFAULT_TARGET_NORMAL 108
#define IM_FACE_RGB_AE_DEFAULT_TARGET_LOW_LIGHT 70
#define IM_FACE_RGB_AE_DEFAULT_TARGET_HIGH_LIGHT 128

/* LCD display source, 0/1 matches camera index: 0-IR(camera0), 1-RGB(camera1). */
#define IM_FACE_DISPLAY_SOURCE_IR 0
#define IM_FACE_DISPLAY_SOURCE_RGB 1

/* Factory default value of the display source config */
#ifdef CONFIG_SOC_SERIES_G32S10
#define IM_FACE_DISPLAY_SOURCE_DEFAULT IM_FACE_DISPLAY_SOURCE_RGB
#else
#define IM_FACE_DISPLAY_SOURCE_DEFAULT IM_FACE_DISPLAY_SOURCE_IR
#endif

/* Liveness mode (JSON key "liveness_mode"). The values are persisted as-is, so never
 * renumber them; 0 means the liveness stage is skipped and only the RGB camera runs. */
typedef enum {
    IM_FACE_LIVENESS_MODE_OFF = 0,  /* No liveness: RGB camera only, every detected face passes */
    IM_FACE_LIVENESS_MODE_IR = 1,   /* IR model (faceliveness_ir.mgk) */
    IM_FACE_LIVENESS_MODE_RGB = 2,  /* RGB model (faceliveness_rgb.mgk) */
} im_face_liveness_mode_t;

typedef struct {
    int fill_light;              /* White fill light: 0 = off, non-zero = on */
    int ir_fill_light;           /* IR fill light: 0 = off, non-zero = on */
    int det_conf;                /* Detection confidence */
    int compare_th;              /* Face comparison threshold */
    int ir_alive_th;             /* IR liveness threshold */
    int rgb_alive_th;            /* RGB liveness threshold */
    float yaw;
    float pitch;
    float roll;
    float blur_score;
    int ir_ae_enabled;                    /* IR AE switch: 1-on, 0-off */
    int ir_target_brightness_normal;      /* IR normal scene target brightness: 0-255 */
    int ir_target_brightness_low_light;   /* IR low-light scene target brightness: 0-255 */
    int ir_target_brightness_high_light;  /* IR high-light scene target brightness: 0-255 */
    int rec_sound_enabled;       /* Recognition sound switch: 1-on, 0-off */
    int display_source;          /* LCD display source: 0-IR(camera0), 1-RGB(camera1) */
    int rgb_ae_enabled;                    /* RGB AE switch: 1-on, 0-off */
    int rgb_target_brightness_normal;      /* RGB normal scene target brightness: 0-255 */
    int rgb_target_brightness_low_light;   /* RGB low-light scene target brightness: 0-255 */
    int rgb_target_brightness_high_light;  /* RGB high-light scene target brightness: 0-255 */
    im_face_liveness_mode_t liveness_mode;   /* Liveness mode: off, IR or RGB */
} im_face_rec_param;

typedef struct {
    float det_conf;   /* Detection confidence */
    float compare_th; /* Face comparison threshold */
    float ir_alive_th;   /* IR liveness threshold */
    float rgb_alive_th;  /* RGB liveness threshold */
} im_face_rec_alg_param;

int im_set_face_rec_config(im_face_rec_param cfg);
im_face_rec_param *im_get_face_rec_config(void);
im_face_rec_alg_param *im_get_face_rec_alg_config(void);

int im_save_face_rec_param(im_face_rec_param *param);
int im_face_rec_factory_config(void);
im_face_rec_param *im_get_face_rec_factory_config(void);
im_face_rec_param *im_get_face_rec_param(void);
int im_face_rec_param_init(void);

/* Recognition sound switch interface */
void im_set_rec_sound_enabled(int enabled);

/* Face capture config persistence interface */
int im_face_jpeginfo_cfg_save(const im_face_jpeginfo_config_t *config);
im_face_jpeginfo_config_t *im_face_jpeginfo_cfg_get(void);

#endif // IM_FACE_PARAM_H
