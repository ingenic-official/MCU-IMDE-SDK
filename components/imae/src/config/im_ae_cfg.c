/*
 * IMAE per-instance configuration: built-in defaults and INI binding.
 *
 * See im_ae_cfg.h for the contract. The file holds one default table per configurable
 * category and one description table per INI section. A description entry carries the
 * key name, the value type, the field offset, the array length and the accepted range,
 * so binding a key is a table lookup plus a typed store instead of a long strcmp chain.
 *
 * Dependency layer: common service (module-internal). Depends on im_ae.h and the pure
 * syntax INI parser.
 * Threading: the default tables and the key tables are read-only; a load writes only the
 * three structures handed to it.
 * Modification notes: a key is bound to its field by offsetof(), so renaming or moving that
 * field breaks the key that names it at compile time. A new key needs an entry in the
 * description table and a default in the default table at the same time, and a field with no
 * entry cannot be set from a file at all. The range in the entry is the only validation an
 * INI value gets.
 */
#include "config/im_ae_cfg.h"

#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "im_log.h"

#include "config/im_ae_ini.h"

/* Longest value this binder accepts, matching the parser's line buffer. */
#define IM_AE_CFG_TEXT_MAX 192

/* Keys the runtime tuning path can change, named once so the binder and the writer cannot
 * drift apart. */
#define IM_AE_CFG_KEY_NORMAL_TH          "normal_th"
#define IM_AE_CFG_KEY_LOW_LIGHT_TH       "low_light_th"
#define IM_AE_CFG_KEY_HIGH_LIGHT_TH      "high_light_th"
/* Longest comma-separated array accepted by one key. */
#define IM_AE_CFG_LIST_MAX 10
/* Light policy scene list as a bitmask over im_ae_scene_t: the INI writes it as a comma list of
 * scene names, the configuration table keeps one flag per scene. */
#define IM_AE_CFG_SCENE_BIT(scene)  (1U << (unsigned int)(scene))
#define IM_AE_CFG_SCENE_MASK_ALL    (IM_AE_CFG_SCENE_BIT(IM_AE_SCENE_COUNT) - 1U)
/* Room for the decimal text of one runtime-tunable scalar, the terminating NUL included. */
#define IM_AE_CFG_VALUE_TEXT_MAX 12

#define IM_AE_CFG_COUNT(array) (sizeof(array) / sizeof((array)[0]))

/* Defined in the validation section below; the policy validator also checks the sensor table. */
static bool im_ae_cfg_validate_sensor(const im_ae_sensor_cfg_t *sensor);

typedef enum {
    IM_AE_CFG_U32 = 0,     /* Unsigned decimal */
    IM_AE_CFG_U16,         /* Unsigned decimal, stored in unsigned short */
    IM_AE_CFG_U8,          /* Unsigned decimal, stored in unsigned char */
    IM_AE_CFG_BOOL,        /* enable / disable */
    IM_AE_CFG_WAIT_ACTION, /* hold / keep_rect */
    IM_AE_CFG_LIGHT_MODE,  /* off / protect / protect_by_light_type */
    IM_AE_CFG_SCENE_MASK,  /* Comma list of normal / low_light / high_light */
    IM_AE_CFG_U32_LIST,    /* Fixed-length comma list of unsigned decimals */
} im_ae_cfg_val_t;

typedef struct {
    const char *key;
    im_ae_cfg_val_t type;
    size_t offset;          /* offsetof(target struct, field) */
    unsigned int count;     /* List length, or string buffer size; 0 for scalars */
    unsigned int min;
    unsigned int max;
} im_ae_cfg_key_t;

/*
 * Built-in sensor algorithm table.
 *
 * Seed of every instance's [sensor] table and the only default source of the power-on
 * exposure. The values are the GC0308 hardware profile; an INI [sensor] section overrides
 * them per instance. Keeping the defaults here means a missing file still measures and
 * exposes exactly as an untuned instance does.
 */
static const im_ae_sensor_cfg_t s_default_sensor_cfg = {
    .ev_list = {
        500,    1000,    5000,    12000,    50000,    160000,
        320000, 640000, 1280000, 2560000
    },
    .at_list = {
        100, 80, 65, 55, 50, 45,
        38, 35, 30, 20
    },
    .o_ae_exp = {
        300,  /* exp_t */
        1088, /* ag */
        1024, /* dg */
        0     /* stable flag; fixed by the algorithm, never read from the file */
    },
    .stable_tol = {
        1536, /* out_stable_tol_d */
        768,  /* out_stable_tol_s */
        3, 3  /* in_stable_tol_d, in_stable_tol_s */
    },
    .ev_step = {
        1536, /* tw_step_s */
        1024, /* tw_step_d */
        160,  /* min_step */
        512,  /* slow_th_d */
        384   /* slow_th_s */
    },
    .exp_th = {
        492, 65535, 1024, /* max_it, max_ag, max_dg */
        1,   1280,  1024  /* min_it, min_ag, min_dg */
    },
    .scene_mode_th = {
        2560, /* backlight raise threshold */
        2560, /* backlight lower threshold */
        2560, /* flare raise threshold */
        2560  /* flare lower threshold */
    },
    .nodes_num = 119,
    .vts = 492,
    .ovexp_num = 7200,
    .udexp_num = 7200,
    .scene_en = 1
};

/*
 * Built-in AE base configuration, hardware path.
 *
 * Both path tables share every value except the three scene targets and
 * low_light_luma_exit, so a field added here has to be added to the software table as
 * well. The fall ratio is 1300 in both: 0 would disable the per-frame fall limit. An
 * application that keeps no INI file starts from a copy of this table through
 * im_ae_get_default_cfg().
 *
 * AE is enabled in both tables. These tables are what an instance runs with when its INI is
 * missing or unreadable, and a missing tuning file must not switch metering off; only the
 * instance INI or a sample parameter turns it off.
 */
