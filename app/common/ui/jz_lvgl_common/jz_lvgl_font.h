#ifndef JZ_LVGL_FONT_H
#define JZ_LVGL_FONT_H

#include <stdint.h>
#include "lvgl.h"

typedef struct {
    uint16_t size;
    const lv_font_t *font;
} jz_lv_font_entry_t;

void jz_lv_font_register(uint16_t size, const lv_font_t *font);
void jz_lv_font_register_list(const jz_lv_font_entry_t *fonts, uint32_t count);
const lv_font_t *jz_lv_font_get(uint16_t size);
void jz_lv_font_reset(void);

#endif
