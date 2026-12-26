#include "jz_lvgl_common.h"
#include <dfs_posix.h>
#include "lv_conf.h"


#define MAX_PATH_LEN 256
#define UI_PATH "S:/"
/**
 * @brief 获取UI绝对路径
 * @param buff 存放路径的缓冲区
 * @param buf_len 缓冲区长度
 * @param relative_path 图片相对路径
 * @return -1-失败
 */
static int get_ui_path(char *buff, size_t buf_len, const char *relative_path)
{
    if (buff == NULL || buf_len == 0 || relative_path == NULL) {
        return -1;
    }

    int len = snprintf(buff, buf_len, "%s%s", UI_PATH, relative_path);

    if (len < 0 || (size_t)len >= buf_len) {
        return -1;
    }

    return len;
}

// 按钮创建函数
lv_obj_t *jz_create_obj(lv_obj_t *parent, const jz_obj_config_t *config)
{
    /*  旋转当前未适配，待适配
    uint16_t btn_w, btn_h;
    uint8_t visible_count = 0;
    for(int i = 0; i < UI_CONFIG_MAX_BUTTONS; i++) {
        if(page_btn_configs[i].visible) visible_count++;
    }

    if(current_orient == SCREEN_ORIENT_LANDSCAPE) {
        btn_w = (get_screen_width() - 40) / visible_count - 10;
        btn_h = (get_screen_height() - UI_CONFIG_STATUS_BAR_HEIGHT - 60) / 2;
    } else {
        uint8_t cols = visible_count > 4 ? 3 : 2;
        uint8_t rows = (visible_count + cols - 1) / cols;
        btn_w = (get_screen_width() - 40) / cols - 10;
        btn_h = (get_screen_height() - UI_CONFIG_STATUS_BAR_HEIGHT - 60) / rows;
    }
    */
    lv_obj_t *obj = NULL;
    lv_obj_t *img_obj = NULL;
    char ui_path[MAX_PATH_LEN];
    /* 创建容器，父容器为parent */
    if (config->obj_type == JZ_OBJ_TYPE_BUTTON) {
        obj = lv_obj_create(parent);

        /* 取消边框、内边距和滑动条 */
        lv_obj_set_style_border_width(obj, 0, LV_STATE_DEFAULT);
        lv_obj_set_style_pad_all(obj, 0, 0);
        lv_obj_set_scrollbar_mode(obj, LV_SCROLLBAR_MODE_OFF);
        /* Plain objects get the theme "card" style (white background). Image
         * buttons rely on the config transparency (LV_OPA_0), so apply the
         * background settings regardless of how the icon is supplied. */
        lv_obj_set_style_bg_opa(obj, config->bg_opa, 0);
        lv_obj_set_style_bg_color(obj, lv_color_hex(config->bg_color), 0);

        if (config->bg_img_path) {
            img_obj = lv_img_create(obj);
            if (get_ui_path(ui_path, MAX_PATH_LEN, config->bg_img_path) == -1) {
                return NULL;
            }
            lv_img_set_src(img_obj, ui_path);
        } else if (config->img_data) {
            img_obj = lv_img_create(obj);
            lv_img_set_src(img_obj, config->img_data);
        } else {
            lv_obj_set_style_bg_color(obj, lv_color_hex(0x2a55a0), LV_STATE_PRESSED);
        }
        if ((config->x != 0) && (config->y != 0)) {
            lv_obj_align(obj, config->align, config->x, config->y);
        }

        if ((config->width > 0) && (config->height > 0)) {
            lv_obj_set_size(obj, config->width, config->height);
        }

        lv_obj_set_style_radius(obj, 8, 0);
        lv_obj_set_style_border_opa(obj, LV_OPA_0, 0);
    } else if (config->obj_type == JZ_OBJ_TYPE_IMAGE) {
        if (config->bg_img_path) {
            obj = lv_img_create(parent);
            if (get_ui_path(ui_path, MAX_PATH_LEN, config->bg_img_path) == -1) {
                return NULL;
            }

            struct stat st;
            char temp_path[128];
            snprintf(temp_path, sizeof(temp_path), "%s/%s", LV_FS_POSIX_PATH, config->bg_img_path);
            int ret = stat(temp_path, &st);
            if ((ret != 0) || ((ret == 0) && S_ISDIR(st.st_mode))) {
                printf(" %s is not file\n", temp_path);
            }

            lv_img_set_src(obj, ui_path);
        } else if (config->img_data) {
            obj = lv_img_create(parent);
            lv_img_set_src(obj, config->img_data);
        }
        lv_obj_set_size(obj, config->width, config->height);
        lv_obj_align(obj, config->align, config->x, config->y);
    } else if (config->obj_type == JZ_OBJ_TYPE_TEXT) {
        if (config->text && strlen(config->text) > 0) {
            obj = lv_label_create(parent);
            lv_obj_set_size(obj, config->width, config->height);
            lv_obj_set_style_text_color(obj, lv_color_hex(config->bg_color), 0);
            lv_obj_set_style_text_font(obj, &lv_font_montserrat_14, 0);
            lv_label_set_text(obj, config->text);
            lv_obj_align(obj, config->align, config->x, config->y);
        }
    }

    return obj;
}
