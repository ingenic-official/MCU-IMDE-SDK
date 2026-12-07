/*
 * AE algorithm core: statistics to exposure, for both AE paths.
 *
 * See im_ae_alg.h for the contract. The file holds the shared parameter tables both paths read
 * and the computation itself; the sensor table arrives through im_ae_input_t.sensor. It issues
 * no register access, acquires no statistics and never learns which path is calling: the
 * caller supplies all of that through im_ae_input_t.
 *
 * Dependency layer: common service (module-internal). Depends on the AE fixed-point math
 * library only.
 * Threading: not thread-safe. Each path drives one runtime from one task.
 */
#include "im_log.h"

#include "alg/im_ae_alg.h"
#include "alg/im_ae_fix_point.h"

/*
 * Linear interpolation at x on the segment (x1, y1) - (x2, y2).
 * Integer math; the division truncates. x1 == x2 returns y1 without dividing.
 */
static inline unsigned int im_ae_alg_intp_u32(unsigned int x, unsigned int x1, unsigned int x2,
                                              unsigned int y1, unsigned int y2)
{
    unsigned int x_span = 0;
    unsigned int y_span = 0;
    unsigned int delta = 0;

    if (x1 == x2) {
        return y1;
    }

    x_span = (x1 > x2) ? (x1 - x2) : (x2 - x1);
    y_span = (y1 > y2) ? (y1 - y2) : (y2 - y1);
    delta = y_span * ((x1 > x) ? (x1 - x) : (x - x1)) / x_span;

    return (y1 > y2) ? (y1 - delta) : (y1 + delta);
}

static const im_ae_flag_t s_im_ae_flag_default = {1, 0, 0, 0, 0, 1, 1};
static const unsigned int s_im_ae_stat_default[IM_AE_STAT_SIZE] = {
    66,  /* ae_target_o - current target */
    0,   /* ae_stable - stable state */
    128, /* zone_wmean - zone weighted mean */
    1,   /* ae_scene_en - scene type 0:normal 1:flare 2:bl */
    0    /* exp_max_cnt - exposure count */
};
static const unsigned int s_im_ae_reg_default[IM_AE_REG_SIZE] = {0};
static const unsigned int s_im_ae_wm_q_default[IM_AE_WM_Q_SIZE] = {
    128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128
};
static const unsigned int s_im_ae_ev_init_strict_default = 500;
static const unsigned int s_im_ae_ev_init_en_default = 0;

static const unsigned int s_ae_weight_scene_para[6] = {1, 1, 1, 64, 64, 1};

/* Scene detection of the hardware path. The pixel count thresholds live in the sensor table,
 * because they follow the frame size of the sensor. */
static const unsigned int s_scene_para[2] = {
    230, /* de_ovexp_th - overexposure threshold */
    30,  /* de_udexp_th - underexposure threshold */
};

static const unsigned int s_ae_point_pos = 10;

static const unsigned int s_exp_parameter[5] = {
    250, 10, /* alloc_ev_min_th, max_exp_cnt_th */

    /* AE speed control */
    1, 20, 0 /* ae_speed_normal, ae_speed_flicker, P_weight_en */
};

static const unsigned int s_ae_zone_weight[225] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1
};

static const unsigned int s_scene_roui_weight[225] = {
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 4, 0, 0, 0, 0, 0, 4, 8, 8, 8, 8,
    8, 8, 8, 4, 0, 0, 0, 0, 0, 0, 0, 4, 8, 8, 8,
    8, 8, 4, 4, 0, 0, 0, 0, 0, 0, 0, 4, 8, 8, 8,
    8, 6, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 6, 8,
    6, 6, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 6, 6,
    6, 6, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 6, 6,
    6, 5, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 5, 6,
    6, 5, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 5, 6,
    6, 5, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 5, 6,
    6, 5, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 5, 6,
    6, 5, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 5, 6
};

static const unsigned int s_scene_roi_weight[225] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 4, 8, 8, 8, 8, 8, 4, 0, 0, 0, 0,
    0, 0, 0, 4, 8, 8, 8, 8, 8, 8, 8, 4, 0, 0, 0,
    0, 0, 4, 4, 8, 8, 8, 8, 8, 8, 8, 4, 4, 0, 0,
    0, 2, 4, 8, 8, 8, 8, 8, 8, 8, 8, 8, 4, 2, 0,
    2, 2, 4, 8, 8, 8, 8, 8, 8, 8, 8, 8, 4, 2, 2,
    2, 2, 4, 8, 8, 8, 8, 8, 8, 8, 8, 8, 4, 2, 2,
    2, 3, 4, 8, 8, 8, 8, 8, 8, 8, 8, 8, 4, 3, 2,
    2, 3, 4, 8, 8, 8, 8, 8, 8, 8, 8, 8, 4, 3, 2,
    2, 3, 4, 8, 8, 8, 8, 8, 8, 8, 8, 8, 4, 3, 2,
    2, 3, 4, 8, 8, 8, 8, 8, 8, 8, 8, 8, 4, 3, 2,
    2, 3, 4, 8, 8, 8, 8, 8, 8, 8, 8, 8, 4, 3, 2
};

/* One entry per mains period: 100, 50, 33, 25, 20 and 16 Hz. The table length also bounds
 * the deflicker index sweep, so both sides use this constant instead of a bare number. */
#define IM_AE_FLICKER_TABLE_NUM 6U

/* Deflicker parameters */
static const unsigned int s_deflicker_para[3] = {
    0, /* deflicker_en - deflicker enable */
    1, /* min_exp_en - minimum exposure enable */
    20 /* min_exp_tolerate - minimum exposure tolerance */
};

void im_ae_alg_runtime_reset(im_ae_runtime_t *runtime,
                             const unsigned int result_default[IM_AE_RESULT_SIZE])
{
    int i;

    if (runtime == NULL || result_default == NULL) {
        return;
    }

    runtime->flag = s_im_ae_flag_default;
    for (i = 0; i < IM_AE_STAT_SIZE; i++) {
        runtime->stat[i] = s_im_ae_stat_default[i];
    }
    for (i = 0; i < IM_AE_REG_SIZE; i++) {
        runtime->reg[i] = s_im_ae_reg_default[i];
    }
    for (i = 0; i < IM_AE_WM_Q_SIZE; i++) {
        runtime->wm_q[i] = s_im_ae_wm_q_default[i];
    }
    for (i = 0; i < IM_AE_RESULT_SIZE; i++) {
        runtime->result[i] = result_default[i];
    }
    runtime->ev_init_strict = s_im_ae_ev_init_strict_default;
    runtime->ev_init_en = s_im_ae_ev_init_en_default;
    runtime->ftune_wmeans = 0;
}

bool im_ae_alg_manual_target_set(im_ae_runtime_t *runtime, unsigned int target)
{
    if (target > 256U) {
        return false;
    }

    if (runtime != NULL) {
        runtime->stat[0] = target;
        runtime->stat[1] = 0U;
        runtime->flag.is_trig_cal = 0U;
    }

    return true;
}

void im_ae_alg_wmean_reset(im_ae_runtime_t *runtime, im_ae_soft_runtime_t *soft,
                           unsigned int seed_wmean)
{
    unsigned int i;

    if (runtime == NULL || soft == NULL) {
        return;
    }

    if (seed_wmean < 1U) {
        seed_wmean = 1U;
    }

    /* Reset the software-AE metering history queue (wmean); the result registers are not
       modified and nothing is re-issued to hardware. */
    for (i = 0; i < IM_AE_WM_Q_SIZE; i++) {
        runtime->wm_q[i] = seed_wmean;
    }
    runtime->stat[1] = 0;
    runtime->stat[4] = 0;
    soft->valid = 0;
    soft->target = 0;
    soft->stable = 0;
    soft->last_stable_wmean = 0;
    soft->exp_max_cnt = 0;
}

/*
 * Exposure length in lines of the six common mains periods. One frame spans vts * fps
 * lines, so the line count that covers a period is that frame length divided by the
 * period in units of 1/fps. Kept local because deflicker only consumes it when enabled.
 * A frame rate of 0 means the path could not report one; the table then stays empty and
 * the caller drops the deflicker constraint instead of using a fabricated rate.
 */
static void im_ae_alg_flicker_lines(const im_ae_sensor_cfg_t *sensor, unsigned int frame_rate,
                                    unsigned int lines[IM_AE_FLICKER_TABLE_NUM])
{
    static const unsigned int period[IM_AE_FLICKER_TABLE_NUM] = {100, 50, 33, 25, 20, 16};
    unsigned long frame_lines;
    unsigned int i;

    frame_lines = (unsigned long)sensor->vts * (unsigned long)frame_rate;
    for (i = 0; i < IM_AE_FLICKER_TABLE_NUM; i++) {
        lines[i] = (frame_rate == 0U) ? 0U :
                   (unsigned int)((frame_lines + period[i] / 2U) / period[i]);
    }
}

bool im_ae_alg_deflicker_enabled(void)
{
    return s_deflicker_para[0] != 0U;
}

static void im_ae_alg_weight_scene(unsigned int *dark_weight_scene, unsigned int *sat_weight_scene,
                                   unsigned int ae_scene)
{
    switch (ae_scene) {
    case 0: /* normal */
        *dark_weight_scene = s_ae_weight_scene_para[0];
        *sat_weight_scene = s_ae_weight_scene_para[1];
        break;
    case 1: /* flare */
        *dark_weight_scene = s_ae_weight_scene_para[2];
        *sat_weight_scene = s_ae_weight_scene_para[3];
        break;
    case 2: /* bl */
        *dark_weight_scene = s_ae_weight_scene_para[4];
        *sat_weight_scene = s_ae_weight_scene_para[5];
        break;
    default:
        /* Out-of-range scene: keep the weights the caller initialized. */
        break;
    }
}

