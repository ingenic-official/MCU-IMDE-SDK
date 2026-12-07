#ifndef JZ_LV_PINYIN_DICT_H
#define JZ_LV_PINYIN_DICT_H

#include "lvgl.h"

/**
 * @brief 产品拼音词库（拼音 -> 候选汉字）
 *
 * 由 jz_lv_keyboard_attach_ime() 自动设置给公共输入法，所有键盘共用一份。
 * LVGL 默认词库每个拼音只有几个候选字，覆盖不足（例如 "gong" 只有 5 个）。
 *
 * @return 以 {NULL, NULL} 结尾的词库表
 */
const lv_pinyin_dict_t *jz_lv_pinyin_dict_get(void);

#endif /* JZ_LV_PINYIN_DICT_H */