static const im_ae_cfg_t s_default_cfg_hw = {
    .normal_th = 100U,
    .low_light_th = 60U,
    .high_light_th = 125U,
    /* All four edges at 0: no shrink, the no-obj area is the whole frame. */
    .no_obj_edge = { { 0U, 0U, 0U, 0U }, IM_AE_RECT_EDGE_IN },
    .no_obj_low_light_th = 0U,
    .backlight_target_delta = 0U,
    .frontlight_target_delta = 0U,
    .deadband = 15U,
    .deadband_hysteresis = 0U,
    .low_light_deadband = 0U,
    .startup_fast_update_cnt = 4U,
    .transition_fast_update_cnt = 2U,
    .ae_max_rise_ratio_x1000 = 0U,
    .ae_max_fall_ratio_x1000 = 1300U,
    .scene_enter_frames = 3U,
    .scene_exit_frames = 3U,
    .low_light_luma_enter = 40U,
    /* Below low_light_th: the loop regulates the metered luma to the low-light target, so
     * an exit threshold at or above that target can never be met from a settled frame. */
    .low_light_luma_exit = 50U,
    .low_light_ag_enter = 10000U,
    .low_light_ag_exit = 6000U,
    .high_light_luma_enter = 170U,
    .high_light_luma_exit = 145U,
    .high_light_exp_enter = 100U,
    /* Strict upper bound with headroom above the built-in sensor's min_ag of 1280. */
    .high_light_ag_enter = 1500U,
    .meter_track_enable = false,
    .meter_iou = { .pct = 70U, .hold_frames = 2U },
    .meter_switch = { .enter_frames = 2U, .exit_frames = 2U, .wait_action = IM_AE_METER_WAIT_HOLD },
    .meter_rect_delay_frames = 0U,
};

/* Software path: same policy, targets sized for the frame-luma loop. */
static const im_ae_cfg_t s_default_cfg_soft = {
    .normal_th = 108U,
    .low_light_th = 70U,
    .high_light_th = 128U,
    /* All four edges at 0: no shrink, the no-obj area is the whole frame. */
    .no_obj_edge = { { 0U, 0U, 0U, 0U }, IM_AE_RECT_EDGE_IN },
    .no_obj_low_light_th = 0U,
    .backlight_target_delta = 0U,
    .frontlight_target_delta = 0U,
    .deadband = 15U,
    .deadband_hysteresis = 0U,
    .low_light_deadband = 0U,
    .startup_fast_update_cnt = 4U,
    .transition_fast_update_cnt = 2U,
    .ae_max_rise_ratio_x1000 = 0U,
    .ae_max_fall_ratio_x1000 = 1300U,
    .scene_enter_frames = 3U,
    .scene_exit_frames = 3U,
    .low_light_luma_enter = 40U,
    .low_light_luma_exit = 60U,
    .low_light_ag_enter = 10000U,
    .low_light_ag_exit = 6000U,
    .high_light_luma_enter = 170U,
    .high_light_luma_exit = 145U,
    .high_light_exp_enter = 100U,
    .high_light_ag_enter = 1500U,
    .meter_track_enable = false,
    .meter_iou = { .pct = 70U, .hold_frames = 2U },
    .meter_switch = { .enter_frames = 2U, .exit_frames = 2U, .wait_action = IM_AE_METER_WAIT_HOLD },
    .meter_rect_delay_frames = 0U,
};

/*
 * Built-in light policy configuration.
 *
 * It is the light policy section of the built-in AE configuration: im_ae_cfg_default() copies it
 * into every instance table. Every value is an ordinary field, so an INI key retunes it per
 * instance.
 */
static const im_ae_light_policy_cfg_t s_default_light_policy_cfg = {
    .mode = IM_AE_LIGHT_MODE_OFF,
    /* Subject rect slightly inside the target, background ring well outside it. The directions
     * are module-owned: an INI can only change the four percentages of each. */
    .inner_edge = { { 10U, 10U, 8U, 8U }, IM_AE_RECT_EDGE_IN },
    .ring_edge = { { 18U, 18U, 15U, 15U }, IM_AE_RECT_EDGE_OUT },
    .highlight_cap_enable = true,
    .sat_y_th = 245,
    .ring_sat_ratio_l1_enter_x1000 = 20,
    .ring_sat_ratio_l1_exit_x1000 = 12,
    .ring_sat_ratio_l2_enter_x1000 = 50,
    .ring_sat_ratio_l2_exit_x1000 = 35,
    .ring_sat_ratio_l3_enter_x1000 = 100,
    .ring_sat_ratio_l3_exit_x1000 = 80,
    .target_cap_delta_l1 = 4,
    .target_cap_delta_l2 = 8,
    .target_cap_delta_l3 = 12,
    .highlight_cap_enter_min_cur_value = 110,
    .highlight_cap_exit_min_cur_value = 100,
    .cap_exit_confirm_frames = 2,
    .cap_release_hold_frames = 2,
    .low_light_floor_enable = false,
    .dark_y_th = 60,
    .dark_ratio_th_x1000 = 300,
    .target_floor = 110,
    .low_light_ag_hold_enable = false,
    .low_light_ag_hold_enter = 45000,
    .low_light_ag_hold_exit = 24000,
    .scene_exit_hold_enable = false,
    .scene_exit_hold_frames = 2,
    .scene_enabled = { false, false, true },
    .backlight_ring_inner_min_x1000 = 1100U,
    .frontlight_ring_inner_max_x1000 = 900U,
    .backlight_cap_enter_min_cur_value = 0,
    .backlight_cap_exit_min_cur_value = 0,
    .backlight_target_max = 110,
    .frontlight_target_cap_delta = 2,
    .no_obj_ring_sat_ratio_x1000 = 300,
};

/* [sensor] keys, in the order the delivered files write them. */
static const im_ae_cfg_key_t s_sensor_keys[] = {
    { "ev_list", IM_AE_CFG_U32_LIST, offsetof(im_ae_sensor_cfg_t, ev_list), 10U, 0U, 0xFFFFFFFFU },
    { "at_list", IM_AE_CFG_U32_LIST, offsetof(im_ae_sensor_cfg_t, at_list), 10U, 0U, 256U },
    { "o_ae_exp", IM_AE_CFG_U32_LIST, offsetof(im_ae_sensor_cfg_t, o_ae_exp), 3U, 0U, 0xFFFFFFFFU },
    { "stable_tol", IM_AE_CFG_U32_LIST, offsetof(im_ae_sensor_cfg_t, stable_tol), 4U, 0U, 0xFFFFFFFFU },
    { "ev_step", IM_AE_CFG_U32_LIST, offsetof(im_ae_sensor_cfg_t, ev_step), 5U, 0U, 0xFFFFFFFFU },
    { "exp_th", IM_AE_CFG_U32_LIST, offsetof(im_ae_sensor_cfg_t, exp_th), 6U, 0U, 0xFFFFFFFFU },
    { "scene_mode_th", IM_AE_CFG_U32_LIST, offsetof(im_ae_sensor_cfg_t, scene_mode_th), 4U, 0U, 0xFFFFFFFFU },
    { "nodes_num", IM_AE_CFG_U32, offsetof(im_ae_sensor_cfg_t, nodes_num), 0U, 0U, 65535U },
    { "vts", IM_AE_CFG_U32, offsetof(im_ae_sensor_cfg_t, vts), 0U, 1U, 65535U },
    { "ovexp_num", IM_AE_CFG_U32, offsetof(im_ae_sensor_cfg_t, ovexp_num), 0U, 0U, 0xFFFFFFFFU },
    { "udexp_num", IM_AE_CFG_U32, offsetof(im_ae_sensor_cfg_t, udexp_num), 0U, 0U, 0xFFFFFFFFU },
    { "scene_en", IM_AE_CFG_U32, offsetof(im_ae_sensor_cfg_t, scene_en), 0U, 0U, 1U },
};