static void im_ae_alg_step_tune(const unsigned int *th_pct, unsigned int *tw_step_s,
                                unsigned int *tw_step_d, unsigned int ae_speed,
                                unsigned int ae_point_pos, unsigned int ae_point_pos_value)
{
    unsigned int sat_ratio = 0;
    unsigned int dark_ratio = 0;

    if ((th_pct[0] + *tw_step_s) <= ae_point_pos_value) /* (th_pct + tw_step_s:0.15) <= 1 */
        sat_ratio = th_pct[0];
    else
        sat_ratio = ae_point_pos_value - *tw_step_s;

    if ((th_pct[1] + *tw_step_d) <= ae_point_pos_value) /* (th_pct + tw_step_d:0.05) <= 1 */
        dark_ratio = th_pct[1];
    else
        dark_ratio = ae_point_pos_value - *tw_step_d;

    *tw_step_s = *tw_step_s +
                 im_ae_fix_point_div_32(ae_point_pos,
                                  im_ae_fix_point_mult3_32(ae_point_pos,
                                                     (unsigned int)ae_speed << ae_point_pos,
                                                     sat_ratio, sat_ratio),
                                  (unsigned int)128 << ae_point_pos);
    *tw_step_d = *tw_step_d +
                 im_ae_fix_point_div_32(ae_point_pos,
                                  im_ae_fix_point_mult3_32(ae_point_pos,
                                                     (unsigned int)ae_speed << ae_point_pos,
                                                     dark_ratio, dark_ratio),
                                  (unsigned int)128 << ae_point_pos);
}

static unsigned int im_ae_alg_target_lookup(unsigned int ev_in, const unsigned int *ev_list,
                                            const unsigned int *at_list,
                                            unsigned int ae_point_pos)
{
    unsigned int i = 0, lum_num = 0;
    unsigned int ae_target = 128;

    if (ev_in <= ((unsigned long)ev_list[0] << ae_point_pos)) {
        ae_target = at_list[0];
    } else if (ev_in >= ((unsigned long)ev_list[9] << ae_point_pos)) {
        ae_target = at_list[9];
    } else {
        for (i = 0; i < 9; i++) {
            if ((((unsigned long)ev_list[i] << ae_point_pos) <= ev_in) &&
                (((unsigned long)ev_list[i + 1] << ae_point_pos) >= ev_in)) {
                lum_num = i;
                break;
            }
        }

        ae_target = im_ae_alg_intp_u32((ev_in >> ae_point_pos), (unsigned int)(ev_list[lum_num]),
                                       (unsigned int)(ev_list[lum_num + 1]),
                                       (unsigned int)(at_list[lum_num]),
                                       (unsigned int)(at_list[lum_num + 1]));
    }

    return ae_target;
}

static int im_ae_alg_pixel_weight(unsigned int ae_point_pos, unsigned int zone_cnt,
                                  unsigned int zone_p_cnt, unsigned int ds_th)
{
    unsigned int p_weight = 1;
    unsigned int log2 = 0;

    if (zone_cnt == 0) {
        p_weight = 0;
    } else {

        log2 = im_ae_fix_point_div_32(ae_point_pos, (unsigned int)(ds_th * zone_p_cnt) << ae_point_pos,
                                (unsigned int)zone_cnt << ae_point_pos); /* log2_x 22.10 */
        log2 = im_ae_fix_point_log2_fixed_to_fixed(log2, ae_point_pos, ae_point_pos); /* log2_y 22.10 */
        p_weight = im_ae_fix_point_div_32(
            ae_point_pos,
            im_ae_fix_point_mult2_32(ae_point_pos, (unsigned int)zone_cnt << ae_point_pos, log2),
            (unsigned int)zone_p_cnt << ae_point_pos);
    }

    return p_weight;
}

static void im_ae_alg_weight_mean(const im_ae_input_t *in, im_ae_runtime_t *runtime,
                                  unsigned int dark_weight, unsigned int sat_weight,
                                  unsigned int *zone_wmean, unsigned int *th_pct,
                                  unsigned int *pic_ysum, unsigned int *scene_roi_wmean,
                                  unsigned int *scene_roui_wmean)
{
    const unsigned int *dark_sum = in->zone_dark_sum;
    const unsigned int *mid_sum = in->zone_mid_sum;
    const unsigned int *sat_sum = in->zone_sat_sum;
    const unsigned int *dark_cnt = in->zone_dark_cnt;
    const unsigned int *sat_cnt = in->zone_sat_cnt;
    const unsigned int *ae_zone_weight = s_ae_zone_weight;
    const unsigned int *exp_parameter = s_exp_parameter;
    unsigned int *ae_stat = runtime->stat;
    const unsigned int *scene_roui_weight = s_scene_roui_weight;
    const unsigned int *scene_roi_weight = s_scene_roi_weight;
    unsigned int ae_point_pos = s_ae_point_pos;

    unsigned int h_zone = in->h_zone_num;
    unsigned int v_zone = in->v_zone_num;
    unsigned int dark_th = in->dark_threshold;
    unsigned int sat_th = in->saturation_threshold;

    unsigned int zone_sum = 0;
    unsigned int zone_ps_cnt = 0;
    unsigned int zone_pd_cnt = 0;
    unsigned int zone_pm_cnt = 0;
    unsigned int zone_p_cnt = 0;

    unsigned int ps_sum = 0;
    unsigned int pd_sum = 0;
    unsigned int p_sum = 0;
    unsigned int y_sum = 0;
    unsigned int weight_sum = 0;

    unsigned int ae_stable = *(ae_stat + 1);
    unsigned int pd_weight = 1, pm_weight = 1, ps_weight = 1, p_weight = 1;

    unsigned int i = 0, j = 0;

    unsigned int scene_roi_sum = 0;
    unsigned int scene_roi_w_sum = 0;
    unsigned int scene_roui_sum = 0;
    unsigned int scene_roui_w_sum = 0;

    unsigned int zone_pixel_num = 0;
    unsigned int zone_gray_sum = 0;

    if (in->caps & IM_AE_CAP_ROI_METER) {
        unsigned int roi_d_sum = in->roi_dark_sum;
        unsigned int roi_m_sum = in->roi_mid_sum;
        unsigned int roi_s_sum = in->roi_sat_sum;
        unsigned int roi_d_cnt = in->roi_dark_cnt;
        unsigned int roi_s_cnt = in->roi_sat_cnt;

        zone_pixel_num = in->roi_pixel_num;
        zone_gray_sum = roi_d_sum + roi_m_sum + roi_s_sum;

        /*****************************************************************/

        *pic_ysum = (zone_pixel_num != 0U) ? zone_gray_sum / zone_pixel_num : 0U;
        if (*pic_ysum > 255U) {
            *pic_ysum = 255U;
        }

        /*****************************************************************/
        zone_ps_cnt = roi_s_cnt * sat_weight;
        zone_pd_cnt = roi_d_cnt * dark_weight;
        zone_pm_cnt = (roi_s_cnt + roi_d_cnt < zone_pixel_num) ?
                      zone_pixel_num - (roi_s_cnt + roi_d_cnt) :
                      0U;
        zone_p_cnt = zone_pd_cnt + zone_pm_cnt + zone_ps_cnt;
        zone_sum = roi_d_sum * dark_weight + roi_m_sum + roi_s_sum * sat_weight;

        ps_sum = zone_ps_cnt;
        pd_sum = zone_pd_cnt;
        p_sum = zone_p_cnt;

        /**********************************************/
        if (exp_parameter[4] == 0 || ae_stable == 1) {
            p_weight = 1;
        } else {
            pd_weight = im_ae_alg_pixel_weight(ae_point_pos, zone_pd_cnt, zone_p_cnt, dark_th + 1);
            pm_weight =
                im_ae_alg_pixel_weight(ae_point_pos, zone_pm_cnt, zone_p_cnt, sat_th - dark_th - 1);
            ps_weight = im_ae_alg_pixel_weight(ae_point_pos, zone_ps_cnt, zone_p_cnt,
                                               255 - sat_th + 1);
            p_weight = pd_weight + pm_weight + ps_weight;
            p_weight = ((im_ae_fix_point_mult2_32(ae_point_pos, p_weight, p_weight)) >>
                       ae_point_pos) / 4 + 1;
        }
        /*******************************************/
        y_sum = zone_sum * (*ae_zone_weight) * p_weight;
        weight_sum = zone_p_cnt * (*ae_zone_weight) * p_weight;

    } else {
        for (i = 0; i < v_zone; i++) {
            for (j = 0; j < h_zone; j++) {
                /*****************************************************************/
                zone_pixel_num = in->v_zone_pixel_num[i] * in->h_zone_pixel_num[j];
                zone_gray_sum = dark_sum[i * h_zone + j] + mid_sum[i * h_zone + j] +
                                sat_sum[i * h_zone + j];
                *pic_ysum = *pic_ysum + zone_gray_sum / zone_pixel_num;

                /*****************************************************************/
                scene_roi_sum = scene_roi_sum + zone_gray_sum * scene_roi_weight[i * h_zone + j];
                scene_roi_w_sum = scene_roi_w_sum + zone_pixel_num *
                                  scene_roi_weight[i * h_zone + j];
                scene_roui_sum = scene_roui_sum + zone_gray_sum * scene_roui_weight[i * h_zone + j];
                scene_roui_w_sum = scene_roui_w_sum + zone_pixel_num *
                                   scene_roui_weight[i * h_zone + j];

                /*****************************************************************/
                zone_ps_cnt = sat_cnt[i * h_zone + j] * sat_weight;
                zone_pd_cnt = dark_cnt[i * h_zone + j] * dark_weight;
                zone_pm_cnt = sat_cnt[i * h_zone + j] + dark_cnt[i * h_zone + j];
                zone_pm_cnt = (zone_pm_cnt < zone_pixel_num) ? zone_pixel_num - zone_pm_cnt : 0U;
                zone_p_cnt = zone_pd_cnt + zone_pm_cnt + zone_ps_cnt;
                zone_sum = dark_sum[i * h_zone + j] * dark_weight + mid_sum[i * h_zone + j] +
                           sat_sum[i * h_zone + j] * sat_weight;
                ps_sum = zone_ps_cnt + ps_sum;
                pd_sum = zone_pd_cnt + pd_sum;
                p_sum = zone_p_cnt + p_sum;
                /**********************************************/
                if (exp_parameter[4] == 0 || ae_stable == 1) {
                    p_weight = 1;
                } else {
                    pd_weight = im_ae_alg_pixel_weight(ae_point_pos, zone_pd_cnt, zone_p_cnt,
                                                       dark_th + 1);
                    pm_weight = im_ae_alg_pixel_weight(ae_point_pos, zone_pm_cnt, zone_p_cnt,
                                                       sat_th - dark_th - 1);
                    ps_weight = im_ae_alg_pixel_weight(ae_point_pos, zone_ps_cnt, zone_p_cnt,
                                                       255 - sat_th + 1);
                    p_weight = pd_weight + pm_weight + ps_weight;
                    p_weight =
                        ((im_ae_fix_point_mult2_32(ae_point_pos, p_weight, p_weight)) >> ae_point_pos)
                        / 4 + 1;
                }
                /*******************************************/
                y_sum = y_sum + zone_sum * ae_zone_weight[i * h_zone + j] * p_weight;
                weight_sum = weight_sum + zone_p_cnt * ae_zone_weight[i * h_zone + j] * p_weight;
            }
        }

        *scene_roi_wmean = scene_roi_sum / scene_roi_w_sum;
        *scene_roui_wmean = scene_roui_sum / scene_roui_w_sum;
    }
    /* The weighted mean is the value the exposure step acts on, so a statistic that cannot be
     * represented (counters over a window larger than the declared one, or no weight at all)
     * must not reach it. A luma mean above 255 is not representable either. */
    *zone_wmean = (weight_sum != 0U) ? y_sum / weight_sum : 0U;
    if (*zone_wmean > 255U) {
        *zone_wmean = 255U;
    }
    if (*zone_wmean <= 0)
        *zone_wmean = 1;
    th_pct[0] = im_ae_fix_point_div_32(ae_point_pos, (unsigned int)ps_sum << ae_point_pos,
                                 (unsigned int)p_sum << ae_point_pos);
    th_pct[1] = im_ae_fix_point_div_32(ae_point_pos, (unsigned int)pd_sum << ae_point_pos,
                                 (unsigned int)p_sum << ae_point_pos);
}

