/*
 * IMAE instance layout, private to the module.
 *
 * im_ae.h exposes im_ae_ctx_t as an opaque handle; this header defines what the handle
 * points at. Only IMAE sources include it, so the runtime state, the algorithm tables and
 * the backend binding stay out of the application-visible interface.
 *
 * Dependency layer: common service (module-internal). Depends on im_ae.h only; every runtime
 * type it embeds is defined here. Never included by an application.
 * Threading: the layout is passive. One task owns it, except the algorithm runtime, which the
 * hardware statistics sink stamps from the camera interrupt (see im_ae_hw_stat.h).
 * Modification notes: keeping the layout private is the point, so a field may move freely -
 * but runtime state a new session must not inherit still has to be cleared by the reset path
 * that owns it (im_ae_reset(), im_ae_light_policy_reset_runtime(), im_ae_meter_area_reset()).
 */
#ifndef IM_AE_INTERNAL_H
#define IM_AE_INTERNAL_H

#include "im_ae.h"

/* Per-frame state of the AE loop. One frame as the loop ends it: the four fields a caller acts on
 * plus the diagnostics the loop itself reads while the frame runs. The public im_ae_result_t
 * carries the four and im_ae_debug_t the diagnostics; this type is what the metering, light policy
 * and tuning stages hand from one to the next. */
typedef struct {
    bool meter_hold;                 /* True when this frame ran no AE at all */
    bool should_update;              /* True when this frame issued an AE backend update */
    unsigned int cur_value;          /* Effective current luma used by control */
    unsigned int target_value;       /* Effective target after policy adjustment */
    unsigned int scene_target_value; /* Base scene target before any policy adjustment */
    unsigned int next_value;         /* Next target to submit when should_update is true */
    unsigned int exp_value;          /* Exposure time in effect, in sensor lines */
    unsigned int ag_value;           /* Analog gain in effect, in the multiple the algorithm computes */
    unsigned int dg_value;           /* Digital gain in effect, in the multiple the algorithm computes */
    unsigned int stable;             /* 1 while the loop holds the exposure inside its stable band */
    im_ae_scene_t scene;             /* Final scene state after this frame */
    bool metered_rect_valid;         /* True when metered_rect is the rect used for luma */
    im_ae_rect_t metered_rect;       /* Final measurement rect used to calculate cur_value */
    unsigned int inner_luma;         /* Mean luma of the no-obj window; 0 on an obj frame or without it */
    unsigned int ring_luma;          /* Mean luma of the frame outside that window; filled with inner_luma */
    im_ae_light_type_t light_type;   /* Lighting relationship of this frame, see im_ae_light_type_t */
    im_ae_rect_t meter_rect;         /* Metering area chosen for this frame, before the light policy shrinks it */
    bool meter_rect_valid;           /* True when meter_rect is usable; false means the whole frame */
    im_ae_meter_src_t meter_src;     /* Area this frame meters: obj, last rect, or no-obj */
    bool meter_mode_changed;         /* The session switched between obj and no-obj this frame */
} im_ae_frame_state_t;

typedef struct {
    bool metered_rect_valid;            /* True when metered_rect contains a derived rect */
    im_ae_rect_t metered_rect;               /* Actual measurement rect used by this frame */
    unsigned int raw_cur_value;         /* Luma measured from the original input rect */
    unsigned int ring_luma;             /* Mean luma of the ring: ring rect minus obj rect */
    unsigned int ring_sat_ratio_x1000;  /* Outer-ring bright ratio, scaled by 1000 */
    unsigned int dark_ratio_x1000;      /* Effective measurement rect dark ratio, scaled by 1000 */
    unsigned char highlight_cap_level;  /* Stable cap level reported to callers; 0 = no cap */
    unsigned char raw_cap_level;        /* Raw single-frame cap level before stabilization */
    unsigned char stable_cap_level;     /* Stable cap level after hysteresis and hold */
    unsigned char cap_release_hold_remain; /* Remaining hold frames before cap level may fall */
    bool low_light_ag_hold_active;      /* True when AG-based low-light exit hold is armed */
    bool scene_exit_blocked;            /* True when current frame blocks scene exit */
} im_ae_light_policy_debug_info_t;