/* [ae] keys without the light_ prefix. */
static const im_ae_cfg_key_t s_ae_keys[] = {
    { IM_AE_CFG_KEY_NORMAL_TH, IM_AE_CFG_U32,
      offsetof(im_ae_cfg_t, normal_th), 0U, 0U, 256U },
    { IM_AE_CFG_KEY_LOW_LIGHT_TH, IM_AE_CFG_U32,
      offsetof(im_ae_cfg_t, low_light_th), 0U, 0U, 256U },
    { IM_AE_CFG_KEY_HIGH_LIGHT_TH, IM_AE_CFG_U32,
      offsetof(im_ae_cfg_t, high_light_th), 0U, 0U, 256U },
    { "deadband", IM_AE_CFG_U32, offsetof(im_ae_cfg_t, deadband), 0U, 0U, 256U },
    { "deadband_hysteresis", IM_AE_CFG_U32, offsetof(im_ae_cfg_t, deadband_hysteresis), 0U, 0U, 256U },
    { "low_light_deadband", IM_AE_CFG_U32, offsetof(im_ae_cfg_t, low_light_deadband), 0U, 0U, 256U },
    { "startup_fast_update_cnt", IM_AE_CFG_U32,
      offsetof(im_ae_cfg_t, startup_fast_update_cnt), 0U, 0U, 1024U },
    { "transition_fast_update_cnt", IM_AE_CFG_U32,
      offsetof(im_ae_cfg_t, transition_fast_update_cnt), 0U, 0U, 1024U },
    { "ae_max_rise_ratio_x1000", IM_AE_CFG_U32,
      offsetof(im_ae_cfg_t, ae_max_rise_ratio_x1000), 0U, 0U, 1000000U },
    { "ae_max_fall_ratio_x1000", IM_AE_CFG_U32,
      offsetof(im_ae_cfg_t, ae_max_fall_ratio_x1000), 0U, 0U, 1000000U },
    { "scene_enter_frames", IM_AE_CFG_U32,
      offsetof(im_ae_cfg_t, scene_enter_frames), 0U, 0U, 1024U },
    { "scene_exit_frames", IM_AE_CFG_U32,
      offsetof(im_ae_cfg_t, scene_exit_frames), 0U, 0U, 1024U },
    { "low_light_luma_enter", IM_AE_CFG_U32, offsetof(im_ae_cfg_t, low_light_luma_enter), 0U, 0U, 256U },
    { "low_light_luma_exit", IM_AE_CFG_U32, offsetof(im_ae_cfg_t, low_light_luma_exit), 0U, 0U, 256U },
    { "low_light_ag_enter", IM_AE_CFG_U32, offsetof(im_ae_cfg_t, low_light_ag_enter), 0U, 0U, 1000000U },
    { "low_light_ag_exit", IM_AE_CFG_U32, offsetof(im_ae_cfg_t, low_light_ag_exit), 0U, 0U, 1000000U },
    { "high_light_luma_enter", IM_AE_CFG_U32, offsetof(im_ae_cfg_t, high_light_luma_enter), 0U, 0U, 256U },
    { "high_light_luma_exit", IM_AE_CFG_U32, offsetof(im_ae_cfg_t, high_light_luma_exit), 0U, 0U, 256U },
    { "high_light_exp_enter", IM_AE_CFG_U32, offsetof(im_ae_cfg_t, high_light_exp_enter), 0U, 0U, 1000000U },
    { "high_light_ag_enter", IM_AE_CFG_U32, offsetof(im_ae_cfg_t, high_light_ag_enter), 0U, 0U, 1000000U },
    { "backlight_target_delta", IM_AE_CFG_U32, offsetof(im_ae_cfg_t, backlight_target_delta), 0U, 0U, 256U },
    { "frontlight_target_delta", IM_AE_CFG_U32, offsetof(im_ae_cfg_t, frontlight_target_delta), 0U, 0U, 256U },
    { "no_obj_low_light_th", IM_AE_CFG_U32,
      offsetof(im_ae_cfg_t, no_obj_low_light_th), 0U, 0U, 256U },
    { "meter_track_enable", IM_AE_CFG_BOOL, offsetof(im_ae_cfg_t, meter_track_enable), 0U, 0U, 1U },
    { "meter_iou_pct", IM_AE_CFG_U32, offsetof(im_ae_cfg_t, meter_iou.pct), 0U, 0U, 100U },
    { "meter_iou_hold_frames", IM_AE_CFG_U32,
      offsetof(im_ae_cfg_t, meter_iou.hold_frames), 0U, 0U, 1024U },
    { "meter_enter_frames", IM_AE_CFG_U32,
      offsetof(im_ae_cfg_t, meter_switch.enter_frames), 0U, 0U, 1024U },
    { "meter_exit_frames", IM_AE_CFG_U32,
      offsetof(im_ae_cfg_t, meter_switch.exit_frames), 0U, 0U, 1024U },
    { "meter_wait_action", IM_AE_CFG_WAIT_ACTION,
      offsetof(im_ae_cfg_t, meter_switch.wait_action), 0U, 0U, 1U },
    { "meter_rect_delay_frames", IM_AE_CFG_U32,
      offsetof(im_ae_cfg_t, meter_rect_delay_frames), 0U, 0U, 1024U },
    { "no_obj_edge_top_pct", IM_AE_CFG_U32,
      offsetof(im_ae_cfg_t, no_obj_edge.pct.ul_y_pct), 0U, 0U, 100U },
    { "no_obj_edge_bottom_pct", IM_AE_CFG_U32,
      offsetof(im_ae_cfg_t, no_obj_edge.pct.br_y_pct), 0U, 0U, 100U },
    { "no_obj_edge_left_pct", IM_AE_CFG_U32,
      offsetof(im_ae_cfg_t, no_obj_edge.pct.ul_x_pct), 0U, 0U, 100U },
    { "no_obj_edge_right_pct", IM_AE_CFG_U32,
      offsetof(im_ae_cfg_t, no_obj_edge.pct.br_x_pct), 0U, 0U, 100U },
};