/* Dump the per-frame hardware-AE statistics, EV computation and final exposure parameters,
   to help locate metering and gain anomalies. The weights are the ones the metered value was
   actually formed with, so a weight that does not fit the metered window is visible here
   instead of having to be recovered from the raw sums. The trailing fields carry the identity
   of the metering block the statistics came from and the raw ROI sums and counts, so a metered
   value can be tied to the frame and the exposure it was measured under. */
static void im_ae_alg_log_hw_state(const im_ae_input_t *in,
                                   unsigned int zone_wmean,
                                   unsigned int zone_wmean_sm,
                                   unsigned int target,
                                   unsigned int target_o,
                                   unsigned int k1,
                                   unsigned long k2,
                                   unsigned long k4,
                                   unsigned long ev_o,
                                   unsigned long ev,
                                   unsigned int exp_o,
                                   unsigned int ag_o,
                                   unsigned int dg_o,
                                   unsigned int exp_t,
                                   unsigned int ag,
                                   unsigned int dg,
                                   unsigned int max_it,
                                   unsigned int max_ag,
                                   unsigned int max_dg,
                                   unsigned int exp_max,
                                   unsigned int exp_max_cnt,
                                   unsigned int ae_stable,
                                   unsigned int dark_weight,
                                   unsigned int sat_weight)
{
#if defined(CONFIG_IMAE_ENABLE_DEBUG)
    IM_LOGI("[HW_AE] wm:%u sm:%u target:%u target_o:%u k1:%u k2:%lu k4:%lu "
            "ev_o:%lu ev:%lu exp_o:%u ag_o:%u dg_o:%u exp:%u ag:%u dg:%u "
            "max_exp:%u max_ag:%u max_dg:%u exp_max:%u exp_max_cnt:%u "
            "stable:%u wgt:%u/%u roi:%u(%d,%d)-(%d,%d) "
            "block:%u mstamp:%u/%u/%u rsum:%u/%u/%u rcnt:%u/%u pnum:%u", zone_wmean, zone_wmean_sm, target, target_o,
            k1, k2, k4, ev_o, ev, exp_o, ag_o, dg_o, exp_t, ag, dg, max_it, max_ag, max_dg, exp_max, exp_max_cnt,
            ae_stable, dark_weight, sat_weight, (in->caps & IM_AE_CAP_ROI_METER) ? 1U : 0U, in->roi_x1, in->roi_y1,
            in->roi_x2, in->roi_y2, in->stat_block_seq, in->stat_exp, in->stat_ag, in->stat_dg, in->roi_dark_sum,
            in->roi_mid_sum, in->roi_sat_sum, in->roi_dark_cnt, in->roi_sat_cnt, in->roi_pixel_num);
#else
    /* Dumps are compiled out; consume the arguments so -Wextra stays quiet. */
    (void)in, (void)zone_wmean, (void)zone_wmean_sm, (void)target, (void)target_o, (void)k1,
        (void)k2, (void)k4, (void)ev_o, (void)ev, (void)exp_o, (void)ag_o, (void)dg_o, (void)exp_t,
        (void)ag, (void)dg, (void)max_it, (void)max_ag, (void)max_dg, (void)exp_max,
        (void)exp_max_cnt, (void)ae_stable, (void)dark_weight, (void)sat_weight;
#endif
}

