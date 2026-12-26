#include "ui_panel_paint_landscape.h"

#include <math.h>

typedef struct {
    uint32_t color;
    uint8_t x, y, stop;
} panel_glow_t;

typedef struct {
    uint32_t start, end;
    int8_t dx, dy; /* CSS direction: right/down, in hundredths. */
    uint8_t stop;
    panel_glow_t glow[2]; /* Back-to-front order. */
} panel_paint_spec_t;

static const panel_paint_spec_t page[UI_PANEL_THEME_COUNT] = {
    [UI_PANEL_NEON] = {0x081117, 0x070e17, 0, 100, 100,
                      {{0x12323b, 8, 43, 60}, {0x1a1737, 84, 0, 52}}},
    [UI_PANEL_DARK] = {0x131d2c, 0x0c1421, 0, 100, 100, {{0}}},
    [UI_PANEL_WARM] = {0xf7f4ed, 0xece6db, 26, 97, 100, {{0}}},
    [UI_PANEL_MIST] = {0xf2e9fb, 0xf4ebf2, 26, 97, 100, {{0}}},
};

static const panel_paint_spec_t weather[UI_PANEL_THEME_COUNT] = {
    [UI_PANEL_NEON] = {0x111e30, 0x1b1939, 91, 42, 100, {{0x3e3169, 77, 46, 59}}},
    [UI_PANEL_DARK] = {0x1e3b5a, 0x192f49, 91, 42, 100, {{0x2a5379, 72, 44, 56}}},
    [UI_PANEL_WARM] = {0xdfedf7, 0xd7e9f6, 91, 42, 100, {{0xa8cee9, 74, 45, 55}}},
    [UI_PANEL_MIST] = {0xf5e4ee, 0xe8dafa, 87, 50, 100, {{0xd9bef0, 77, 43, 62}}},
};

static const panel_paint_spec_t card[UI_PANEL_THEME_COUNT] = {
    [UI_PANEL_NEON] = {0x10232d, 0x0c1822, 50, 87, 100, {{0}}},
    [UI_PANEL_DARK] = {0x1b283c, 0x151f30, 0, 100, 100, {{0}}},
    [UI_PANEL_WARM] = {0xfffdf8, 0xfaf7ef, 0, 100, 100, {{0}}},
    [UI_PANEL_MIST] = {0xfffaff, 0xf9f2fb, 0, 100, 100, {{0}}},
};

static const panel_paint_spec_t neon_clock = {
    0x142d35, 0x0b1b25, 57, 82, 72, {{0}},
};

static const panel_paint_spec_t alarm[UI_PANEL_THEME_COUNT] = {
    [UI_PANEL_NEON] = {0x10232d, 0x0c1822, 0, 100, 100, {{0x1b393f, 48, 40, 67}}},
    [UI_PANEL_DARK] = {0x1b293d, 0x151e30, 0, 100, 100, {{0x213b57, 50, 38, 69}}},
    [UI_PANEL_WARM] = {0xfffdf8, 0xfaf6ee, 0, 100, 100, {{0xe2edf8, 50, 37, 70}}},
    [UI_PANEL_MIST] = {0xfffaff, 0xfbf5fd, 0, 100, 100, {{0xeadcf9, 50, 37, 70}}},
};

/* Cache only the low-frequency color field, not a full framebuffer. The clock
 * grid is drawn at native resolution by the clock, independently of the field. */
enum { PAINT_SCALE = 4 };
typedef struct {
    const panel_paint_spec_t *spec;
    lv_img_dsc_t img;
    lv_coord_t width, height;
    ui_panel_paint_t paint;
    bool raster;
} panel_brush_t;

static uint32_t panel_color_mix(uint32_t first, uint32_t second, unsigned int amount)
{
    uint32_t rgb = 0;
    for (unsigned int shift = 0; shift <= 16; shift += 8) {
        const unsigned int a = (first >> shift) & 255u;
        const unsigned int b = (second >> shift) & 255u;
        rgb |= ((a * (256u - amount) + b * amount + 128u) >> 8) << shift;
    }
    return rgb;
}

static void panel_brush_reset(panel_brush_t *brush)
{
    if (brush->img.data != NULL) {
        lv_img_cache_invalidate_src(&brush->img);
        lv_mem_free((void *)brush->img.data);
        brush->img.data = NULL;
    }
}

static void panel_brush_style(lv_obj_t *obj, panel_brush_t *brush)
{
    const ui_panel_theme_id_t id = ui_panel_theme_get();
    const ui_panel_paint_t paint = brush->paint;
    const panel_paint_spec_t *spec = paint == UI_PANEL_PAINT_WEATHER ? &weather[id] :
                                    paint == UI_PANEL_PAINT_PAGE ? &page[id] :
                                    paint == UI_PANEL_PAINT_ALARM ? &alarm[id] :
                                    paint == UI_PANEL_PAINT_CLOCK && id == UI_PANEL_NEON ? &neon_clock :
                                    &card[id];
    if (brush->spec != spec) {
        panel_brush_reset(brush);
        brush->width = 0;
        brush->height = 0;
        brush->spec = spec;
    }
    brush->raster = spec->dx != 0 || spec->glow[0].stop != 0u;
    lv_obj_set_style_bg_color(obj, lv_color_hex(spec->start), 0);
    lv_obj_set_style_bg_grad_color(obj, lv_color_hex(spec->end), 0);
    lv_obj_set_style_bg_grad_dir(obj, brush->raster ? LV_GRAD_DIR_NONE : LV_GRAD_DIR_VER, 0);
    const bool clip = brush->raster && paint != UI_PANEL_PAINT_PAGE;
    lv_obj_set_style_border_post(obj, clip, 0);
}