/* [ae] keys with the light_ prefix. */
static const im_ae_cfg_key_t s_light_keys[] = {
    { "light_mode", IM_AE_CFG_LIGHT_MODE,
      offsetof(im_ae_light_policy_cfg_t, mode), 0U, 0U, 2U },
    { "light_inner_edge_top_pct", IM_AE_CFG_U32,
      offsetof(im_ae_light_policy_cfg_t, inner_edge.pct.ul_y_pct), 0U, 0U, 100U },
    { "light_inner_edge_bottom_pct", IM_AE_CFG_U32,
      offsetof(im_ae_light_policy_cfg_t, inner_edge.pct.br_y_pct), 0U, 0U, 100U },
    { "light_inner_edge_left_pct", IM_AE_CFG_U32,
      offsetof(im_ae_light_policy_cfg_t, inner_edge.pct.ul_x_pct), 0U, 0U, 100U },
    { "light_inner_edge_right_pct", IM_AE_CFG_U32,
      offsetof(im_ae_light_policy_cfg_t, inner_edge.pct.br_x_pct), 0U, 0U, 100U },
    { "light_highlight_cap_enable", IM_AE_CFG_BOOL,
      offsetof(im_ae_light_policy_cfg_t, highlight_cap_enable), 0U, 0U, 1U },
    { "light_ring_edge_top_pct", IM_AE_CFG_U32,
      offsetof(im_ae_light_policy_cfg_t, ring_edge.pct.ul_y_pct), 0U, 0U, 100U },
    { "light_ring_edge_bottom_pct", IM_AE_CFG_U32,
      offsetof(im_ae_light_policy_cfg_t, ring_edge.pct.br_y_pct), 0U, 0U, 100U },
    { "light_ring_edge_left_pct", IM_AE_CFG_U32,
      offsetof(im_ae_light_policy_cfg_t, ring_edge.pct.ul_x_pct), 0U, 0U, 100U },
    { "light_ring_edge_right_pct", IM_AE_CFG_U32,
      offsetof(im_ae_light_policy_cfg_t, ring_edge.pct.br_x_pct), 0U, 0U, 100U },
    { "light_sat_y_th", IM_AE_CFG_U8, offsetof(im_ae_light_policy_cfg_t, sat_y_th), 0U, 0U, 255U },
    { "light_ring_sat_ratio_l1_enter_x1000", IM_AE_CFG_U16,
      offsetof(im_ae_light_policy_cfg_t, ring_sat_ratio_l1_enter_x1000), 0U, 0U, 65535U },
    { "light_ring_sat_ratio_l1_exit_x1000", IM_AE_CFG_U16,
      offsetof(im_ae_light_policy_cfg_t, ring_sat_ratio_l1_exit_x1000), 0U, 0U, 65535U },
    { "light_ring_sat_ratio_l2_enter_x1000", IM_AE_CFG_U16,
      offsetof(im_ae_light_policy_cfg_t, ring_sat_ratio_l2_enter_x1000), 0U, 0U, 65535U },
    { "light_ring_sat_ratio_l2_exit_x1000", IM_AE_CFG_U16,
      offsetof(im_ae_light_policy_cfg_t, ring_sat_ratio_l2_exit_x1000), 0U, 0U, 65535U },
    { "light_ring_sat_ratio_l3_enter_x1000", IM_AE_CFG_U16,
      offsetof(im_ae_light_policy_cfg_t, ring_sat_ratio_l3_enter_x1000), 0U, 0U, 65535U },
    { "light_ring_sat_ratio_l3_exit_x1000", IM_AE_CFG_U16,
      offsetof(im_ae_light_policy_cfg_t, ring_sat_ratio_l3_exit_x1000), 0U, 0U, 65535U },
    { "light_target_cap_delta_l1", IM_AE_CFG_U8,
      offsetof(im_ae_light_policy_cfg_t, target_cap_delta_l1), 0U, 0U, 255U },
    { "light_target_cap_delta_l2", IM_AE_CFG_U8,
      offsetof(im_ae_light_policy_cfg_t, target_cap_delta_l2), 0U, 0U, 255U },
    { "light_target_cap_delta_l3", IM_AE_CFG_U8,
      offsetof(im_ae_light_policy_cfg_t, target_cap_delta_l3), 0U, 0U, 255U },
    { "light_highlight_cap_enter_min_cur_value", IM_AE_CFG_U8,
      offsetof(im_ae_light_policy_cfg_t, highlight_cap_enter_min_cur_value), 0U, 0U, 255U },
    { "light_highlight_cap_exit_min_cur_value", IM_AE_CFG_U8,
      offsetof(im_ae_light_policy_cfg_t, highlight_cap_exit_min_cur_value), 0U, 0U, 255U },
    { "light_cap_exit_confirm_frames", IM_AE_CFG_U8,
      offsetof(im_ae_light_policy_cfg_t, cap_exit_confirm_frames), 0U, 0U, 255U },
    { "light_cap_release_hold_frames", IM_AE_CFG_U8,
      offsetof(im_ae_light_policy_cfg_t, cap_release_hold_frames), 0U, 0U, 255U },
    { "light_low_light_floor_enable", IM_AE_CFG_BOOL,
      offsetof(im_ae_light_policy_cfg_t, low_light_floor_enable), 0U, 0U, 1U },
    { "light_dark_y_th", IM_AE_CFG_U8, offsetof(im_ae_light_policy_cfg_t, dark_y_th), 0U, 0U, 255U },
    { "light_dark_ratio_th_x1000", IM_AE_CFG_U16,
      offsetof(im_ae_light_policy_cfg_t, dark_ratio_th_x1000), 0U, 0U, 65535U },
    { "light_target_floor", IM_AE_CFG_U8,
      offsetof(im_ae_light_policy_cfg_t, target_floor), 0U, 0U, 255U },
    { "light_low_light_ag_hold_enable", IM_AE_CFG_BOOL,
      offsetof(im_ae_light_policy_cfg_t, low_light_ag_hold_enable), 0U, 0U, 1U },
    { "light_low_light_ag_hold_enter", IM_AE_CFG_U32,
      offsetof(im_ae_light_policy_cfg_t, low_light_ag_hold_enter), 0U, 0U, 1000000U },
    { "light_low_light_ag_hold_exit", IM_AE_CFG_U32,
      offsetof(im_ae_light_policy_cfg_t, low_light_ag_hold_exit), 0U, 0U, 1000000U },
    { "light_scene_exit_hold_enable", IM_AE_CFG_BOOL,
      offsetof(im_ae_light_policy_cfg_t, scene_exit_hold_enable), 0U, 0U, 1U },
    { "light_scene_exit_hold_frames", IM_AE_CFG_U8,
      offsetof(im_ae_light_policy_cfg_t, scene_exit_hold_frames), 0U, 0U, 255U },
    { "light_scene_mask", IM_AE_CFG_SCENE_MASK,
      offsetof(im_ae_light_policy_cfg_t, scene_enabled), 0U, 1U, IM_AE_CFG_SCENE_MASK_ALL },
    { "light_backlight_ring_inner_min_x1000", IM_AE_CFG_U32,
      offsetof(im_ae_light_policy_cfg_t, backlight_ring_inner_min_x1000), 0U, 0U, 1000000U },
    { "light_frontlight_ring_inner_max_x1000", IM_AE_CFG_U32,
      offsetof(im_ae_light_policy_cfg_t, frontlight_ring_inner_max_x1000), 0U, 0U, 1000000U },
    { "light_backlight_cap_enter_min_cur_value", IM_AE_CFG_U8,
      offsetof(im_ae_light_policy_cfg_t, backlight_cap_enter_min_cur_value), 0U, 0U, 255U },
    { "light_backlight_cap_exit_min_cur_value", IM_AE_CFG_U8,
      offsetof(im_ae_light_policy_cfg_t, backlight_cap_exit_min_cur_value), 0U, 0U, 255U },
    { "light_backlight_target_max", IM_AE_CFG_U8,
      offsetof(im_ae_light_policy_cfg_t, backlight_target_max), 0U, 0U, 255U },
    { "light_frontlight_target_cap_delta", IM_AE_CFG_U8,
      offsetof(im_ae_light_policy_cfg_t, frontlight_target_cap_delta), 0U, 0U, 255U },
    { "light_no_obj_ring_sat_ratio_x1000", IM_AE_CFG_U16,
      offsetof(im_ae_light_policy_cfg_t, no_obj_ring_sat_ratio_x1000), 0U, 0U, 65535U },
};