static void im_ae_alg_tune_hw(const im_ae_input_t *in, im_ae_runtime_t *runtime,
                              unsigned int zone_wmean,
                              const unsigned int *th_pct, unsigned int ovexp_sum,
                              unsigned int de_ovexp_num, unsigned int udexp_sum,
                              unsigned int de_udexp_num, unsigned int scene_roi_wmean,
                              unsigned int scene_roui_wmean, unsigned int dark_weight,
                              unsigned int sat_weight)
{
    im_ae_flag_t *ae_flag = &runtime->flag;
    const im_ae_sensor_cfg_t *sensor = in->sensor;
    const unsigned int *exp_parameter = s_exp_parameter;
    const unsigned int *ev_list_ir = sensor->ev_list;
    const unsigned int *at_list_ir = sensor->at_list;
    unsigned int *ae_result = runtime->result;
    unsigned int *ae_reg = runtime->reg;
    unsigned int *ae_stat = runtime->stat;
    unsigned int *ae_wm_q = runtime->wm_q;

    unsigned int backlight_up_pct = sensor->scene_mode_th[0];   /*(2.5*2^10) */
    unsigned int backlight_down_pct = sensor->scene_mode_th[1]; /*(2.5*2^10) */
    unsigned int flare_up_pct = sensor->scene_mode_th[2];       /*(2.5*2^10) */
    unsigned int flare_down_pct = sensor->scene_mode_th[3];     /*(2.5*2^10) */

    unsigned int in_stable_tol_d = sensor->stable_tol[2];
    unsigned int in_stable_tol_s = sensor->stable_tol[3];

    unsigned int tw_step_s = sensor->ev_step[0];
    unsigned int tw_step_d = sensor->ev_step[1];
    unsigned int min_step = sensor->ev_step[2];
    unsigned int slow_th_d = sensor->ev_step[3];
    unsigned int slow_th_s = sensor->ev_step[4];

    /* Deflicker holds the exposure to a minimum derived from the frame rate, so a path that
     * could not report one loses the constraint instead of acting on a guess. */
    unsigned int deflicker = (in->frame_rate == 0U) ? 0U : s_deflicker_para[0];
    unsigned int sub_df = s_deflicker_para[1];
    unsigned int sub_df_tol = s_deflicker_para[2];
    unsigned int flicker_t[IM_AE_FLICKER_TABLE_NUM];
    /* Highest valid flicker-table index; the sweep below walks down from here. */
    unsigned int max_deflick = IM_AE_FLICKER_TABLE_NUM - 1U;

    unsigned int ae_point_pos = s_ae_point_pos;
    unsigned long ae_point_pos_value = (unsigned long)1 << ae_point_pos;

    unsigned int ae_target_o = *ae_stat;
    unsigned int ae_stable = 0;
    unsigned int ae_stable_old = 0;
    unsigned int ae_scene = 0; /* Scene of this frame: 0 normal, 1 flare, 2 backlight */
    unsigned int ae_scene_old = *(ae_stat + 3);
    unsigned int exp_max_cnt = *(ae_stat + 4);
    unsigned int exp_max = 0;

    unsigned int ae_target = 0;
    unsigned int exp_t = 0;
    unsigned int ag = 0;
    unsigned int dg = 0;
    unsigned int zone_wmean_sm = 0;
    unsigned int zone_wmean_sm_weight = 0;

    unsigned int exp_t_o = ae_result[0];
    unsigned int ag_o = ae_result[1];
    unsigned int dg_o = ae_result[2];
    unsigned long ev_o = im_ae_fix_point_mult3_64(ae_point_pos, (unsigned long)ag_o, (unsigned long)dg_o,
                                            (unsigned long)exp_t_o << ae_point_pos);
    unsigned long ev = 0, min_ev = 0, extra_ev = 0;
    unsigned int extra_max_it = 0, extra_max_ag = 0, extra_max_dg = 0, extra_flicker_t = 0;
    unsigned int extra_alloc_ev_min_th = 0;
    unsigned int alloc_ev_min_th = exp_parameter[0];

    unsigned int max_it = sensor->exp_th[0];
    unsigned int max_ag = sensor->exp_th[1];
    unsigned int max_dg = sensor->exp_th[2];
    unsigned int min_it = sensor->exp_th[3];
    unsigned int min_ag = sensor->exp_th[4];
    unsigned int min_dg = sensor->exp_th[5];

    unsigned int i = 0;
    unsigned int k1 = 0;
    unsigned long k2 = 0;
    unsigned long k4 = 0;
    uint64_t k4_base = (uint64_t)ae_point_pos_value << ae_point_pos; /* EV adjustment baseline */
    uint64_t k4_decrease = 0; /* ratio decrement computed by the darken path */
    unsigned long ev_n = 0;

    unsigned int mean_mode = exp_parameter[1];
    int ae_speed = 0;
    int ae_speed_normal = exp_parameter[2];
    int ae_speed_flicker = exp_parameter[3];

    unsigned int ev_list[10], at_list[10];

    im_ae_alg_flicker_lines(sensor, in->frame_rate, flicker_t);

    { /* Brightness-weighted image: smooth the metered value over recent frames. */
        for (i = 0; i < 10; i++) {
            ev_list[i] = ev_list_ir[i];
            at_list[i] = at_list_ir[i];
        }
        for (i = 0; i < 14; i++) {
            *(ae_wm_q + i) = *(ae_wm_q + i + 1);
        }
        *(ae_wm_q + 14) = zone_wmean;

        if (ae_flag->is_long_first_frame == 1) {
            runtime->ftune_wmeans = 1;
        }
        if (ae_stable == 1) {
            runtime->ftune_wmeans = 0;
        }

        if (runtime->ftune_wmeans == 1) {
            zone_wmean_sm = zone_wmean;
            ae_speed = 1;
        } else {
            if (mean_mode > 15)
                mean_mode = 15;
            else if (mean_mode < 1)
                mean_mode = 1;
            for (i = 15 - mean_mode; i < 15; i++) {
                zone_wmean_sm += ((*(ae_wm_q + i)) * (i + 1));
                zone_wmean_sm_weight += (i + 1);
            }
            zone_wmean_sm = zone_wmean_sm / zone_wmean_sm_weight;
        }
        if (zone_wmean_sm < 1) {
            zone_wmean_sm = 1;
        }
    }

    if (ae_flag->is_long_first_frame == 1) {
        if (runtime->ev_init_en == 1) {
            ev_o = runtime->ev_init_strict << ae_point_pos;
            runtime->ev_init_en = 0;
        }

        if (ae_flag->is_trig_cal == 1) {
            ae_target_o = im_ae_alg_target_lookup((unsigned int)ev_o, ev_list, at_list, ae_point_pos);
        } else {
            /* In manual mode use the configured value directly; do not look up the target list. */
            ae_target_o = in->target;
        }
    }

    k1 = im_ae_fix_point_div_32(ae_point_pos, (unsigned int)ae_target_o << ae_point_pos,
                          (unsigned int)zone_wmean_sm << ae_point_pos);
    ev_n = im_ae_fix_point_mult2_64(ae_point_pos, ev_o, (unsigned long)k1);
    ae_stable = 0;
    *(ae_stat + 1) = ae_stable;

    if (zone_wmean_sm >= ae_target_o - in_stable_tol_d &&
        zone_wmean_sm <= ae_target_o + in_stable_tol_s) {
        ev = ev_o;
        ae_target = ae_target_o;
        *ae_stat = ae_target_o;
    }
    if (zone_wmean_sm < ae_target_o - in_stable_tol_d ||
        zone_wmean_sm > ae_target_o + in_stable_tol_s || ae_flag->is_trig_set_param == 1) {
            ae_flag->is_trig_set_param = 0;
            if(ae_flag->is_trig_cal == 1) {
                ae_target = im_ae_alg_target_lookup((unsigned int)ev_n, ev_list, at_list, ae_point_pos);
            } else {
                ae_target = in->target;
            }
            *ae_stat = ae_target;
            if (ae_target > zone_wmean_sm) {
                k2 = im_ae_fix_point_div_32(ae_point_pos,
                                      (unsigned int)(ae_target - zone_wmean_sm) << ae_point_pos,
                                      (unsigned int)zone_wmean_sm << ae_point_pos);
            } else {
                k2 = im_ae_fix_point_div_32(ae_point_pos,
                                      (unsigned int)(zone_wmean_sm - ae_target) << ae_point_pos,
                                      (unsigned int)zone_wmean_sm << ae_point_pos);
            }

            if ((deflicker == 0 && ae_speed_normal > 0) ||
                (deflicker == 1 && ae_speed_flicker > 0)) {
                if (deflicker == 0) {
                    ae_speed = ae_speed_normal;
                } else {
                    ae_speed = ae_speed_flicker;
                }
                im_ae_alg_step_tune(th_pct, &tw_step_s, &tw_step_d, ae_speed, ae_point_pos,
                                    ae_point_pos_value);
            }

            if (ae_target > zone_wmean_sm) {
                if (k2 > slow_th_d) {
                    k4 = ((unsigned long)ae_point_pos_value << ae_point_pos) +
                         im_ae_fix_point_mult2_64(2 * ae_point_pos,
                                            (unsigned long)tw_step_d << ae_point_pos,
                                            (unsigned long)k2 << ae_point_pos);
                } else {
                    k4 = ((unsigned long)ae_point_pos_value << ae_point_pos) +
                         im_ae_fix_point_mult3_64(2 * ae_point_pos,
                                            (unsigned long)tw_step_d << ae_point_pos,
                                            (unsigned long)k2 << ae_point_pos,
                                            (unsigned long)k2 << ae_point_pos);
                }
            } else {
                if (-1 * k2 > -1 * slow_th_s) {
                    k4_decrease =
                        im_ae_fix_point_div_64(2 * ae_point_pos,
                                         im_ae_fix_point_mult3_64(2 * ae_point_pos,
                                                            (uint64_t)tw_step_s << ae_point_pos,
                                                            (uint64_t)k2 << ae_point_pos,
                                                            (uint64_t)k2 << ae_point_pos),
                                         (uint64_t)(ae_point_pos_value - k2) << ae_point_pos);
                } else {
                    k4_decrease = im_ae_fix_point_mult2_64(2 * ae_point_pos,
                                                     (unsigned long)tw_step_s << ae_point_pos,
                                                     (unsigned long)k2 << ae_point_pos);
                }

                if (k4_decrease >= k4_base) {
                    if (in->ev_limit_fall_x1000 != 0U) {
                        k4 = 0;
                    } else {
                        k4 = (unsigned long)k4_base;
                    }
#if defined(CONFIG_IMAE_ENABLE_DEBUG)
                    /* The decrease exceeded the available budget, so the step was clamped above. */
                    IM_LOGE("[AE] hw lower multiplier invalid"
                            " wm=%u sm=%u target=%u base=%llu decrease=%llu"
                            " fall_limit=%u k4=%lu", zone_wmean, zone_wmean_sm, ae_target, (unsigned long long)k4_base,
                            (unsigned long long)k4_decrease, in->ev_limit_fall_x1000, k4);
#endif
                } else {
                    k4 = (unsigned long)(k4_base - k4_decrease);
                }
            }
            if (k4 < ((unsigned long)ae_point_pos_value << ae_point_pos) +
                     ((unsigned long)min_step << ae_point_pos) &&
                k4 > ((unsigned long)ae_point_pos_value << ae_point_pos)) {
                k4 = ((unsigned long)ae_point_pos_value << ae_point_pos) +
                     ((unsigned long)min_step << ae_point_pos);

            } else if (k4 > ((unsigned long)ae_point_pos_value << ae_point_pos) -
                             ((unsigned long)min_step << ae_point_pos) &&
                       k4 < ((unsigned long)ae_point_pos_value << ae_point_pos)) {
                k4 = ((unsigned long)ae_point_pos_value << ae_point_pos) -
                     ((unsigned long)min_step << ae_point_pos);
            }
            ev = (im_ae_fix_point_mult2_64(ae_point_pos, k4 >> ae_point_pos, (unsigned long)ev_o));
            if (ev < ((unsigned int)1 << ae_point_pos)) {
                ev = (unsigned int)1 << ae_point_pos;
            }
    }

    if (in->ev_limit_rise_x1000 != 0U && ev > ev_o) {
        uint64_t max_ev = ((uint64_t)ev_o * in->ev_limit_rise_x1000) / 1000U;

        if (max_ev < (uint64_t)ev_o) {
            max_ev = (uint64_t)ev_o;
        }
        if (max_ev < (uint64_t)ev) {
            ev = (unsigned long)max_ev;
        }
    }
    if (in->ev_limit_fall_x1000 != 0U && ev < ev_o) {
        uint64_t min_limited_ev = ((uint64_t)ev_o * 1000U) / in->ev_limit_fall_x1000;

        if (min_limited_ev > (uint64_t)ev_o) {
            min_limited_ev = (uint64_t)ev_o;
        }
        if (ev < (unsigned long)min_limited_ev) {
            ev = (unsigned long)min_limited_ev;
        }
    }

    if (ev == ev_o) {
        exp_t = exp_t_o;
        ag = ag_o;
        dg = dg_o;
    } else {
        min_ev = im_ae_fix_point_mult2_32(ae_point_pos, min_ag, min_dg);
        if (ev <= im_ae_fix_point_mult2_32(ae_point_pos, min_ev, min_it << ae_point_pos)) {
            exp_t = min_it;
            ag = min_ag;
            dg = min_dg;
        } else {
            extra_ev = im_ae_fix_point_div_64(ae_point_pos, ev, min_ev);
            extra_max_it = (unsigned int)max_it << ae_point_pos;
            extra_max_ag = im_ae_fix_point_div_32(ae_point_pos, max_ag, min_ag);
            extra_max_dg = im_ae_fix_point_div_32(ae_point_pos, max_dg, min_dg);
            extra_alloc_ev_min_th =
                im_ae_fix_point_div_32(ae_point_pos, (unsigned int)alloc_ev_min_th, min_ev);
            extra_flicker_t = (unsigned int)flicker_t[0] << ae_point_pos;
            if (deflicker == 0 || extra_max_it < extra_flicker_t) {
                if (extra_ev <= extra_max_it) {
                    exp_t = (unsigned int)(extra_ev >> ae_point_pos) << ae_point_pos;
                    if (extra_ev <= extra_alloc_ev_min_th) {
                        ag = 1 << ae_point_pos;
                        dg = 1 << ae_point_pos;
                    } else {
                        ag = im_ae_fix_point_div_64(ae_point_pos, extra_ev, (unsigned long)exp_t);
                        if (ag <= extra_max_ag) {
                            dg = 1 << ae_point_pos;
                        } else if (ag <=
                                   im_ae_fix_point_mult2_32(ae_point_pos, extra_max_ag, extra_max_dg)) {
                            dg = im_ae_fix_point_div_32(ae_point_pos, ag, extra_max_ag);
                            ag = extra_max_ag;
                        } else {
                            ag = extra_max_ag;
                            dg = extra_max_dg;
                        }
                    }
                } else if (extra_ev <= im_ae_fix_point_mult2_32(ae_point_pos, (unsigned int)extra_max_it,
                                                          extra_max_ag)) {
                    exp_t = extra_max_it;
                    ag = im_ae_fix_point_div_64(ae_point_pos, extra_ev, (unsigned long)exp_t);
                    dg = 1 << ae_point_pos;
                } else if (extra_ev <= im_ae_fix_point_mult3_64(ae_point_pos, (unsigned long)extra_max_it,
                                                          (unsigned long)extra_max_ag,
                                                          (unsigned long)extra_max_dg)) {
                    exp_t = extra_max_it;
                    ag = extra_max_ag;
                    dg = im_ae_fix_point_div_64(
                        ae_point_pos, extra_ev,
                        (unsigned long)im_ae_fix_point_mult2_32(ae_point_pos, (unsigned int)exp_t,
                                                          extra_max_ag));
                } else {
                    exp_t = extra_max_it;
                    ag = extra_max_ag;
                    dg = extra_max_dg;
                    exp_max = 1;
                }

            } else if (deflicker == 1) {
                if (extra_ev < extra_flicker_t) {
                    if (0 == sub_df) {
                        exp_t = (unsigned int)(extra_ev >> ae_point_pos) << ae_point_pos;
                        ag = im_ae_fix_point_div_64(ae_point_pos, extra_ev, (unsigned long)exp_t);
                        if (ag <= extra_max_ag) {
                            dg = 1 << ae_point_pos;
                        } else if (ag <=
                                   im_ae_fix_point_mult2_32(ae_point_pos, extra_max_ag, extra_max_dg)) {
                            dg = im_ae_fix_point_div_32(ae_point_pos, ag, extra_max_ag);
                            ag = extra_max_ag;
                        } else {
                            ag = extra_max_ag;
                            dg = extra_max_dg;
                        }
                    } else if (1 == sub_df) {
                        exp_t = extra_flicker_t;
                        ag = 1 << ae_point_pos;
                        dg = 1 << ae_point_pos;
                    } else {
                        exp_t = im_ae_fix_point_mult2_32(
                            ae_point_pos, extra_flicker_t,
                            im_ae_fix_point_div_32(ae_point_pos, (unsigned int)sub_df_tol << ae_point_pos,
                                             (unsigned int)ae_target << ae_point_pos));
                        exp_t = (unsigned int)(exp_t >> ae_point_pos)
                                << ae_point_pos; /* exp_t: new min flicker_t */
                        if (exp_t >= extra_flicker_t) {
                            exp_t = extra_flicker_t;
                        }
                        if (exp_t <= extra_ev) {
                            exp_t = (unsigned int)(extra_ev >> ae_point_pos) << ae_point_pos;
                            ag = im_ae_fix_point_div_64(ae_point_pos, extra_ev, (unsigned long)exp_t);
                        } else {
                            ag = 1 << ae_point_pos;
                        }
                        dg = 1 << ae_point_pos;
                    }
                } else {
                    extra_flicker_t =
                        im_ae_fix_point_div_32(ae_point_pos,
                                         (unsigned int)flicker_t[max_deflick] << ae_point_pos,
                                         (unsigned int)min_it << ae_point_pos);
                    while (extra_max_it + ((unsigned int)20 << ae_point_pos) < extra_flicker_t) {
                        max_deflick--;
                        if (max_deflick < 1) {
                            max_deflick = 1;
                            break;
                        }
                        extra_flicker_t = (unsigned int)flicker_t[max_deflick] << ae_point_pos;
                    }
                    for (i = 1; i <= max_deflick; i++) {
                        extra_flicker_t = (unsigned int)flicker_t[i] << ae_point_pos;
                        if (extra_ev < extra_flicker_t) {
                            break;
                        }
                    }
                    /* expt */
                    exp_t = (unsigned int)flicker_t[i - 1] << ae_point_pos;
                    if (exp_t >= extra_max_it) {
                        exp_t = extra_max_it;
                    }
                    /* ag */
                    ag = im_ae_fix_point_div_64(ae_point_pos, extra_ev, (unsigned long)exp_t);
                    /* dg */
                    if (ag > extra_max_ag) {
                        dg = im_ae_fix_point_div_32(ae_point_pos, ag, extra_max_ag);
                        if (dg > extra_max_dg)
                            dg = extra_max_dg;
                        ag = extra_max_ag;
                        exp_max = 1;
                    } else {
                        dg = 1 << ae_point_pos;
                    }
                }
            }
            exp_t = exp_t >> ae_point_pos;
            ag = im_ae_fix_point_mult2_32(ae_point_pos, ag, min_ag);
            dg = im_ae_fix_point_mult2_32(ae_point_pos, dg, min_dg);
        }
    }

    if (!(in->caps & IM_AE_CAP_ROI_METER)) {
        if (ae_stable == 0) {
            if (ae_stable_old == 1) {
                ae_scene = ae_scene_old;
            } else {
                if (zone_wmean_sm < ae_target) {
                    if (udexp_sum > de_udexp_num) {
                        if ((scene_roi_wmean << ae_point_pos) >
                                im_ae_fix_point_mult2_32(ae_point_pos, scene_roui_wmean << ae_point_pos,
                                                   flare_up_pct) &&
                            scene_roi_wmean > 40) {
                            ae_scene = 2;
                        } else if (im_ae_fix_point_mult2_32(ae_point_pos, scene_roi_wmean << ae_point_pos,
                                                      backlight_up_pct) <
                                   (scene_roui_wmean << ae_point_pos) && scene_roui_wmean > 40) {
                            ae_scene = 1;
                        } else {
                            ae_scene = 0;
                        }
                    } else {
                        ae_scene = ae_scene_old;
                    }
                } else {
                    if (ovexp_sum > de_ovexp_num) {
                        if ((scene_roi_wmean << ae_point_pos) >
                            im_ae_fix_point_mult2_32(ae_point_pos, scene_roui_wmean << ae_point_pos,
                                               flare_down_pct)) {
                            ae_scene = 2;
                        } else if (im_ae_fix_point_mult2_32(ae_point_pos, scene_roi_wmean << ae_point_pos,
                                                      backlight_down_pct) <
                                   (scene_roui_wmean << ae_point_pos)) {
                            ae_scene = 1;
                        } else {
                            ae_scene = 0;
                        }
                    } else {
                        ae_scene = ae_scene_old;
                    }
                }
            }
        } else {
            ae_scene = ae_scene_old;
        }
        *(ae_stat + 3) = ae_scene;
    }
    if (exp_max == 1) {
        if (exp_max_cnt < 255) {
            exp_max_cnt = exp_max_cnt + 1;
        }
    } else {
        exp_max_cnt = 0;
    }
    ae_stable = 0;
    *(ae_stat + 1) = ae_stable;
    *(ae_stat + 4) = exp_max_cnt;

    /* Triple the backend writes this frame: exposure in lines, analog gain, digital gain. */
    *(ae_reg + 0) = exp_t;
    *(ae_reg + 1) = ag;
    *(ae_reg + 2) = dg;

    /* Same triple, carried into the next frame as its starting point. */
    *(ae_result + 0) = exp_t;
    *(ae_result + 1) = ag;
    *(ae_result + 2) = dg;
    *(ae_result + 3) = ae_stable;

    im_ae_alg_log_hw_state(in, zone_wmean, zone_wmean_sm, ae_target, ae_target_o, k1, k2,
                           k4, ev_o, ev, exp_t_o, ag_o, dg_o, exp_t, ag, dg, max_it, max_ag,
                           max_dg, exp_max, exp_max_cnt, ae_stable, dark_weight, sat_weight);
}

