#include <stdint.h>
#include <string.h>

#include "lvgl.h"
#include "lv_port_lvgl_mutex.h"
#include "im_log.h"
#include "im_vf_example.h"
#include "im_vf_example_board.h"
#include "im_vf_example_lvgl.h"

#define EXAMPLE_CAM_I2D_IPU_UI_OVERLAY_CAMERA_ID      1U
#define EXAMPLE_CAM_I2D_IPU_UI_OVERLAY_STREAM_ID      0U
#define EXAMPLE_CAM_I2D_IPU_UI_OVERLAY_LCD_WIDTH      480U
#define EXAMPLE_CAM_I2D_IPU_UI_OVERLAY_LCD_HEIGHT     854U
#define EXAMPLE_CAM_I2D_IPU_UI_OVERLAY_VIDEO_Y        106U
#define EXAMPLE_CAM_I2D_IPU_UI_OVERLAY_VIDEO_HEIGHT   640U
#define EXAMPLE_CAM_I2D_IPU_UI_OVERLAY_BAR_COLOR      0x245b95U
#define EXAMPLE_CAM_I2D_IPU_UI_OVERLAY_UI_PERIOD_MS   1000U

static im_vf_example_lvgl_t ctx;
static lv_timer_t *ui_timer;
static uint32_t ui_revision;

static void example_ui_update_counter(lv_timer_t *timer)
{
    lv_obj_t *counter = (lv_obj_t *)timer->user_data;

    lv_label_set_text_fmt(counter, "UI %lu", (unsigned long)++ui_revision);
    lv_obj_center(counter);
}