typedef struct {
    im_ae_cfg_t *cfg;
    im_ae_light_policy_cfg_t *light;
    im_ae_sensor_cfg_t *sensor;
    unsigned char seen_sensor[IM_AE_CFG_COUNT(s_sensor_keys)];
    unsigned char seen_ae[IM_AE_CFG_COUNT(s_ae_keys)];
    unsigned char seen_light[IM_AE_CFG_COUNT(s_light_keys)];
    unsigned int unknown;
    unsigned int invalid;
} im_ae_cfg_state_t;

static const im_ae_cfg_t *im_ae_cfg_base_table(int sensor_id)
{
    return (sensor_id == 0) ? &s_default_cfg_hw : &s_default_cfg_soft;
}

void im_ae_cfg_default(int sensor_id, im_ae_cfg_t *out)
{
    *out = *im_ae_cfg_base_table(sensor_id);
    out->light_policy = s_default_light_policy_cfg;
    out->sensor = s_default_sensor_cfg;
}

void im_ae_cfg_sensor_default(im_ae_sensor_cfg_t *out)
{
    *out = s_default_sensor_cfg;
}

/* True when at least one edge carries a percentage, i.e. the rect changes at all. */
static bool im_ae_cfg_edge_configured(const im_ae_rect_pct_t *pct)
{
    return pct->ul_x_pct != 0U || pct->ul_y_pct != 0U ||
           pct->br_x_pct != 0U || pct->br_y_pct != 0U;
}

bool im_ae_cfg_no_obj_edge_configured(const im_ae_cfg_t *cfg)
{
    return im_ae_cfg_edge_configured(&cfg->no_obj_edge.pct);
}

void im_ae_cfg_validate(int sensor_id, im_ae_cfg_t *cfg)
{
    const im_ae_cfg_t *base = im_ae_cfg_base_table(sensor_id);

    /* Only a code-side table can carry a mode no key can produce; rounding an unknown mode down
     * would silently run a policy the caller never asked for. */
    if (cfg->light_policy.mode > IM_AE_LIGHT_MODE_PROTECT_BY_LIGHT_TYPE) {
        IM_LOGE("[IM_AE][cfg] light policy mode invalid, using off");
        cfg->light_policy.mode = IM_AE_LIGHT_MODE_OFF;
    }

    /* The edge directions belong to the module: a caller-built table that changed one would
     * invert the rect it describes without any visible symptom, so it is restored instead of
     * trusted. A missing INI key cannot reach them, only a code-side table can. */
    if (cfg->no_obj_edge.dir != IM_AE_RECT_EDGE_IN) {
        IM_LOGE("[IM_AE][cfg] no_obj_edge direction invalid, using built-in default");
        cfg->no_obj_edge = base->no_obj_edge;
    }
    if (cfg->light_policy.inner_edge.dir != IM_AE_RECT_EDGE_IN) {
        IM_LOGE("[IM_AE][cfg] light policy inner_edge direction invalid, using built-in default");
        cfg->light_policy.inner_edge = s_default_light_policy_cfg.inner_edge;
    }
    if (cfg->light_policy.ring_edge.dir != IM_AE_RECT_EDGE_OUT) {
        IM_LOGE("[IM_AE][cfg] light policy ring_edge direction invalid, using built-in default");
        cfg->light_policy.ring_edge = s_default_light_policy_cfg.ring_edge;
    }

    /* The ring is ring_edge minus inner_edge; with both at zero it holds no pixel, and the
     * bright ratio stays 0, which silently disables the highlight cap and the light
     * classification rather than misbehaving visibly. */
    if (cfg->light_policy.mode != IM_AE_LIGHT_MODE_OFF &&
        !im_ae_cfg_edge_configured(&cfg->light_policy.inner_edge.pct) &&
        !im_ae_cfg_edge_configured(&cfg->light_policy.ring_edge.pct)) {
        IM_LOGE("[IM_AE][cfg] light policy inner and ring edge both zero, using built-in defaults");
        cfg->light_policy.inner_edge = s_default_light_policy_cfg.inner_edge;
        cfg->light_policy.ring_edge = s_default_light_policy_cfg.ring_edge;
    }

    /* The sensor table travels inside the caller table in this mode; the same cross-field
     * relations the INI loader enforces apply, and a broken table falls back as a whole. */
    if (!im_ae_cfg_validate_sensor(&cfg->sensor)) {
        IM_LOGE("[IM_AE][cfg] sensor=%d: sensor table rejected, using the built-in table",
                sensor_id);
        cfg->sensor = s_default_sensor_cfg;
    }
}