/* Probe for metering anomalies: the raw statistics the metered value was formed from, the
 * scene weights applied to them, and the exposure triple before and after this frame. The
 * [HW_AE] line reports the computed values; this line reports the counters behind them, so a
 * frame whose metered value disagrees with the measured luma can be traced to the raw sums,
 * the scene weight that multiplied them, or the histogram split. */
static void im_ae_alg_log_hw_input(const im_ae_input_t *in, unsigned int ymean,
                                   unsigned int zone_wmean, unsigned int sat_pct,
                                   unsigned int dark_pct, unsigned int ovexp_sum,
                                   unsigned int udexp_sum, unsigned int scene,
                                   unsigned int dark_weight, unsigned int sat_weight,
                                   const unsigned int result_before[IM_AE_RESULT_SIZE],
                                   const unsigned int *result_after)
{
#if defined(CONFIG_IMAE_ENABLE_DEBUG)
    unsigned int zone_num = in->h_zone_num * in->v_zone_num;
    unsigned int dark_sum_total = 0, mid_sum_total = 0, sat_sum_total = 0;
    unsigned int dark_cnt_total = 0, sat_cnt_total = 0;
    unsigned int i;

    for (i = 0; i < zone_num; i++) {
        dark_sum_total += in->zone_dark_sum[i];
        mid_sum_total += in->zone_mid_sum[i];
        sat_sum_total += in->zone_sat_sum[i];
        dark_cnt_total += in->zone_dark_cnt[i];
        sat_cnt_total += in->zone_sat_cnt[i];
    }

    IM_LOGI("[HW_AE][in] caps:%u scene:%u wgt:%u/%u wm:%u ymean:%u thpct:%u/%u "
            "ovexp:%u udexp:%u zn:%u zsum:%u/%u/%u zcnt:%u/%u "
            "roi:%u(%d,%d)-(%d,%d) rsum:%u/%u/%u rcnt:%u/%u pnum:%u "
            "target:%u res_o:%u/%u/%u/%u res:%u/%u/%u/%u",
            (unsigned int)in->caps, scene, dark_weight, sat_weight, zone_wmean, ymean,
            sat_pct, dark_pct, ovexp_sum, udexp_sum, zone_num, dark_sum_total, mid_sum_total, sat_sum_total,
            dark_cnt_total, sat_cnt_total, (in->caps & IM_AE_CAP_ROI_METER) ? 1U : 0U, in->roi_x1, in->roi_y1,
            in->roi_x2, in->roi_y2, in->roi_dark_sum, in->roi_mid_sum, in->roi_sat_sum, in->roi_dark_cnt,
            in->roi_sat_cnt, in->roi_pixel_num, in->target, result_before[0], result_before[1], result_before[2],
            result_before[3], result_after[0], result_after[1], result_after[2], result_after[3]);
#else
    /* Dumps are compiled out; consume the arguments so -Wextra stays quiet. */
    (void)in, (void)ymean, (void)zone_wmean, (void)sat_pct, (void)dark_pct, (void)ovexp_sum,
        (void)udexp_sum, (void)scene, (void)dark_weight, (void)sat_weight, (void)result_before,
        (void)result_after;
#endif
}