static void panel_brush_prepare(panel_brush_t *brush, lv_coord_t width, lv_coord_t height)
{
    if (brush->width == width && brush->height == height) {
        return;
    }
    brush->width = width;
    brush->height = height;
    panel_brush_reset(brush);

    const int w = (width + PAINT_SCALE - 1) / PAINT_SCALE;
    const int h = (height + PAINT_SCALE - 1) / PAINT_SCALE;
    if (w <= 0 || h <= 0 || w > 2047 || h > 2047) {
        return;
    }
    lv_color_t *pixels = lv_mem_alloc((size_t)w * h * sizeof(*pixels));
    if (pixels == NULL) {
        return;
    }

    const panel_paint_spec_t *spec = brush->spec;
    const float x_dir = spec->dx * width;
    const float y_dir = spec->dy * height;
    const float linear_scale = 25600.0f / ((x_dir + y_dir) * spec->stop);
    float gx[2], gy[2], xs[2], ys[2];
    for (unsigned int i = 0; i < 2; ++i) {
        const panel_glow_t *g = &spec->glow[i];
        gx[i] = g->x / 100.0f;
        gy[i] = g->y / 100.0f;
        /* Elliptical CSS radial gradients default to the farthest corner. */
        const float corner_scale = 1.41421356f * g->stop / 100.0f;
        xs[i] = corner_scale * LV_MAX(gx[i], 1.0f - gx[i]);
        ys[i] = corner_scale * LV_MAX(gy[i], 1.0f - gy[i]);
    }
    const float x_step = (float)PAINT_SCALE / width;
    const float y_step = (float)PAINT_SCALE / height;
    for (int y = 0; y < h; ++y) {
        const float yf = y * y_step;
        float vy[2];
        for (unsigned int i = 0; i < 2; ++i) {
            vy[i] = spec->glow[i].stop != 0u ? (yf - gy[i]) / ys[i] : 0.0f;
        }
        for (int x = 0; x < w; ++x) {
            const float xf = x * x_step;
            const int t = (int)((x_dir * xf + y_dir * yf) * linear_scale);
            uint32_t rgb = panel_color_mix(spec->start, spec->end, LV_CLAMP(0, t, 256));
            for (unsigned int i = 0; i < 2; ++i) {
                const panel_glow_t *g = &spec->glow[i];
                if (g->stop != 0u) {
                    const float vx = (xf - gx[i]) / xs[i];
                    const float distance = vx * vx + vy[i] * vy[i];
                    if (distance < 1.0f) {
                        rgb = panel_color_mix(rgb, g->color, (unsigned int)(256.0f * (1.0f - sqrtf(distance))));
                    }
                }
            }
            pixels[(size_t)y * w + x] = lv_color_hex(rgb);
        }
    }
    brush->img.header.w = w;
    brush->img.header.h = h;
    brush->img.header.cf = LV_IMG_CF_TRUE_COLOR;
    brush->img.data_size = (size_t)w * h * sizeof(*pixels);
    brush->img.data = (const uint8_t *)pixels;
}

static void panel_brush_event(lv_event_t *event)
{
    panel_brush_t *brush = lv_event_get_user_data(event);
    if (lv_event_get_code(event) == LV_EVENT_DELETE) {
        panel_brush_reset(brush);
        lv_mem_free(brush);
        return;
    }

    lv_obj_t *obj = lv_event_get_target(event);
    if (lv_event_get_code(event) == LV_EVENT_REFRESH) {
        panel_brush_style(obj, brush);
        return;
    }
    if (!brush->raster || lv_obj_has_state(obj, LV_STATE_PRESSED)) {
        return;
    }
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(event);
    lv_area_t coords, clip;
    lv_obj_get_coords(obj, &coords);
    if (!_lv_area_intersect(&clip, &coords, ctx->clip_area)) {
        return;
    }
    panel_brush_prepare(brush, lv_area_get_width(&coords), lv_area_get_height(&coords));
    if (brush->img.data == NULL) {
        return;
    }
    const lv_area_t *old_clip = ctx->clip_area;
    const lv_area_t src = {coords.x1, coords.y1,
                          coords.x1 + brush->img.header.w - 1, coords.y1 + brush->img.header.h - 1};
    lv_draw_img_dsc_t draw;
    lv_draw_img_dsc_init(&draw);
    draw.zoom = PAINT_SCALE * LV_IMG_ZOOM_NONE;
    draw.antialias = 1;
    ctx->clip_area = &clip;
#if LV_DRAW_COMPLEX
    const lv_coord_t radius = lv_obj_get_style_radius(obj, 0);
    lv_draw_mask_radius_param_t round;
    int16_t mask = -1;
    if (radius != 0 && !_lv_area_is_in(&clip, &coords, radius)) {
        lv_draw_mask_radius_init(&round, &coords, radius, false);
        mask = lv_draw_mask_add(&round, NULL);
    }
#endif
    lv_draw_img(ctx, &draw, &src, &brush->img);
#if LV_DRAW_COMPLEX
    if (mask >= 0) {
        lv_draw_mask_remove_id(mask);
        lv_draw_mask_free_param(&round);
    }
#endif
    ctx->clip_area = old_clip;
}

void ui_panel_paint(lv_obj_t *obj, ui_panel_paint_t paint)
{
    panel_brush_t *brush = lv_mem_alloc(sizeof(*brush));
    if (brush != NULL) {
        *brush = (panel_brush_t){.paint = paint};
        panel_brush_style(obj, brush);
        lv_obj_add_event_cb(obj, panel_brush_event, LV_EVENT_DRAW_MAIN, brush);
        lv_obj_add_event_cb(obj, panel_brush_event, LV_EVENT_DELETE, brush);
        lv_obj_add_event_cb(obj, panel_brush_event, LV_EVENT_REFRESH, brush);
    }
}