/* Trim leading and trailing blanks in place and return the new start. */
static char *im_ae_cfg_trim(char *text)
{
    char *end;

    while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n') {
        text++;
    }

    end = text + strlen(text);
    while (end > text) {
        char ch = end[-1];

        if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n') {
            break;
        }
        end--;
    }
    *end = '\0';

    return text;
}

/* Parse one unsigned decimal that has to consume the whole token. */
static bool im_ae_cfg_parse_u32(const char *text, unsigned int *value)
{
    char *end = NULL;
    unsigned long parsed;

    if (text == NULL || text[0] == '\0' || text[0] == '-') {
        return false;
    }

    parsed = strtoul(text, &end, 10);
    if (end == text || *end != '\0') {
        return false;
    }
#if ULONG_MAX > UINT_MAX
    if (parsed > UINT_MAX) {
        return false;
    }
#endif

    *value = (unsigned int)parsed;
    return true;
}

static bool im_ae_cfg_parse_bool(const char *text, unsigned int *value)
{
    if (strcmp(text, "enable") == 0) {
        *value = 1U;
        return true;
    }

    if (strcmp(text, "disable") == 0) {
        *value = 0U;
        return true;
    }

    return false;
}

static bool im_ae_cfg_parse_wait_action(const char *text, unsigned int *value)
{
    if (strcmp(text, "hold") == 0) {
        *value = (unsigned int)IM_AE_METER_WAIT_HOLD;
        return true;
    }

    if (strcmp(text, "keep_rect") == 0) {
        *value = (unsigned int)IM_AE_METER_WAIT_KEEP_RECT;
        return true;
    }

    return false;
}

/* Parse the light policy mode. One key carries both what the policy does and whether it judges
 * the light type, so a combination that has no meaning cannot be written. */
static bool im_ae_cfg_parse_light_mode(const char *text, unsigned int *value)
{
    if (strcmp(text, "off") == 0) {
        *value = (unsigned int)IM_AE_LIGHT_MODE_OFF;
        return true;
    }

    if (strcmp(text, "protect") == 0) {
        *value = (unsigned int)IM_AE_LIGHT_MODE_PROTECT;
        return true;
    }

    if (strcmp(text, "protect_by_light_type") == 0) {
        *value = (unsigned int)IM_AE_LIGHT_MODE_PROTECT_BY_LIGHT_TYPE;
        return true;
    }

    return false;
}

/* Parse a comma list of scene names into the light policy scene mask. */
static bool im_ae_cfg_parse_scene_mask(const char *text, unsigned int *value)
{
    char list[IM_AE_CFG_TEXT_MAX];
    char *cursor;
    size_t len = strlen(text);
    unsigned int mask = 0U;
    unsigned int count = 0U;

    if (len >= sizeof(list)) {
        return false;
    }
    memcpy(list, text, len + 1U);

    cursor = list;
    while (*cursor != '\0') {
        char *comma = strchr(cursor, ',');
        char *name;

        if (comma != NULL) {
            *comma = '\0';
        }

        name = im_ae_cfg_trim(cursor);
        if (strcmp(name, "normal") == 0) {
            mask |= IM_AE_CFG_SCENE_BIT(IM_AE_SCENE_NORMAL);
        } else if (strcmp(name, "low_light") == 0) {
            mask |= IM_AE_CFG_SCENE_BIT(IM_AE_SCENE_LOW_LIGHT);
        } else if (strcmp(name, "high_light") == 0) {
            mask |= IM_AE_CFG_SCENE_BIT(IM_AE_SCENE_HIGH_LIGHT);
        } else {
            return false;
        }
        count++;

        if (comma == NULL) {
            break;
        }
        cursor = comma + 1;
    }

    if (count == 0U) {
        return false;
    }

    *value = mask;
    return true;
}

/* Store one already validated scalar into its field. */
static void im_ae_cfg_store(const im_ae_cfg_key_t *entry, void *base, unsigned int value)
{
    void *field = (char *)base + entry->offset;

    switch (entry->type) {
    case IM_AE_CFG_U16:
        *(unsigned short *)field = (unsigned short)value;
        break;
    case IM_AE_CFG_U8:
        *(unsigned char *)field = (unsigned char)value;
        break;
    case IM_AE_CFG_BOOL:
        *(bool *)field = (value != 0U);
        break;
    case IM_AE_CFG_WAIT_ACTION:
        *(im_ae_meter_wait_action_t *)field = (im_ae_meter_wait_action_t)value;
        break;
    case IM_AE_CFG_LIGHT_MODE:
        *(im_ae_light_mode_t *)field = (im_ae_light_mode_t)value;
        break;
    case IM_AE_CFG_SCENE_MASK: {
        /* One flag per scene: the list names the scenes the light policy may act in. */
        bool *scene_enabled = field;
        unsigned int scene;

        for (scene = 0U; scene < IM_AE_SCENE_COUNT; scene++) {
            scene_enabled[scene] = (value & IM_AE_CFG_SCENE_BIT(scene)) != 0U;
        }
        break;
    }
    case IM_AE_CFG_U32:
    default:
        *(unsigned int *)field = value;
        break;
    }
}

/* Parse a fixed-length comma list and store it as one item. */
static bool im_ae_cfg_parse_u32_list(const im_ae_cfg_key_t *entry, void *base, const char *value)
{
    unsigned int parsed[IM_AE_CFG_LIST_MAX];
    char text[IM_AE_CFG_TEXT_MAX];
    char *cursor;
    size_t len = strlen(value);
    unsigned int count = 0U;

    if (len >= sizeof(text) || entry->count > IM_AE_CFG_LIST_MAX) {
        return false;
    }
    memcpy(text, value, len + 1U);

    cursor = text;
    while (*cursor != '\0') {
        char *comma = strchr(cursor, ',');
        char *item;
        unsigned int number;

        if (comma != NULL) {
            *comma = '\0';
        }

        item = im_ae_cfg_trim(cursor);
        if (!im_ae_cfg_parse_u32(item, &number)) {
            return false;
        }
        if (number < entry->min || number > entry->max) {
            return false;
        }
        if (count >= entry->count) {
            return false; /* More items than the field holds */
        }
        parsed[count++] = number;

        if (comma == NULL) {
            break;
        }
        cursor = comma + 1;
    }

    if (count != entry->count) {
        return false;
    }

    memcpy((char *)base + entry->offset, parsed, count * sizeof(parsed[0]));
    return true;
}