unsigned int *im_ae_alg_calc_hw(const im_ae_input_t *in, im_ae_runtime_t *runtime)
{
    unsigned int ae_scene = runtime->stat[3];
    unsigned int dark_weight_scene = 1;
    unsigned int sat_weight_scene = 1;

    unsigned int zone_wmean = 0;
    unsigned int scene_roi_wmean = 0;
    unsigned int scene_roui_wmean = 0;
    unsigned int pic_ysum = 0;
    unsigned int th_pct[2] = {0, 0};
    unsigned int ymean = 0;
    unsigned int zone_num = 0;
    unsigned int result_before[IM_AE_RESULT_SIZE];

    const im_ae_sensor_cfg_t *sensor = in->sensor;
    unsigned int scene_en = sensor->scene_en;
    unsigned int de_ovexp_th = s_scene_para[0];
    unsigned int de_udexp_th = s_scene_para[1];
    unsigned int de_ovexp_num = sensor->ovexp_num;
    unsigned int de_udexp_num = sensor->udexp_num;
    unsigned int ovexp_sum = 0;
    unsigned int udexp_sum = 0;

    unsigned int i;
    const unsigned int *ae_hist_array = in->histogram;
    unsigned int *ae_result = runtime->result;

    /* The scene weights say how the zone grid splits between dark, mid and saturated pixels,
     * and the classifier that produces them only runs on zone-metered frames. Under window
     * metering runtime->stat[3] still holds the scene of an earlier frame, whose weights
     * describe a pixel mix unrelated to the window, so the window is metered unweighted. */
    if (scene_en && !(in->caps & IM_AE_CAP_ROI_METER))
        im_ae_alg_weight_scene(&dark_weight_scene, &sat_weight_scene, ae_scene);

    im_ae_alg_weight_mean(in, runtime, dark_weight_scene, sat_weight_scene, &zone_wmean, th_pct,
                          &pic_ysum, &scene_roi_wmean, &scene_roui_wmean);
    for (i = de_ovexp_th + 1; i < 256; i++) {
        ovexp_sum = ovexp_sum + ae_hist_array[i];
    }
    for (i = 0; i < de_udexp_th; i++) {
        udexp_sum = udexp_sum + ae_hist_array[i];
    }

    /* The metered value is a weighted mean; ymean is the same grid averaged without the scene
     * weights, so the two numbers show how far the weights move the value the loop acts on. */
    zone_num = in->h_zone_num * in->v_zone_num;
    ymean = (in->caps & IM_AE_CAP_ROI_METER) ? pic_ysum :
            ((zone_num != 0U) ? pic_ysum / zone_num : 0U);
    for (i = 0; i < IM_AE_RESULT_SIZE; i++) {
        result_before[i] = ae_result[i];
    }

    im_ae_alg_tune_hw(in, runtime, zone_wmean, th_pct, ovexp_sum, de_ovexp_num, udexp_sum,
                      de_udexp_num, scene_roi_wmean, scene_roui_wmean, dark_weight_scene,
                      sat_weight_scene);
    im_ae_alg_log_hw_input(in, ymean, zone_wmean, th_pct[0], th_pct[1], ovexp_sum, udexp_sum,
                           ae_scene, dark_weight_scene, sat_weight_scene, result_before,
                           ae_result);
    return ae_result;
}

/* Dump this frame's soft-AE result, to help locate tuning issues together with the
   exposure path. */
static void im_ae_alg_log_soft_state(unsigned int zone_wmean,
                                     unsigned int target,
                                     unsigned int ae_target_o,
                                     unsigned int zone_wmean_sm,
                                     unsigned int k1,
                                     unsigned long k2,
                                     unsigned long k4,
                                     const char *ev_path,
                                     unsigned long ev_o,
                                     unsigned long ev,
                                     unsigned int exp_t,
                                     unsigned int ag,
                                     unsigned int dg,
                                     unsigned int ae_stable)
{
#if defined(CONFIG_IMAE_ENABLE_DEBUG)
    IM_LOGI("[SOFT_AE] wm:%u target:%u target_o:%u sm:%u k1:%u k2:%lu k4:%lu path:%s "
            "ev_o:%lu ev:%lu exp:%u ag:%u dg:%u stable:%u", zone_wmean, target, ae_target_o, zone_wmean_sm, k1, k2, k4,
            ev_path, ev_o, ev, exp_t, ag, dg, ae_stable);
#else
    /* Dumps are compiled out; consume the arguments so -Wextra stays quiet. */
    (void)zone_wmean, (void)target, (void)ae_target_o, (void)zone_wmean_sm, (void)k1, (void)k2,
        (void)k4, (void)ev_path, (void)ev_o, (void)ev, (void)exp_t, (void)ag, (void)dg,
        (void)ae_stable;
#endif
}