static void example_ui_style_bar(lv_obj_t *bar)
{
    lv_obj_set_style_border_width(bar, 0, 0);
    lv_obj_set_style_outline_width(bar, 0, 0);
    lv_obj_set_style_shadow_width(bar, 0, 0);
    lv_obj_set_style_pad_all(bar, 0, 0);
    lv_obj_set_style_bg_color(bar,
        lv_color_hex(EXAMPLE_CAM_I2D_IPU_UI_OVERLAY_BAR_COLOR), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
}

static int example_ui_configure(void)
{
    lv_obj_t *title = (lv_obj_t *)ctx.label;
    /* prepare() creates the bottom bar last, after the title bar. */
    lv_obj_t *bottom = lv_obj_get_child(im_vf_example_lvgl_screen(), -1);
    lv_obj_t *counter;

    if (title == NULL || bottom == NULL) {
        return IM_VF_ERR_NO_MEMORY;
    }

    example_ui_style_bar(lv_obj_get_parent(title));
    example_ui_style_bar(bottom);

    lv_label_set_text(title, "INGENIC");
    lv_obj_set_style_text_color(title, lv_color_white(), 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_48, 0);
    lv_obj_center(title);

    counter = lv_label_create(bottom);
    if (counter == NULL) {
        return IM_VF_ERR_NO_MEMORY;
    }
    ui_revision = 0U;
    lv_label_set_text(counter, "UI 0");
    lv_obj_set_style_text_color(counter, lv_color_white(), 0);
    lv_obj_set_style_text_font(counter, &lv_font_montserrat_24, 0);
    lv_obj_center(counter);
    ui_timer = lv_timer_create(example_ui_update_counter,
        EXAMPLE_CAM_I2D_IPU_UI_OVERLAY_UI_PERIOD_MS, counter);
    if (ui_timer == NULL) {
        return IM_VF_ERR_NO_MEMORY;
    }
    return IM_VF_OK;
}

static void example_ui_stop(void)
{
    /* Serialize timer deletion with the GUI loop before LVGL teardown. */
    if (ui_timer != NULL) {
        lv_port_lvgl_mutex_lock();
        lv_timer_del(ui_timer);
        ui_timer = NULL;
        lv_port_lvgl_mutex_unlock();
    }
    (void)im_vf_example_lvgl_stop(&ctx);
}

static void example_ui_fill_graph_cfg(im_vf_graph_cfg_t *cfg)
{
    im_vf_display_layer_cfg_t *layer;

    memset(cfg, 0, sizeof(*cfg));

    cfg->stream_count = 1;
    cfg->streams[0].stream_id = EXAMPLE_CAM_I2D_IPU_UI_OVERLAY_STREAM_ID;
    cfg->streams[0].camera.camera_id =
        EXAMPLE_CAM_I2D_IPU_UI_OVERLAY_CAMERA_ID;
    cfg->streams[0].camera.enable = true;
    cfg->streams[0].camera.fps = 30;
    cfg->streams[0].camera.thread_stack_kb = 20;
    cfg->i2d_pool_depth = 2;
    cfg->streams[0].i2d.enable = true;
    cfg->streams[0].i2d.rotation = IM_VF_ROT_270;
    cfg->streams[0].i2d.dst_format = IM_VF_FMT_INVALID;

    cfg->display_count = 1;
    cfg->displays[0].display_id = 0;
    cfg->displays[0].device_id = 0;
    cfg->displays[0].enable = true;
    cfg->displays[0].enable_osd = true;
    cfg->displays[0].backend = IM_VF_DISPLAY_BACKEND_IPU_FB;
    cfg->displays[0].mode = IM_VF_DISPLAY_MODE_IPU_FB_SINGLE;
    cfg->displays[0].lcd_size.w = EXAMPLE_CAM_I2D_IPU_UI_OVERLAY_LCD_WIDTH;
    cfg->displays[0].lcd_size.h = EXAMPLE_CAM_I2D_IPU_UI_OVERLAY_LCD_HEIGHT;
    cfg->displays[0].pool_depth = 2;
    cfg->displays[0].target_fps = 25;
    cfg->displays[0].layer_count = 2;

    layer = &cfg->displays[0].layers[0];
    layer->layer_id = 0;
    layer->enable = true;
    layer->source.type = IM_VF_DISPLAY_SOURCE_STREAM;
    layer->source.stream.stream_id =
        EXAMPLE_CAM_I2D_IPU_UI_OVERLAY_STREAM_ID;
    layer->source.stream.frame_type = IM_VF_FRAME_I2D;
    layer->dst_rect = (im_vf_rect_t) {
        .x = 0,
        .y = EXAMPLE_CAM_I2D_IPU_UI_OVERLAY_VIDEO_Y,
        .w = EXAMPLE_CAM_I2D_IPU_UI_OVERLAY_LCD_WIDTH,
        .h = EXAMPLE_CAM_I2D_IPU_UI_OVERLAY_VIDEO_HEIGHT,
    };

    layer = &cfg->displays[0].layers[1];
    layer->layer_id = 10;
    layer->enable = true;
    layer->source.type = IM_VF_DISPLAY_SOURCE_PROVIDER;
    layer->source.provider.instance = &ctx.adapter.provider;
    layer->source.provider.policy = IM_VF_BUFFER_BORROW;
    layer->dst_rect = (im_vf_rect_t) {
        .x = 0,
        .y = 0,
        .w = EXAMPLE_CAM_I2D_IPU_UI_OVERLAY_LCD_WIDTH,
        .h = EXAMPLE_CAM_I2D_IPU_UI_OVERLAY_LCD_HEIGHT,
    };
}

int example_im_vf_cam_i2d_ipu_ui_overlay_start(void)
{
    static im_vf_graph_cfg_t cfg;
    int ret;

    if (ctx.started) {
        return IM_VF_OK;
    }

    ret = im_vf_example_lvgl_prepare(&ctx, "ipu_ui_overlay", 0U);
    if (ret != IM_VF_OK) {
        goto fail;
    }
    ret = example_ui_configure();
    if (ret != IM_VF_OK) {
        IM_LOGE("[EXAMPLE ipu_ui_overlay] configure_ui ret=%d", ret);
        goto fail;
    }

    ret = im_vf_example_camera_register(
        EXAMPLE_CAM_I2D_IPU_UI_OVERLAY_CAMERA_ID);
    if (ret != IM_OK) {
        IM_LOGE("[EXAMPLE ipu_ui_overlay] camera_register ret=%d", ret);
        goto fail;
    }

    example_ui_fill_graph_cfg(&cfg);
    ret = im_vf_example_lvgl_graph_init(&ctx, &cfg);
    if (ret != IM_VF_OK) {
        goto fail;
    }
    ret = im_vf_example_lvgl_start(&ctx);
    if (ret != IM_VF_OK) {
        goto fail;
    }

    IM_LOGI("[EXAMPLE ipu_ui_overlay] camera%u -> I2D ROT270 -> IPU "
            "video + LVGL INGENIC title and 1s UI counter",
            EXAMPLE_CAM_I2D_IPU_UI_OVERLAY_CAMERA_ID);
    return IM_VF_OK;

fail:
    IM_LOGE("[EXAMPLE ipu_ui_overlay] startup ret=%d", ret);
    example_ui_stop();
    return ret;
}

void example_im_vf_cam_i2d_ipu_ui_overlay_stop(void)
{
    example_ui_stop();
}