typedef struct {
    unsigned char raw_cap_level;          /* Raw single-frame cap level from frame statistics */
    unsigned char stable_cap_level;       /* Stable cap level used by target adjustment */
    unsigned char cap_exit_confirm_cnt;   /* Consecutive frames supporting a lower cap level */
    unsigned char cap_release_hold_remain;/* Remaining hold frames before the cap may fall */
    unsigned char scene_exit_hold_remain; /* Remaining hold frames before scene exit may release */
    bool low_light_ag_hold_active;         /* Runtime latch for AG-based low-light exit hold */
    bool light_locked;                 /* ROI session already classified the subject lighting */
    im_ae_light_type_t light_type;     /* Locked lighting classification for the ROI session */
} im_ae_light_policy_runtime_t;

/* Metering session types. The session itself lives in im_ae_ctx_t and its policy is read from the
 * AE configuration on every frame, so these types are part of the context layout rather than a
 * separately driven interface. The IoU tracker keeps an obj rectangle still enough for AE: a
 * small move is adopted at once, a large move has to repeat for confirmation, and the frames in
 * between are held. The metering source state machine debounces entry into and exit from obj
 * metering and keeps the last trusted rectangle across a brief loss. */
typedef struct {
    unsigned int iou_pct;         /* IoU percentage the obj has to reach to count as the same region */
    unsigned int iou_hold_frames; /* Consecutive frames a below-iou_pct move is held before adoption */
    unsigned int delay_frames;    /* Frames a granted delay lasts; 0 makes a request a no-op */
} im_ae_iou_rect_track_cfg_t;

typedef struct {
    im_ae_iou_rect_track_cfg_t cfg; /* Tracker policy, refreshed when the AE configuration changes */
    bool valid;                  /* True when rect is usable as the stable metering rect */
    im_ae_rect_t rect;                /* Stable metering rect AE measures on this session */
    bool pending_valid;          /* True while pending is a live candidate */
    im_ae_rect_t pending;             /* Candidate rect after a large change; inactive until confirmed */
    unsigned int pending_frames; /* Consecutive frames the candidate has held so far */
    unsigned int delay_remain;   /* Frames left in an open delay; 0 when none is open */
    bool delay_used;             /* True once a delay was granted; re-armed when the request drops */
} im_ae_iou_rect_track_t;

typedef struct {
    im_ae_iou_rect_track_t track; /* Stable-rect tracking, candidate and delay latch included */
    im_ae_rect_t no_obj_rect;       /* Storage the no-obj rectangle points into */
    unsigned int present_frames;  /* Consecutive frames with a target */
    unsigned int absent_frames;   /* Consecutive frames without a target */
    bool roi_active;              /* True while the obj rectangle is the metering area */
    bool obj_type_changed_pending; /* One-shot event armed by im_ae_notify_obj_type_changed() */
    bool delay_update_pending;     /* One-shot request armed by im_ae_request_rect_update_delay() */
} im_ae_meter_state_t;

/* Layout sizes of the algorithm runtime. The runtime lives in the instance layout, so its
 * sizes are private to the module. */
#define IM_AE_STAT_SIZE 5
#define IM_AE_REG_SIZE 3
#define IM_AE_WM_Q_SIZE 15
#define IM_AE_RESULT_SIZE 4

/* Which AE path an instance drives, resolved from sensor_id once at init: id 0
 * measures hardware statistics, every other id measures the frame in software. The devices
 * behind the two paths are private to the backend. */
typedef enum {
    IM_AE_PATH_HW = 0, /* Hardware statistics in, sensor exposure out */
    IM_AE_PATH_SW,     /* Frame luma in, sensor exposure out */
} im_ae_path_t;

typedef struct {
    unsigned int is_long_first_frame;      /* long-exposure first frame flag */
    unsigned int is_dn_refresh;            /* day/night mode refresh flag */
    unsigned int is_trig_stable;           /* trigger stable flag */
    unsigned int is_trig_set_param;        /* trigger parameter set flag */
    unsigned int is_trig_deflick;          /* trigger deflicker flag */
    unsigned int is_trig_cal;              /* trigger calculation flag */
    unsigned int is_long_first_frame_expt; /* long-exposure first frame expected flag */
} im_ae_flag_t;

/* Algorithm state of one AE path, reset at every (re-)initialisation of that path. Part of the
 * context so that a path owns exactly one runtime and the backend keeps no algorithm state. */