/* Convert one value according to its type, range-check it and store it. */
static bool im_ae_cfg_apply(const im_ae_cfg_key_t *entry, void *base, const char *value)
{
    unsigned int parsed = 0U;
    bool ok;

    if (entry->type == IM_AE_CFG_U32_LIST) {
        return im_ae_cfg_parse_u32_list(entry, base, value);
    }

    switch (entry->type) {
    case IM_AE_CFG_BOOL:
        ok = im_ae_cfg_parse_bool(value, &parsed);
        break;
    case IM_AE_CFG_WAIT_ACTION:
        ok = im_ae_cfg_parse_wait_action(value, &parsed);
        break;
    case IM_AE_CFG_LIGHT_MODE:
        ok = im_ae_cfg_parse_light_mode(value, &parsed);
        break;
    case IM_AE_CFG_SCENE_MASK:
        ok = im_ae_cfg_parse_scene_mask(value, &parsed);
        break;
    case IM_AE_CFG_U32:
    case IM_AE_CFG_U16:
    case IM_AE_CFG_U8:
    default:
        ok = im_ae_cfg_parse_u32(value, &parsed);
        break;
    }

    if (!ok || parsed < entry->min || parsed > entry->max) {
        return false;
    }

    if (entry->type == IM_AE_CFG_U8 && parsed > 0xFFU) {
        return false;
    }

    if (entry->type == IM_AE_CFG_U16 && parsed > 0xFFFFU) {
        return false;
    }

    im_ae_cfg_store(entry, base, parsed);
    return true;
}

static const im_ae_cfg_key_t *im_ae_cfg_find(const im_ae_cfg_key_t *table,
                                             unsigned int count, const char *key)
{
    unsigned int i;

    for (i = 0; i < count; i++) {
        if (strcmp(table[i].key, key) == 0) {
            return &table[i];
        }
    }

    return NULL;
}

static const char *im_ae_cfg_section_name(im_ae_ini_section_t section)
{
    return (section == IM_AE_INI_SECTION_SENSOR) ? "sensor" : "ae";
}

/*
 * Bind one parsed pair. An unknown key or an invalid value leaves the value already in
 * place and bumps the matching counter; a valid value overwrites its field immediately, so
 * a later duplicate key wins.
 */
static void im_ae_cfg_on_pair(void *user, im_ae_ini_section_t section,
                              const char *key, const char *value)
{
    im_ae_cfg_state_t *state = user;
    const im_ae_cfg_key_t *table;
    const im_ae_cfg_key_t *entry;
    unsigned int count;
    unsigned char *seen;
    void *base;

    if (section == IM_AE_INI_SECTION_SENSOR) {
        table = s_sensor_keys;
        count = IM_AE_CFG_COUNT(s_sensor_keys);
        seen = state->seen_sensor;
        base = state->sensor;
    } else if (strncmp(key, "light_", 6U) == 0) {
        table = s_light_keys;
        count = IM_AE_CFG_COUNT(s_light_keys);
        seen = state->seen_light;
        base = state->light;
    } else {
        table = s_ae_keys;
        count = IM_AE_CFG_COUNT(s_ae_keys);
        seen = state->seen_ae;
        base = state->cfg;
    }

    entry = im_ae_cfg_find(table, count, key);
    if (entry == NULL) {
        state->unknown++;
        IM_LOGW("[IM_AE][cfg] unknown key in [%s], ignored: %s",
                im_ae_cfg_section_name(section), key);
        return;
    }

    if (!im_ae_cfg_apply(entry, base, value)) {
        state->invalid++;
        IM_LOGW("[IM_AE][cfg] invalid value, keeping the current value: %s=%s", key, value);
        return;
    }

    seen[entry - table] = 1U;
}

/* Log every key the file did not mention and return how many were missing. */
static unsigned int im_ae_cfg_report_missing(const char *path, const char *section,
                                             const im_ae_cfg_key_t *table, unsigned int count,
                                             const unsigned char *seen)
{
    unsigned int missing = 0U;
    unsigned int i;

    /* The notice below is a debug dump, so on a build whose log level compiles it out these
     * three arguments are read nowhere else. Consume them to keep -Wextra quiet. */
    (void)path;
    (void)section;
    (void)table;

    for (i = 0; i < count; i++) {
        if (seen[i] == 0U) {
            missing++;
            IM_LOGD("[IM_AE][cfg] %s: missing key in [%s], keep the current value: %s",
                    path, section, table[i].key);
        }
    }

    return missing;
}

/*
 * Cross-field checks the per-key ranges cannot express. The lookup curves, the exposure
 * limits and the power-on triple are consumed as one table by the algorithm, so a table that
 * breaks one of these relations is discarded as a whole instead of being patched field by
 * field. Returns false and logs the first broken relation.
 */