static void im_ae_alg_tune_soft(const im_ae_input_t *in, im_ae_runtime_t *runtime,
                                im_ae_soft_runtime_t *soft)
{
    im_ae_flag_t *ae_flag = &runtime->flag;
    const im_ae_sensor_cfg_t *sensor = in->sensor;
    const unsigned int *exp_parameter = s_exp_parameter;
    unsigned int *ae_result = runtime->result;
    unsigned int *ae_reg = runtime->reg;
    unsigned int *ae_stat = runtime->stat;
    unsigned int *ae_wm_q = runtime->wm_q;

    unsigned int zone_wmean = in->meter_luma;
    unsigned int target = in->target;

    unsigned int out_stable_tol_d = sensor->stable_tol[0];
    unsigned int out_stable_tol_s = sensor->stable_tol[1];
    unsigned int in_stable_tol_d = sensor->stable_tol[2];
    unsigned int in_stable_tol_s = sensor->stable_tol[3];

    unsigned int tw_step_s = sensor->ev_step[0];
    unsigned int tw_step_d = sensor->ev_step[1];
    unsigned int min_step = sensor->ev_step[2];
    unsigned int slow_th_d = sensor->ev_step[3];
    unsigned int slow_th_s = sensor->ev_step[4];

    /* Deflicker holds the exposure to a minimum derived from the frame rate, so a path that
     * could not report one loses the constraint instead of acting on a guess. */
    unsigned int deflicker = (in->frame_rate == 0U) ? 0U : s_deflicker_para[0];
    unsigned int sub_df = s_deflicker_para[1];
    unsigned int sub_df_tol = s_deflicker_para[2];
    unsigned int flicker_t[IM_AE_FLICKER_TABLE_NUM];
    /* Highest valid flicker-table index; the sweep below walks down from here. */
    unsigned int max_deflick = IM_AE_FLICKER_TABLE_NUM - 1U;

    unsigned int ae_point_pos = s_ae_point_pos;
    unsigned long ae_point_pos_value = (unsigned long)1 << ae_point_pos;

    unsigned int ae_target_o = soft->valid ? soft->target : *ae_stat;
    unsigned int ae_stable = soft->valid ? soft->stable : *(ae_stat + 1);
    unsigned int exp_max_cnt = soft->valid ? soft->exp_max_cnt : *(ae_stat + 4);
    unsigned int exp_max = 0;

    unsigned int ae_target = 0;
    unsigned int exp_t = 0;
    unsigned int ag = 0;
    unsigned int dg = 0;
    unsigned int zone_wmean_sm = 0;
    unsigned int zone_wmean_sm_weight = 0;

    unsigned int exp_t_o = ae_result[0];
    unsigned int ag_o = ae_result[1];
    unsigned int dg_o = ae_result[2];
    unsigned long ev_o = im_ae_fix_point_mult3_64(ae_point_pos, (unsigned long)ag_o, (unsigned long)dg_o,
                                            (unsigned long)exp_t_o << ae_point_pos);
    uint64_t ev = 0, extra_ev = 0;
    unsigned long min_ev = 0;
    unsigned int extra_max_it = 0, extra_max_ag = 0, extra_max_dg = 0, extra_flicker_t = 0;
    unsigned int extra_alloc_ev_min_th = 0;
    unsigned int alloc_ev_min_th = exp_parameter[0];
    unsigned int max_exp_cnt_th = exp_parameter[1];

    unsigned int max_it = sensor->exp_th[0];
    unsigned int max_ag = sensor->exp_th[1];
    unsigned int max_dg = sensor->exp_th[2];
    unsigned int min_it = sensor->exp_th[3];
    unsigned int min_ag = sensor->exp_th[4];
    unsigned int min_dg = sensor->exp_th[5];

    unsigned int i = 0;
    unsigned int k1 = 0;
    unsigned long k2 = 0;
    unsigned long k4 = 0;
    uint64_t k4_base = (uint64_t)ae_point_pos_value << ae_point_pos; /* EV adjustment baseline */
    uint64_t k4_decrease = 0; /* ratio decrement computed by the darken path */
    const char *ev_path = "hold"; /* EV adjustment path of this frame, for log output */

    unsigned int mean_mode = exp_parameter[1];
    im_ae_alg_flicker_lines(sensor, in->frame_rate, flicker_t);

    { /* Brightness-weighted image: smooth the metered value over recent frames. */
        for (i = 0; i < 14; i++) {
            *(ae_wm_q + i) = *(ae_wm_q + i + 1);
        }
        *(ae_wm_q + 14) = zone_wmean;

        if (ae_flag->is_long_first_frame == 1) {
            runtime->ftune_wmeans = 1;
        }
        if (ae_stable == 1) {
            runtime->ftune_wmeans = 0;
        }

        if (runtime->ftune_wmeans == 1) {
            zone_wmean_sm = zone_wmean;
        } else {
            if (mean_mode > 15)
                mean_mode = 15;
            else if (mean_mode < 1)
                mean_mode = 1;
            for (i = 15 - mean_mode; i < 15; i++) {
                zone_wmean_sm += ((*(ae_wm_q + i)) * (i + 1));
                zone_wmean_sm_weight += (i + 1);
            }
            zone_wmean_sm = zone_wmean_sm / zone_wmean_sm_weight;
        }
        if (zone_wmean_sm < 1) {
            zone_wmean_sm = 1;
        }
    }

    if (ae_flag->is_long_first_frame == 1) {
        if (runtime->ev_init_en == 1) {
            ev_o = runtime->ev_init_strict << ae_point_pos;
            runtime->ev_init_en = 0;
        }
    }

    /* Soft AE uses the latest command target for stable judgement, while keeping the wm_q
     * smoothing history. */
    if (!soft->valid || soft->target != target) {
        ae_target_o = target;
        ae_stable = 0;
        exp_max_cnt = 0;

        soft->valid = 1;
        soft->target = target;
        soft->stable = 0;
        soft->exp_max_cnt = 0;

        *ae_stat = target;
        *(ae_stat + 1) = 0;
        *(ae_stat + 4) = 0;
    }

    k1 = im_ae_fix_point_div_32(ae_point_pos, (unsigned int)ae_target_o << ae_point_pos,
                          (unsigned int)zone_wmean_sm << ae_point_pos);
    if (ae_stable == 1) {
        if (k1 >= out_stable_tol_d || k1 <= out_stable_tol_s) {
            ev_path = "leave_stable";
            ae_stable = 0;
            *(ae_stat + 1) = ae_stable;
            ev = ev_o;
        } else {
            ev_path = "stable_hold";
            ev = ev_o;
            *(ae_stat + 2) = zone_wmean; /* Last mean the loop held stable */
            soft->last_stable_wmean = zone_wmean;
            ae_target = ae_target_o;
        }
    }

    if (ae_stable == 0) {
        if (zone_wmean_sm >= ae_target_o - in_stable_tol_d &&
            zone_wmean_sm <= ae_target_o + in_stable_tol_s) {
            ev_path = "in_band";
            ae_stable = 1;
            *(ae_stat + 1) = ae_stable;
            *(ae_stat + 2) = zone_wmean;
            soft->last_stable_wmean = zone_wmean;
            ev = ev_o;
            *ae_stat = ae_target_o;
        }
        if (zone_wmean_sm < ae_target_o - in_stable_tol_d ||
            zone_wmean_sm > ae_target_o + in_stable_tol_s || ae_flag->is_trig_set_param == 1) {
            ae_flag->is_trig_set_param = 0;
            ae_target = target;
            *ae_stat = ae_target;
            if (ae_target > zone_wmean_sm) {
                k2 = im_ae_fix_point_div_32(ae_point_pos,
                                      (unsigned int)(ae_target - zone_wmean_sm) << ae_point_pos,
                                      (unsigned int)zone_wmean_sm << ae_point_pos);
            } else {
                k2 = im_ae_fix_point_div_32(ae_point_pos,
                                      (unsigned int)(zone_wmean_sm - ae_target) << ae_point_pos,
                                      (unsigned int)zone_wmean_sm << ae_point_pos);
            }

            if (ae_target > zone_wmean_sm) {
                if (k2 > slow_th_d) {
                    ev_path = "raise_linear";
                    k4 = ((unsigned long)ae_point_pos_value << ae_point_pos) +
                         im_ae_fix_point_mult2_64(2 * ae_point_pos,
                                            (unsigned long)tw_step_d << ae_point_pos,
                                            (unsigned long)k2 << ae_point_pos);
                } else {
                    ev_path = "raise_quad";
                    k4 = ((unsigned long)ae_point_pos_value << ae_point_pos) +
                         im_ae_fix_point_mult3_64(2 * ae_point_pos,
                                            (unsigned long)tw_step_d << ae_point_pos,
                                            (unsigned long)k2 << ae_point_pos,
                                            (unsigned long)k2 << ae_point_pos);
                }
            } else {
                if (-1 * k2 > -1 * slow_th_s) {
                    ev_path = "lower_quad";
                    k4_decrease =
                        im_ae_fix_point_div_64(2 * ae_point_pos,
                                         im_ae_fix_point_mult3_64(2 * ae_point_pos,
                                                            (uint64_t)tw_step_s << ae_point_pos,
                                                            (uint64_t)k2 << ae_point_pos,
                                                            (uint64_t)k2 << ae_point_pos),
                                         (uint64_t)(ae_point_pos_value - k2) << ae_point_pos);
                } else {
                    ev_path = "lower_linear";
                    k4_decrease = im_ae_fix_point_mult2_64(2 * ae_point_pos,
                                                      (unsigned long)tw_step_s << ae_point_pos,
                                                      (unsigned long)k2 << ae_point_pos);
                }

                if (k4_decrease >= k4_base) {
                    if (in->ev_limit_fall_x1000 != 0U) {
                        k4 = 0;
                        ev_path = "lower_invalid_min";
                    } else {
                        k4 = (unsigned long)k4_base;
                        ev_path = "lower_invalid_hold";
                    }
#if defined(CONFIG_IMAE_ENABLE_DEBUG)
                    /* The decrease exceeded the available budget, so the step was clamped above. */
                    IM_LOGE("[AE] soft lower multiplier invalid"
                            " wm=%u sm=%u target=%u base=%llu decrease=%llu"
                            " fall_limit=%u k4=%lu", zone_wmean, zone_wmean_sm, ae_target, (unsigned long long)k4_base,
                            (unsigned long long)k4_decrease, in->ev_limit_fall_x1000, k4);
#endif
                } else {
                    k4 = (unsigned long)(k4_base - k4_decrease);
                }
            }
            if (k4 < ((unsigned long)ae_point_pos_value << ae_point_pos) +
                     ((unsigned long)min_step << ae_point_pos) &&
                k4 > ((unsigned long)ae_point_pos_value << ae_point_pos)) {
                k4 = ((unsigned long)ae_point_pos_value << ae_point_pos) +
                     ((unsigned long)min_step << ae_point_pos);

            } else if (k4 > ((unsigned long)ae_point_pos_value << ae_point_pos) -
                             ((unsigned long)min_step << ae_point_pos) &&
                       k4 < ((unsigned long)ae_point_pos_value << ae_point_pos)) {
                k4 = ((unsigned long)ae_point_pos_value << ae_point_pos) -
                     ((unsigned long)min_step << ae_point_pos);

            }
            ev = im_ae_fix_point_mult2_64(ae_point_pos, k4 >> ae_point_pos, ev_o);
            if (ev < ((uint64_t)1 << ae_point_pos)) {
                ev = (uint64_t)1 << ae_point_pos;
            }
        }
    }

    if (in->ev_limit_rise_x1000 != 0U && ev > ev_o) {
        uint64_t max_ev = ((uint64_t)ev_o * in->ev_limit_rise_x1000) / 1000U;

        if (max_ev < ev_o) {
            max_ev = ev_o;
        }
        if (max_ev < ev) {
            /* Limit the soft-AE single-frame EV increase; the target brightness stays unchanged. */
            ev = max_ev;
        }
    }
    if (in->ev_limit_fall_x1000 != 0U && ev < ev_o) {
        uint64_t min_limited_ev = ((uint64_t)ev_o * 1000U) / in->ev_limit_fall_x1000;

        if (min_limited_ev > ev_o) {
            min_limited_ev = ev_o;
        }
        if (ev < min_limited_ev) {
            /* Limit the soft-AE single-frame EV decrease, so a ROI switch does not push the
               exposure down in one step. */
            ev = min_limited_ev;
        }
    }

    if (ev == ev_o) {
        exp_t = exp_t_o;
        ag = ag_o;
        dg = dg_o;
    } else {
        min_ev = im_ae_fix_point_mult2_32(ae_point_pos, min_ag, min_dg);
        if (ev <= im_ae_fix_point_mult2_32(ae_point_pos, min_ev, min_it << ae_point_pos)) {
            exp_t = min_it;
            ag = min_ag;
            dg = min_dg;
        } else {
            extra_ev = im_ae_fix_point_div_64(ae_point_pos, ev, min_ev);
            extra_max_it = (unsigned int)max_it << ae_point_pos;
            extra_max_ag = im_ae_fix_point_div_32(ae_point_pos, max_ag, min_ag);
            extra_max_dg = im_ae_fix_point_div_32(ae_point_pos, max_dg, min_dg);
            extra_alloc_ev_min_th =
                im_ae_fix_point_div_32(ae_point_pos, (unsigned int)alloc_ev_min_th, min_ev);
            extra_flicker_t = (unsigned int)flicker_t[0] << ae_point_pos;
            if (deflicker == 0 || extra_max_it < extra_flicker_t) {
                if (extra_ev <= extra_max_it) {
                    exp_t = (unsigned int)(extra_ev >> ae_point_pos) << ae_point_pos;
                    if (extra_ev <= extra_alloc_ev_min_th) {
                        ag = 1 << ae_point_pos;
                        dg = 1 << ae_point_pos;
                    } else {
                        ag = im_ae_fix_point_div_64(ae_point_pos, extra_ev, (unsigned long)exp_t);
                        if (ag <= extra_max_ag) {
                            dg = 1 << ae_point_pos;
                        } else if (ag <=
                                   im_ae_fix_point_mult2_32(ae_point_pos, extra_max_ag, extra_max_dg)) {
                            dg = im_ae_fix_point_div_32(ae_point_pos, ag, extra_max_ag);
                            ag = extra_max_ag;
                        } else {
                            ag = extra_max_ag;
                            dg = extra_max_dg;
                        }
                    }
                } else if (extra_ev <= im_ae_fix_point_mult2_32(ae_point_pos, (unsigned int)extra_max_it,
                                                          extra_max_ag)) {
                    exp_t = extra_max_it;
                    ag = im_ae_fix_point_div_64(ae_point_pos, extra_ev, (unsigned long)exp_t);
                    dg = 1 << ae_point_pos;
                } else if (extra_ev <= im_ae_fix_point_mult3_64(ae_point_pos, (unsigned long)extra_max_it,
                                                          (unsigned long)extra_max_ag,
                                                          (unsigned long)extra_max_dg)) {
                    exp_t = extra_max_it;
                    ag = extra_max_ag;
                    dg = im_ae_fix_point_div_64(
                        ae_point_pos, extra_ev,
                        (unsigned long)im_ae_fix_point_mult2_32(ae_point_pos, (unsigned int)exp_t,
                                                          extra_max_ag));
                } else {
                    exp_t = extra_max_it;
                    ag = extra_max_ag;
                    dg = extra_max_dg;
                    exp_max = 1;
                }

            } else if (deflicker == 1) {
                if (extra_ev < extra_flicker_t) {
                    if (0 == sub_df) {
                        exp_t = (unsigned int)(extra_ev >> ae_point_pos) << ae_point_pos;
                        ag = im_ae_fix_point_div_64(ae_point_pos, extra_ev, (unsigned long)exp_t);
                        if (ag <= extra_max_ag) {
                            dg = 1 << ae_point_pos;
                        } else if (ag <=
                                   im_ae_fix_point_mult2_32(ae_point_pos, extra_max_ag, extra_max_dg)) {
                            dg = im_ae_fix_point_div_32(ae_point_pos, ag, extra_max_ag);
                            ag = extra_max_ag;
                        } else {
                            ag = extra_max_ag;
                            dg = extra_max_dg;
                        }
                    } else if (1 == sub_df) {
                        exp_t = extra_flicker_t;
                        ag = 1 << ae_point_pos;
                        dg = 1 << ae_point_pos;
                    } else {
                        exp_t = im_ae_fix_point_mult2_32(
                            ae_point_pos, extra_flicker_t,
                            im_ae_fix_point_div_32(ae_point_pos, (unsigned int)sub_df_tol << ae_point_pos,
                                             (unsigned int)ae_target << ae_point_pos));
                        exp_t = (unsigned int)(exp_t >> ae_point_pos)
                                << ae_point_pos; /* exp_t: new min flicker_t */
                        if (exp_t >= extra_flicker_t) {
                            exp_t = extra_flicker_t;
                        }
                        if (exp_t <= extra_ev) {
                            exp_t = (unsigned int)(extra_ev >> ae_point_pos) << ae_point_pos;
                            ag = im_ae_fix_point_div_64(ae_point_pos, extra_ev, (unsigned long)exp_t);
                        } else {
                            ag = 1 << ae_point_pos;
                        }
                        dg = 1 << ae_point_pos;
                    }
                } else {
                    extra_flicker_t =
                        im_ae_fix_point_div_32(ae_point_pos,
                                         (unsigned int)flicker_t[max_deflick] << ae_point_pos,
                                         (unsigned int)min_it << ae_point_pos);
                    while (extra_max_it + ((unsigned int)20 << ae_point_pos) < extra_flicker_t) {
                        max_deflick--;
                        if (max_deflick < 1) {
                            max_deflick = 1;
                            break;
                        }
                        extra_flicker_t = (unsigned int)flicker_t[max_deflick] << ae_point_pos;
                    }
                    for (i = 1; i <= max_deflick; i++) {
                        extra_flicker_t = (unsigned int)flicker_t[i] << ae_point_pos;
                        if (extra_ev < extra_flicker_t) {
                            break;
                        }
                    }
                    /* expt */
                    exp_t = (unsigned int)flicker_t[i - 1] << ae_point_pos;
                    if (exp_t >= extra_max_it) {
                        exp_t = extra_max_it;
                    }
                    /* ag */
                    ag = im_ae_fix_point_div_64(ae_point_pos, extra_ev, (unsigned long)exp_t);
                    /* dg */
                    if (ag > extra_max_ag) {
                        dg = im_ae_fix_point_div_32(ae_point_pos, ag, extra_max_ag);
                        if (dg > extra_max_dg)
                            dg = extra_max_dg;
                        ag = extra_max_ag;
                        exp_max = 1;
                    } else {
                        dg = 1 << ae_point_pos;
                    }
                }
            }
            exp_t = exp_t >> ae_point_pos;
            ag = im_ae_fix_point_mult2_32(ae_point_pos, ag, min_ag);
            dg = im_ae_fix_point_mult2_32(ae_point_pos, dg, min_dg);
        }
    }

    if (exp_max == 1) {
        if (exp_max_cnt < 255) {
            exp_max_cnt = exp_max_cnt + 1;
        }
    } else {
        exp_max_cnt = 0;
    }
    if (exp_max_cnt == max_exp_cnt_th)
        ae_stable = 1;

    *(ae_stat + 1) = ae_stable;
    *(ae_stat + 4) = exp_max_cnt;

    soft->valid = 1;
    soft->target = *ae_stat;
    soft->stable = ae_stable;
    soft->exp_max_cnt = exp_max_cnt;

    /* Triple the backend writes this frame: exposure in lines, analog gain, digital gain. */
    *(ae_reg + 0) = exp_t;
    *(ae_reg + 1) = ag;
    *(ae_reg + 2) = dg;

    /* Same triple, carried into the next frame as its starting point. */
    *(ae_result + 0) = exp_t;
    *(ae_result + 1) = ag;
    *(ae_result + 2) = dg;
    *(ae_result + 3) = ae_stable;
    im_ae_alg_log_soft_state(zone_wmean, target, ae_target_o, zone_wmean_sm, k1, k2, k4, ev_path,
                             ev_o, ev, exp_t, ag, dg, ae_stable);
}

unsigned int *im_ae_alg_calc_soft(const im_ae_input_t *in, im_ae_runtime_t *runtime,
                                  im_ae_soft_runtime_t *soft)
{
    /* The software path measures one luma value per frame, so it has no zone statistics,
       no histogram and no scene detection: the whole step is the exposure tuning. */
    im_ae_alg_tune_soft(in, runtime, soft);
    return runtime->result;
}