typedef struct {
    im_ae_flag_t flag;
    unsigned int stat[IM_AE_STAT_SIZE];   /* [0]=target [1]=stable [2]=zone mean [3]=scene [4]=exp_max_cnt */
    unsigned int reg[IM_AE_REG_SIZE];     /* [0]=exp_t [1]=ag [2]=dg, as sent to the sensor */
    unsigned int wm_q[IM_AE_WM_Q_SIZE];   /* brightness mean smoothing queue */
    unsigned int result[IM_AE_RESULT_SIZE]; /* [0]=exp_t [1]=ag [2]=dg [3]=stable */
    unsigned int ev_init_strict;
    unsigned int ev_init_en;
    unsigned int ftune_wmeans;
} im_ae_runtime_t;

/* Extra state of the software path, kept apart from the shared runtime because the
 * hardware path has no equivalent of a "latest command target" memory. */
typedef struct {
    unsigned int valid;
    unsigned int target;
    unsigned int stable;
    unsigned int last_stable_wmean;
    unsigned int exp_max_cnt;
} im_ae_soft_runtime_t;

/* Longest instance INI path the context keeps. The path is copied at init so the setting page
 * writeback always targets the file the instance was started with; a longer path is rejected
 * at init instead of being silently truncated. */
#define IM_AE_CFG_PATH_MAX 64

/* One AE instance. The storage is module-owned (see im_ae_get_instance()), zeroed before the
 * first init and after every im_ae_deinit(). */
struct im_ae_ctx {
    bool inited;                                /* True when this AE context has been initialized */
    int sensor_id;                              /* Logical sensor id bound during initialization */
    im_ae_path_t path;                          /* AE path resolved from sensor_id; selects the backend entry points */
    void *camera_handle;                        /* Camera handle used by hardware AE backend */
    im_ae_raw_rotation_t raw_rotation;          /* Orientation of the caller's frames against the raw sensor frame */
    char cfg_path[IM_AE_CFG_PATH_MAX];          /* Instance INI copied at init; empty when this instance keeps no INI */
    im_ae_cfg_t cfg;                            /* Active configuration, light policy and sensor table included */
    im_ae_runtime_t runtime;                    /* Algorithm runtime of this instance */
    im_ae_soft_runtime_t soft_runtime;          /* Extra software-path algorithm state */
    im_ae_scene_t scene;                        /* Current stable scene */
    im_ae_scene_t pending_scene;                /* Candidate scene waiting for confirmation */
    unsigned int confirm_cnt;                   /* Consecutive frames for the pending scene */
    unsigned int scene_warmup_remain;           /* Metered frames left out of the scene selection */
    bool soft_ae_wmean_reset_pending;           /* Next process() must reset the soft-AE history */
    unsigned int fast_update_remain;            /* Remaining startup/transition fast updates */
    bool startup_fast_active;                   /* True before the first stable result */
    bool transition_fast_active;                /* True after a luma-source switch until stable */
    im_ae_light_policy_runtime_t light_policy_runtime; /* Runtime state used by the light policy */
    unsigned int last_exp_value;                /* Last known exposure time from backend */
    unsigned int last_ag_value;                 /* Last known analog gain from backend */
    unsigned int last_dg_value;                 /* Last known digital gain from backend */
    unsigned int last_stable;                   /* Last known stable flag from backend */
    bool last_cur_valid;                        /* True when last_cur_value holds a metered luma */
    unsigned int last_cur_value;                /* Metered luma of the previous processed frame */
    bool last_frame_updated;                    /* True when the previous frame issued a backend update */
    bool last_metered_rect_valid;               /* True when the previous frame published a metering rect */
    im_ae_rect_t last_metered_rect;                  /* Metering rect published by the previous processed frame */
    unsigned int window_hold_count;             /* Consecutive frames held for a changed metering window */
    bool hw_roi_valid;                          /* True when hw_roi is the raw window the unit holds */
    im_ae_rect_t hw_roi;                        /* Raw window last accepted by the hardware */
    im_ae_light_policy_debug_info_t light_policy_debug_info; /* Debug snapshot of the latest frame */
    im_ae_debug_t last_debug;                   /* Diagnostics of the last frame im_ae_get_debug() serves */
    im_ae_meter_state_t meter;            /* Metering session: counters, stable rect, area mode */
};

#endif /* IM_AE_INTERNAL_H */