static bool im_ae_cfg_validate_sensor(const im_ae_sensor_cfg_t *sensor)
{
    unsigned int count;
    unsigned int i;
    bool non_decreasing = true;
    bool non_increasing = true;

    /* The lookup interpolates between adjacent points, so a repeated or decreasing EV would
     * divide by zero or pick the wrong interval. */
    count = (unsigned int)(sizeof(sensor->ev_list) / sizeof(sensor->ev_list[0]));
    for (i = 1U; i < count; i++) {
        if (sensor->ev_list[i] <= sensor->ev_list[i - 1U]) {
            IM_LOGE("[IM_AE][cfg] ev_list is not strictly increasing at index %u: %u->%u",
                    i, sensor->ev_list[i - 1U], sensor->ev_list[i]);
            return false;
        }

        /* A target curve may rise or fall with EV, but not both: a zigzag makes the scene
         * target jump as the metered EV crosses a point. */
        if (sensor->at_list[i] > sensor->at_list[i - 1U]) {
            non_increasing = false;
        } else if (sensor->at_list[i] < sensor->at_list[i - 1U]) {
            non_decreasing = false;
        }
    }

    if (!non_decreasing && !non_increasing) {
        IM_LOGE("[IM_AE][cfg] at_list is not monotonic, the target curve is unusable");
        return false;
    }

    for (i = 0U; i < 3U; i++) {
        /* Every limit is used as a divisor or a bound, so a zero or an inverted pair would
         * either divide by zero or clamp the actuator to nothing. */
        if (sensor->exp_th[i] == 0U || sensor->exp_th[i + 3U] == 0U ||
            sensor->exp_th[i + 3U] > sensor->exp_th[i]) {
            IM_LOGE("[IM_AE][cfg] exp_th limit %u invalid: min=%u max=%u",
                    i, sensor->exp_th[i + 3U], sensor->exp_th[i]);
            return false;
        }

        /* The power-on triple is written to the sensor at init, before any metering can
         * correct it: a zero or over-limit entry would leave the sensor mis-exposed. */
        if (sensor->o_ae_exp[i] == 0U || sensor->o_ae_exp[i] > sensor->exp_th[i]) {
            IM_LOGE("[IM_AE][cfg] o_ae_exp[%u]=%u outside 1..%u",
                    i, sensor->o_ae_exp[i], sensor->exp_th[i]);
            return false;
        }
    }

    /* The in-target tolerance is subtracted from a target in the 0..256 luma domain; a value
     * above that domain would make the lower bound unreachable instead of tight. */
    if (sensor->stable_tol[2] > 256U || sensor->stable_tol[3] > 256U) {
        IM_LOGE("[IM_AE][cfg] stable_tol in-target tolerance %u/%u above 256",
                sensor->stable_tol[2], sensor->stable_tol[3]);
        return false;
    }

    return true;
}

void im_ae_cfg_load(const im_ae_cfg_load_param_t *param)
{
    im_ae_cfg_state_t state;
    im_ae_ini_status_t status;
    const char *source;
    unsigned int applied;
    unsigned int missing;
    unsigned int i;

    if (param == NULL || param->cfg == NULL || param->sensor_cfg == NULL) {
        return;
    }

    /* The caller seeds cfg with its own code-side policy; the INI overrides the keys it
     * carries. The sensor table has no caller layer, so it is seeded here. */
    im_ae_cfg_sensor_default(param->sensor_cfg);

    /* A buffer is the file's equivalent for a build with no filesystem: exactly one of the
     * two is used, and source only names the active one in the log lines. */
    if (param->buf != NULL && param->buf_size != 0U) {
        source = IM_AE_INI_SOURCE_FLASH;
    } else if (param->path != NULL && param->path[0] != '\0') {
        source = param->path;
    } else {
        IM_LOGW("[IM_AE][cfg] sensor=%d: no INI path, keeping the code-side tables",
                param->sensor_id);
        return;
    }

    memset(&state, 0, sizeof(state));
    state.cfg = param->cfg;
    state.light = &param->cfg->light_policy;
    state.sensor = param->sensor_cfg;

    if (param->buf != NULL && param->buf_size != 0U) {
        status = im_ae_ini_parse_buf(param->buf, param->buf_size, im_ae_cfg_on_pair, &state);
    } else {
        status = im_ae_ini_parse_file(param->path, im_ae_cfg_on_pair, &state);
    }
    if (status != IM_AE_INI_OK) {
        /* The instance asked for a tuning source and did not get it: the tables fall back to
         * the code-side defaults, which is a configuration defect worth seeing at the
         * default log level. A caller that deliberately runs without one passes no path and
         * is reported by the warning above. */
        IM_LOGE("[IM_AE][cfg] sensor=%d: cannot read %s (status %d), keeping the code-side tables",
                param->sensor_id, source, (int)status);
        return;
    }

    if (!im_ae_cfg_validate_sensor(param->sensor_cfg)) {
        /* The relations couple fields the per-key checks accepted one by one; the built-in
         * table is the only value set known to satisfy them. */
        IM_LOGE("[IM_AE][cfg] sensor=%d: %s rejected as a whole, using the built-in sensor table",
                param->sensor_id, source);
        *param->sensor_cfg = s_default_sensor_cfg;
    }

    missing = im_ae_cfg_report_missing(source, "sensor", s_sensor_keys,
                                       IM_AE_CFG_COUNT(s_sensor_keys), state.seen_sensor);
    missing += im_ae_cfg_report_missing(source, "ae", s_ae_keys,
                                        IM_AE_CFG_COUNT(s_ae_keys), state.seen_ae);
    missing += im_ae_cfg_report_missing(source, "ae", s_light_keys,
                                        IM_AE_CFG_COUNT(s_light_keys), state.seen_light);

    applied = 0U;
    for (i = 0; i < IM_AE_CFG_COUNT(s_sensor_keys); i++) {
        applied += state.seen_sensor[i];
    }
    for (i = 0; i < IM_AE_CFG_COUNT(s_ae_keys); i++) {
        applied += state.seen_ae[i];
    }
    for (i = 0; i < IM_AE_CFG_COUNT(s_light_keys); i++) {
        applied += state.seen_light[i];
    }

    IM_LOGD("[IM_AE][cfg] %s: applied=%u missing=%u unknown=%u invalid=%u",
            source, applied, missing, state.unknown, state.invalid);
}

im_ae_ini_status_t im_ae_cfg_save_sample_param(const char *path, const im_ae_cfg_t *cfg)
{
    char values[3][IM_AE_CFG_VALUE_TEXT_MAX];
    im_ae_ini_pair_t pairs[3];

    if (cfg == NULL) {
        return IM_AE_INI_ERR_PARAM;
    }

    /* Every field is written verbatim, including 0: the value comes from the configuration
     * in effect, not from a partial-update request, so there is nothing to keep. */
    snprintf(values[0], sizeof(values[0]), "%u", cfg->normal_th);
    snprintf(values[1], sizeof(values[1]), "%u", cfg->low_light_th);
    snprintf(values[2], sizeof(values[2]), "%u", cfg->high_light_th);

    pairs[0].key = IM_AE_CFG_KEY_NORMAL_TH;
    pairs[1].key = IM_AE_CFG_KEY_LOW_LIGHT_TH;
    pairs[2].key = IM_AE_CFG_KEY_HIGH_LIGHT_TH;

    pairs[0].value = values[0];
    pairs[1].value = values[1];
    pairs[2].value = values[2];

    return im_ae_ini_update_file(path, IM_AE_INI_SECTION_AE, pairs,
                                 IM_AE_CFG_COUNT(pairs), NULL);
}
