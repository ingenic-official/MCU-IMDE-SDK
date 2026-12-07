/**
 * @file im_ae_example_board.c
 * @brief The board the example runs on: camera, fill light, panel and microSD.
 *
 * One GC0308 DVP camera on CIM0 or CIM1 and the TFT050_V30A05T 480x854 MIPI
 * DSI panel; the fill light comes from the board support package; the microSD
 * card holds the AE policy file. The board picks the module it runs, the
 * example asks for it instead of naming one.
 */

#include <stdbool.h>
#include <stdint.h>

#include "im_ae_example_board.h"

#include "im_config.h"

#include "board_camera.h"
#include "board_led.h"
#include "board_lcd.h"
#include "im_camera_vic.h"
#include "im_log.h"
#include "sensor_gc0308.h"

#if defined(CONFIG_MIDDLEWARE_MSC)
#include "board_msc.h"
#include "im_msc_device.h"
#endif

/* The RGB module on CIM1 is the default: it runs the software AE path, the only one
 * whose result depends on the frame layout, so switching this constant to 0 is enough
 * to bring up the IR module and verify the hardware AE path on CIM0. */
#define IMAE_EXAMPLE_BOARD_CAMERA_INDEX 1U

/* Wiring of the two camera modules of the board, indexed by controller number.
 * Both sit behind an illuminator: the IR module behind the IR string, the RGB
 * module behind the white string. */
typedef struct {
    board_led_t fill_light;  /* String lit for as long as this module streams */
    bool light_at_bringup;   /* false keeps the string dark for this module */
} im_ae_example_board_wiring_t;

static const im_ae_example_board_wiring_t s_wiring[] = {
    {BOARD_LED_IR, true},     /* CIM0: IR module, its string is required for liveness */
    /* CIM1: the white string stays dark because normal scenes are bright enough without
     * it; set the flag to true when the module is expected to work in a dark room. */
    {BOARD_LED_WHITE, false},
};

/* What this board brought up and therefore has to take down again. */
static struct {
    bool panel_on;
    bool fill_light_on;
    board_led_t fill_light;
} s_board;

/* Register the module on its controller, with the board's sensor ops and pin group. */
static error_code_t im_ae_example_board_camera_register(uint32_t camera_index)
{
    camera_sensor_ops_t sensor_ops;
    camera_sensor_port_config_t port_config;
    error_code_t ret;

    /* An already registered camera is not an error: the module may be up already. */
    if (camera_detect(camera_index) != NULL) {
        return IM_OK;
    }

    ret = gc0308_dvp_get_sensor_ops(camera_index, &sensor_ops);
    if (ret != IM_OK) {
        IM_LOGE("imae board: sensor ops failed camera=%u ret=%d",
                (unsigned int)camera_index, (int)ret);
        return ret;
    }
    ret = board_camera_gc0308_configure(camera_index, &port_config);
    if (ret != IM_OK) {
        IM_LOGE("imae board: board camera configure failed ret=%d", (int)ret);
        return ret;
    }
    ret = camera_register_device(camera_index, &sensor_ops, &port_config);
    if ((ret != IM_OK) && (ret != IM_ERR_ALREADY_REGISTERED)) {
        IM_LOGE("imae board: camera register failed ret=%d", (int)ret);
        return ret;
    }

    IM_LOGI("imae board: camera %u registered", (unsigned int)camera_index);
    return IM_OK;
}

static error_code_t im_ae_example_board_panel_on(void)
{
    error_code_t ret;

    /* The panel itself is powered in fb_enable(), which the display backend
     * calls; this registers the framebuffer device that backend opens. */
    ret = board_lcd_init();
    if (ret != IM_OK) {
        IM_LOGE("imae board: board_lcd_init failed ret=%d", (int)ret);
        return ret;
    }

    /* PD00 supplies the shared backlight/MIPI boost before DSI starts. */
    ret = board_lcd_backlight_set(true);
    if (ret != IM_OK) {
        IM_LOGE("imae board: backlight on failed ret=%d", (int)ret);
        return ret;
    }

    return IM_OK;
}

static void im_ae_example_board_panel_off(void)
{
    if (board_lcd_backlight_set(false) != IM_OK) {
        IM_LOGW("imae board: backlight off failed");
    }
}

#if defined(CONFIG_MIDDLEWARE_MSC)
/* The AE policy file is read from the microSD card, so the card has to be up
 * before the example opens it. */
static error_code_t im_ae_example_board_msc_start(void)
{
    error_code_t ret = board_msc_register_devices();

    if (ret == IM_OK) {
        ret = im_msc_device_start_all();
    }
    return ret;
}
#endif

uint32_t im_ae_example_board_camera(void)
{
    return IMAE_EXAMPLE_BOARD_CAMERA_INDEX;
}

error_code_t im_ae_example_board_init(void)
{
    const im_ae_example_board_wiring_t *wiring = &s_wiring[IMAE_EXAMPLE_BOARD_CAMERA_INDEX];
    error_code_t ret;

    s_board.panel_on = false;
    s_board.fill_light_on = false;
    s_board.fill_light = wiring->fill_light;

#if defined(CONFIG_MIDDLEWARE_MSC)
    /* A missing or unreadable card only costs the policy file: the AE module
     * keeps its built-in tables, so bring-up continues. */
    ret = im_ae_example_board_msc_start();
    if (ret != IM_OK) {
        IM_LOGE("imae board: microSD start failed ret=%d, continuing", (int)ret);
    }
#endif

    ret = im_ae_example_board_camera_register(IMAE_EXAMPLE_BOARD_CAMERA_INDEX);
    if (ret != IM_OK) {
        return ret;
    }

    /* The wiring table decides whether this module runs with its illuminator.
     * Lighting happens before anything streams, so the metering scene matches
     * the one the module is meant to work with. A missing light only costs
     * contrast, so bring-up keeps going. */
    if (wiring->light_at_bringup) {
        ret = board_led_set(wiring->fill_light, true);
        if (ret != IM_OK) {
            IM_LOGE("imae board: fill light %d unavailable ret=%d, continuing",
                    (int)wiring->fill_light, (int)ret);
        } else {
            s_board.fill_light_on = true;
        }
    }

    ret = im_ae_example_board_panel_on();
    if (ret != IM_OK) {
        im_ae_example_board_deinit();
        return ret;
    }
    s_board.panel_on = true;

    return IM_OK;
}

void im_ae_example_board_deinit(void)
{
    if (s_board.panel_on) {
        /* The boost feeds the MIPI D-PHY rail, so it goes last: every display
         * path must already be down when this runs. */
        im_ae_example_board_panel_off();
        s_board.panel_on = false;
    }

    if (s_board.fill_light_on) {
        board_led_set(s_board.fill_light, false);
        s_board.fill_light_on = false;
    }
}
