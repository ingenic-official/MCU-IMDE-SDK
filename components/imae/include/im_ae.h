/*
 * AE control layer interface.
 *
 * One AE instance per camera: it holds the configuration, light policy section included,
 * selects the metering source (hardware AE or software AE), runs the scene state machine
 * and the light policy, and drives the AE backend once per frame.
 *
 * An instance is an opaque handle: im_ae_get_instance(index) hands out the module-owned storage
 * at that index of the instance array, and every call takes that handle. The instance state is
 * private to the module; applications read back the values in effect through
 * im_ae_get_sample_cfg().
 *
 * Reading order: shared value types, then the configuration types a table or INI file carries,
 * then the call parameter types, then the per-frame request and result, then the API - the
 * frame loop and its lifecycle first, the auxiliary calls after it.
 *
 * Dependency layer: common service. The only header it includes is the SDK common error
 * header, whose codes every API returns; the frame and rectangle types the API carries are
 * defined here, and the implementation reaches the driver layer through its backend files.
 * Threading: not thread-safe. Each instance must be driven by one task only.
 *
 * Modification notes: this header is the module's only public surface, so it carries no driver
 * type and no context layout - the frame and rect types it needs are owned here, which keeps a
 * caller free of any other component's header. Keep a new field inside the section and the
 * group it belongs to, and give it the unit or the convention that its name cannot carry.
 */
#ifndef IM_AE_H
#define IM_AE_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Opaque handle of one AE instance. The layout stays private to the module: callers obtain the
 * storage at one index of the instance array from im_ae_get_instance() and pass the handle to
 * every AE call. */
typedef struct im_ae_ctx im_ae_ctx_t;

/* Unified result codes of every API declared in this header. They are the SDK common error
 * codes themselves, not a copy: 0 is always success and every failure is a distinct positive
 * value. Do not add module-specific codes here. */
#include "im_error.h"

/* ==================== shared value types ==================== */
/* The frame and rect the API carries, and the classifications it reports. Both the
 * configuration types and the call parameters below build on them. */

/* Pixel layouts accepted by frame-derived metering. Zero is not a valid input format. */
typedef enum {
    IM_AE_FMT_INVALID = 0,
    IM_AE_FMT_NV12,              /* Luma occupies the first plane, one byte per pixel. */
    IM_AE_FMT_YUYV,              /* Packed Y0/U/Y1/V, luma at each even byte. */
} im_ae_pixel_format_t;

/* Input frame of one metering pass. IMAE owns this descriptor, so the module depends on no
 * other component's frame type: a caller wraps whatever its pipeline produces - a camera
 * buffer, a frame of the video framework - into it and fills the fields it has.
 *
 * data points to the NV12 Y plane or the first packed YUYV byte; only luma is read. The caller
 * must fill format and stride_bytes explicitly: the minimum stride is width for NV12 and
 * 2 * width for YUYV; zero is invalid. The caller owns the storage and keeps all rows readable
 * until the synchronous call returns. No UV plane is read or retained. Width, height and
 * rectangles are in pixels; odd ROI starts and widths are allowed for luma metering.
 * index and timeStamp are copied into the per-frame debug log and influence no decision.
 */
typedef struct {
    int index;                 /* Frame counter, reported in the per-frame log */
    const unsigned char *data; /* First NV12 Y byte or packed YUYV byte; borrowed during the call */
    int width;                 /* Frame width in pixels; every rect is clamped to it */
    int height;                /* Frame height in pixels; every rect is clamped to it */
    int64_t timeStamp;         /* Frame timestamp, reported in the per-frame log */
    im_ae_pixel_format_t format; /* Pixel layout; INVALID is not a usable frame */
    uint32_t stride_bytes;     /* Bytes between row starts, including padding; must be nonzero */
} im_ae_frame_t;

/* Rectangle in frame coordinates. Corners are inclusive: the whole WxH frame is
 * (0,0)-(W-1,H-1). A NULL rect means the whole frame wherever a rect is optional; that is
 * the module-wide convention. */
typedef struct {
    int ul_x; /* Upper-left horizontal coordinate, inclusive */
    int ul_y; /* Upper-left vertical coordinate, inclusive */
    int br_x; /* Bottom-right horizontal coordinate, inclusive */
    int br_y; /* Bottom-right vertical coordinate, inclusive */
} im_ae_rect_t;

/* Per-edge percentage of a rect edge move: the share of the base rect each edge gives up
 * (inward) or takes over (outward). A field is named after the rect corner its edge belongs
 * to, the same naming as im_ae_rect_t: ul_x_pct moves the left edge, ul_y_pct the top edge,
 * br_x_pct the right edge and br_y_pct the bottom edge. */
typedef struct {
    unsigned int ul_x_pct; /* Share of the left edge, 0..100 */
    unsigned int ul_y_pct; /* Share of the top edge, 0..100 */
    unsigned int br_x_pct; /* Share of the right edge, 0..100 */
    unsigned int br_y_pct; /* Share of the bottom edge, 0..100 */
} im_ae_rect_pct_t;

/* Scene the AE loop is regulating in. It selects which target brightness the frame is
 * driven to; it is not a classification of how the subject itself is lit. */
typedef enum {
    IM_AE_SCENE_NORMAL = 0, /* Normal scene */
    IM_AE_SCENE_LOW_LIGHT,  /* Low-light scene */
    IM_AE_SCENE_HIGH_LIGHT, /* High-light / backlight protection scene */
    IM_AE_SCENE_COUNT,      /* Number of scenes; sizes the per-scene switches */
} im_ae_scene_t;

/* Lighting relationship between the metered obj and its surroundings. It is derived from
 * the inner/ring rect luma and locked for one ROI session, and it is a classification only:
 * which scene the loop works in is im_ae_scene_t. */
typedef enum {
    IM_AE_LIGHT_UNKNOWN = 0, /* Not classified yet */
    IM_AE_LIGHT_BACKLIGHT,   /* Surroundings brighter than the subject */
    IM_AE_LIGHT_FRONTLIGHT,  /* Subject brighter than the surroundings */
    IM_AE_LIGHT_NORMAL,      /* Subject and surroundings comparable */
} im_ae_light_type_t;

/* Metering area a frame was measured on, reported through im_ae_result_t. Every value names the
 * area itself: the no-obj window, the tracked obj rect, or the last trusted rect while the obj
 * is briefly missing. */
typedef enum {
    IM_AE_METER_SRC_NO_OBJ = 0, /* No obj confirmed: the configured no-obj area */
    IM_AE_METER_SRC_OBJ,        /* The tracked obj rectangle */
    IM_AE_METER_SRC_LAST_RECT,  /* The obj is briefly missing: the last trusted rect is kept */
} im_ae_meter_src_t;

/* ==================== configuration types ==================== */
/* What an instance runs with: the geometry helpers, the light policy table and the whole
 * configuration table. These types are the content of an INI file or of a caller table; no
 * frame data and no API call is described here. */
/* Which way each edge of a rect moves. */
typedef enum {
    IM_AE_RECT_EDGE_IN = 0, /* Pull each edge toward the rect centre: the rect shrinks */
    IM_AE_RECT_EDGE_OUT,    /* Push each edge away from the rect centre: the rect grows */
} im_ae_rect_edge_dir_t;

/* How far each edge of a rect moves relative to the same edge of a base rect: the per-edge
 * percentage of the base rect, taken off the rect (dir EDGE_IN, the rect shrinks) or added
 * to it (dir EDGE_OUT, the rect grows). All four percentages at 0 leaves the base rect
 * unchanged. The direction is owned by the module and fixed per use, so it is not reachable
 * from the INI. */
typedef struct {
    im_ae_rect_pct_t pct;        /* Per-edge percentage, 0..100 */
    im_ae_rect_edge_dir_t dir;   /* Edges move in (rect shrinks) or out (rect grows) */
} im_ae_rect_edge_t;

/* Mode of the light policy. The second protection tier is decided by one more input, the light
 * type of the subject, so it is the mode that carries it rather than a switch of its own: the
 * light type only shifts the target the first tier produces and has nothing to act on while the
 * policy is off. */
typedef enum {
    IM_AE_LIGHT_MODE_OFF = 0,               /* Scene target is used as is */
    IM_AE_LIGHT_MODE_PROTECT,               /* Highlight cap, low-light floor and scene exit hold */
    IM_AE_LIGHT_MODE_PROTECT_BY_LIGHT_TYPE, /* Same, with the target shaped by backlight/frontlight */
} im_ae_light_mode_t;

typedef struct {
    /* Mode of the policy; see im_ae_light_mode_t. */
    im_ae_light_mode_t mode;

    /* Geometry: both rects are derived from the meter rect of the frame. */
    /* Obj rect derived from the meter rect; it is also the rect actually measured. */
    im_ae_rect_edge_t inner_edge;
    /* Ring rect derived from the meter rect; the ring is this rect minus the obj rect, so
     * the outward move here has to be larger than inner_edge to leave any ring pixel. */
    im_ae_rect_edge_t ring_edge;

    /* Highlight cap: while the ring around the obj is too bright, the target is lowered in
     * levels L1..L3 and held there until the ring falls back. */
    bool highlight_cap_enable;          /* Limit target brightness when the ring is too bright */
    unsigned char sat_y_th;             /* Y threshold treated as bright/saturated pixel */
    unsigned short ring_sat_ratio_l1_enter_x1000; /* Ring bright ratio to enter L1 */
    unsigned short ring_sat_ratio_l1_exit_x1000;  /* Ring bright ratio to keep/exit L1 */
    unsigned short ring_sat_ratio_l2_enter_x1000; /* Ring bright ratio to enter L2 */
    unsigned short ring_sat_ratio_l2_exit_x1000;  /* Ring bright ratio to keep/exit L2 */
    unsigned short ring_sat_ratio_l3_enter_x1000; /* Ring bright ratio to enter L3 */
    unsigned short ring_sat_ratio_l3_exit_x1000;  /* Ring bright ratio to keep/exit L3 */
    unsigned char target_cap_delta_l1; /* Delta subtracted from scene target when cap level is L1 */
    unsigned char target_cap_delta_l2; /* Delta subtracted from scene target when cap level is L2 */
    unsigned char target_cap_delta_l3; /* Delta subtracted from scene target when cap level is L3 */
    unsigned char highlight_cap_enter_min_cur_value; /* Min cur_value for highlight cap entry */
    unsigned char highlight_cap_exit_min_cur_value;  /* Min cur_value to hold the highlight cap */
    unsigned char cap_exit_confirm_frames; /* Frames required before lowering the cap level */
    unsigned char cap_release_hold_frames; /* Extra frames held before lowering the cap level */

    /* Low-light floor: while the subject area is too dark, the target is raised, and the
     * low-light scene is held while the analog gain says the frame is still dark. */
    bool low_light_floor_enable;          /* Raise target brightness when subject area is too dark */
    unsigned char dark_y_th;              /* Y threshold treated as dark pixel */
    unsigned short dark_ratio_th_x1000;   /* Dark-pixel share (out of 1000) that counts as too dark */
    unsigned char target_floor;           /* Target is raised to at least this value while too dark */
    bool low_light_ag_hold_enable;        /* Hold low-light scene while AG says still dark */
    unsigned int low_light_ag_hold_enter; /* AG threshold used to arm low-light exit hold */
    unsigned int low_light_ag_hold_exit;  /* AG threshold used to release low-light exit hold */

    /* Scene exit hold: while the policy is active, leaving the current scene waits longer. */
    bool scene_exit_hold_enable;          /* Hold current scene while the light policy is active */
    unsigned char scene_exit_hold_frames; /* Extra frames to hold before allowing scene exit */

    /* Scenes this light policy may act in, indexed by im_ae_scene_t. A scene left false gets no
     * highlight cap and no low-light floor: the scene target is used as is. */
    bool scene_enabled[IM_AE_SCENE_COUNT];

    /* Light-type band of this instance: the classification thresholds and the backlight
     * target ceiling are per-instance values, not module constants. */
    unsigned int backlight_ring_inner_min_x1000;  /* Ring/inner ratio at or above which the light is backlight */
    unsigned int frontlight_ring_inner_max_x1000; /* Ring/inner ratio at or below which the light is frontlight */
    unsigned char backlight_cap_enter_min_cur_value; /* Min luma to enter the cap while backlit */
    unsigned char backlight_cap_exit_min_cur_value;  /* Min luma to keep the cap while backlit */
    unsigned char backlight_target_max;              /* Target ceiling while backlight is locked */
    unsigned char frontlight_target_cap_delta;       /* Only a small target drop on frontlight */

    /* No-obj frames: the ring ratio that makes the policy meter the inner rect instead. */
    unsigned short no_obj_ring_sat_ratio_x1000; /* Ring bright ratio that switches a no-obj frame to the inner rect */
} im_ae_light_policy_cfg_t;

/* Overlap policy of metering tracking, kept apart from the phase fields because it belongs to
 * the measure rather than to one phase: pct is the single threshold that decides whether an
 * incoming obj rect is still the same region, and hold_frames is the wait a below-pct move
 * opens before it is adopted. */
typedef struct {
    unsigned int pct;         /* Overlap percentage that counts as the same region, 0..100 */
    unsigned int hold_frames; /* Consecutive frames a below-pct move is held before it is adopted */
} im_ae_meter_iou_cfg_t;

/* What a frame does while a switch of the metering area is still being confirmed. It covers
 * both directions: the frames before an obj is confirmed present, and the frames while a lost
 * obj is still inside the exit wait. Hold is the module's "no AE this frame"; keep is "same
 * area, still metering", so the two words carry the whole waiting vocabulary. */
typedef enum {
    IM_AE_METER_WAIT_HOLD = 0,  /* Run no AE on those frames and keep the last trusted rect */
    IM_AE_METER_WAIT_KEEP_RECT, /* Keep metering the current area: the last trusted rect, or the
                                 * no-obj window before one exists */
} im_ae_meter_wait_action_t;

/* Enter and exit of obj metering. Both directions are a switch confirmed over consecutive
 * frames, so a single detector frame cannot move the metering area, and wait_action says what
 * the frames before the switch do. */
typedef struct {
    unsigned int enter_frames; /* Consecutive obj frames that confirm obj metering */
    unsigned int exit_frames;  /* Consecutive absent frames that confirm the fallback */
    im_ae_meter_wait_action_t wait_action; /* What each frame before the switch does */
} im_ae_meter_switch_cfg_t;

/* Sensor algorithm table of one instance: the [sensor] section of the tuning table. It carries
 * the exposure and gain limits the loop allocates within, so it travels together with the
 * policy table: im_ae_get_default_cfg() returns it filled and im_ae_init_from_cfg() accepts it
 * as part of the caller table. */
typedef struct {
    unsigned int ev_list[10];      /* EV breakpoints of the auto-adjust target list */
    unsigned int at_list[10];      /* Target brightness for each EV breakpoint */
    unsigned int o_ae_exp[4];      /* Power-on exposure: exp_t, ag, dg, then the fixed stable flag */
    unsigned int stable_tol[4];    /* Stability tolerance: EV ratios of both paths, then two luma counts */
    unsigned int ev_step[5];       /* Step tuning: two EV step scales, minimum step, two slow thresholds */
    unsigned int exp_th[6];        /* Exposure limits: max_it, max_ag, max_dg, min_it, min_ag, min_dg */
    unsigned int scene_mode_th[4]; /* Backlight/flare raise and lower thresholds */
    unsigned int nodes_num;        /* Unused by the algorithm; part of the [sensor] table contract */
    unsigned int vts;              /* Vertical total size, lines per frame */
    unsigned int ovexp_num;        /* Overexposed pixel count threshold */
    unsigned int udexp_num;        /* Underexposed pixel count threshold */
    unsigned int scene_en;         /* Scene weighting switch: 0 meters the frame unweighted */
} im_ae_sensor_cfg_t;

typedef struct {
    /* Scene targets: the luma the loop regulates to in each scene. */
    unsigned int normal_th;             /* Luma the loop regulates to in normal scene */
    unsigned int low_light_th;          /* Luma the loop regulates to in low-light scene */
    unsigned int high_light_th;         /* Luma the loop regulates to in high-light scene */

    /* No-obj metering: what a frame without an obj rect is measured on. */
    unsigned int no_obj_low_light_th; /* Low-light luma while no obj rect is present; 0 keeps low_light_th */
    /* Metering window used while no obj rect is present, taken off the whole frame per edge.
     * All four edges at 0 means no shrink: the window is the whole frame. The same window is
     * what the no-obj light compensation compares against its surroundings. */
    im_ae_rect_edge_t no_obj_edge;

    /* Light-type compensation of the target, applied on top of the scene target. */
    unsigned int backlight_target_delta;  /* Target raise on backlight; 0 disables */
    unsigned int frontlight_target_delta; /* Target drop on frontlight; 0 disables */

    /* Convergence: the deadband that ends an update, the fast-update windows and the
     * per-frame EV limits. */
    unsigned int deadband;              /* Skip update when |cur - target| <= deadband */
    unsigned int deadband_hysteresis;   /* Prevents repeated AE re-entry near the deadband */
    unsigned int low_light_deadband;    /* Wider deadband under high analog gain */
    unsigned int startup_fast_update_cnt; /* Fast updates after reset/startup, so the first frames settle quickly; 0 disables */
    unsigned int transition_fast_update_cnt; /* Same, after the metering source switches; 0 disables */
    unsigned int ae_max_rise_ratio_x1000; /* Per-frame EV rise limit, new/old, so a step never jumps; 0 disables */
    unsigned int ae_max_fall_ratio_x1000; /* Per-frame EV fall limit, old/new, mirror of the rise; 0 disables */

    /* Scene detection: how many frames confirm a change, and the thresholds of each scene. */
    unsigned int scene_enter_frames;    /* Consecutive frames a candidate scene must persist to be adopted */
    unsigned int scene_exit_frames;     /* Same count for the return to normal; every other change uses the enter count */
    unsigned int low_light_luma_enter;  /* Luma threshold to enter low-light scene */
    unsigned int low_light_luma_exit;   /* Luma threshold to exit low-light scene */
    unsigned int low_light_ag_enter;    /* Analog gain threshold to enter low-light scene */
    unsigned int low_light_ag_exit;     /* Analog gain threshold to exit low-light scene */
    unsigned int high_light_luma_enter; /* Luma threshold to enter high-light scene */
    unsigned int high_light_luma_exit;  /* Luma threshold to exit high-light scene */
    unsigned int high_light_exp_enter;  /* Exposure threshold used by high-light scene detection */
    unsigned int high_light_ag_enter;   /* AG threshold used by high-light detection */

    /* Metering tracking, deciding what the metering area of a frame is. Off: the obj rect the
     * caller passes is metered as is, and a frame without one is metered on the no-obj window.
     * The overlap threshold is shared by every rect the tracker judges; the switch table
     * debounces entering and leaving obj metering; the delay keeps the previous rect for a few
     * frames when a caller asks for it mid-session, and 0 makes that request a no-op. */
    bool meter_track_enable; /* Decide the metering area here; false meters the obj rect as is */
    im_ae_meter_iou_cfg_t meter_iou;
    im_ae_meter_switch_cfg_t meter_switch;
    unsigned int meter_rect_delay_frames; /* Frames the previous rect is kept after
                                           * im_ae_request_rect_update_delay(); 0 makes it a no-op */

    /* Light policy of this instance. It travels with the AE configuration, so one
     * table carries every value the instance runs with. */
    im_ae_light_policy_cfg_t light_policy;

    /* Sensor algorithm table of this instance. Part of the whole configuration, not of the
     * policy: im_ae_get_default_cfg() fills it and im_ae_init_from_cfg() applies it, while the
     * INI path lets the file's [sensor] section override it. */
    im_ae_sensor_cfg_t sensor;
} im_ae_cfg_t;

/* ==================== call parameter types ==================== */
/* What one API call takes: the binding of an init, the runtime tuning set and the fixed
 * exposure triple. */

/**
 * Orientation of the caller's frames against the raw sensor frame.
 *
 * obj_rect and im_ae_frame_t are expressed in the caller's coordinate system; the hardware
 * metering window is expressed in raw sensor coordinates. The value names how far the caller's
 * frame was turned against the raw frame, counter-clockwise, so the module can undo it when it
 * maps the metering rect. A 90 or 270 turn also swaps the axes, and the raw geometry is read
 * from the bound camera, so the caller only declares the angle.
 */
typedef enum {
    IM_AE_RAW_ROT_0 = 0, /* Caller rects share the raw orientation */
    IM_AE_RAW_ROT_90,    /* The caller's frame is the raw frame turned 90 degrees counter-clockwise */
    IM_AE_RAW_ROT_180,   /* The caller's frame is the raw frame turned 180 degrees */
    IM_AE_RAW_ROT_270,   /* The caller's frame is the raw frame turned 270 degrees counter-clockwise */
} im_ae_raw_rotation_t;

/* Binding of one instance to the rest of the system, shared by both init modes: which sensor
 * it meters, which camera it drives and how its rects relate to the raw sensor frame. */
typedef struct {
    const char *cfg_path;                   /* INI file of this instance; NULL or empty runs on the built-in tables and is logged */
    int sensor_id;                          /* Logical sensor id; 0 selects the hardware path, any other id the software path */
    void *camera_handle;                    /* Bound camera; NULL falls back to the fixed controller of the path and drives no hardware metering window */
    im_ae_raw_rotation_t raw_rotation;      /* Orientation of the caller's frames; drives the hardware window on the hardware path only */
} im_ae_ini_init_param_t;

/* Same binding for the mode that takes its configuration from a caller table. */
typedef struct {
    const im_ae_cfg_t *cfg;                 /* Whole configuration table: policy, light policy and sensor table; NULL runs on the built-in tables and is logged */
    int sensor_id;                          /* Logical sensor id; 0 selects the hardware path, any other id the software path */
    void *camera_handle;                    /* Bound camera; NULL falls back to the fixed controller of the path and drives no hardware metering window */
    im_ae_raw_rotation_t raw_rotation;      /* Orientation of the caller's frames; drives the hardware window on the hardware path only */
} im_ae_cfg_init_param_t;

/* Same binding for the mode that takes its INI text from memory instead of a file. */
typedef struct {
    const char *cfg_buf;                    /* INI text; NULL or empty runs on the built-in tables and is logged */
    uint32_t cfg_buf_size;                  /* Bytes in cfg_buf; the text need not be NUL terminated */
    int sensor_id;                          /* Logical sensor id; 0 selects the hardware path, any other id the software path */
    void *camera_handle;                    /* Bound camera; NULL falls back to the fixed controller of the path and drives no hardware metering window */
    im_ae_raw_rotation_t raw_rotation;      /* Orientation of the caller's frames; drives the hardware window on the hardware path only */
} im_ae_buf_init_param_t;

/* Narrow tuning set: the values the setting page changes while AE runs. Every field says
 * whether it applies, so one call can change one value without rewriting the others. */
typedef struct {
    unsigned int normal_th;            /* 0 keeps the current normal-scene luma threshold */
    unsigned int low_light_th;         /* 0 keeps the current low-light luma threshold */
    unsigned int high_light_th;        /* 0 keeps the current high-light luma threshold */
} im_ae_sample_param_t;

/* Exposure triple written as-is, bypassing metering. The values are in the same
 * algorithm-domain units as im_ae_debug_t: exposure lines and gain multiples, not register
 * encodings. */
typedef struct {
    unsigned int exp; /* Exposure time in sensor lines, not a register encoding */
    unsigned int ag;  /* Analog gain, in the multiple the algorithm computes */
    unsigned int dg;  /* Digital gain, in the multiple the algorithm computes */
} im_ae_exposure_t;

/* ==================== per-frame result and diagnostics ==================== */
/* What comes out of one im_ae_process() call, split by who reads it: the result a caller decides
 * on, and the diagnostics of the last processed frame that logs and debug exports read. The obj
 * rect the caller knows about goes in as a plain argument; the two rect events it alone knows
 * about are reported through their own one-shot interfaces below, so a caller that tracks nothing
 * never carries them. */

/* Result of one im_ae_process() call: the four fields a caller may act on. Branching on anything
 * else makes a caller depend on the inside of the AE loop, which is what the metering state
 * machine exists to hide; im_ae_debug_t is the read-only view of the rest. */
typedef struct {
    bool meter_hold;           /* True when this frame ran no AE at all */
    bool should_update;        /* True when this frame issued an AE backend update */
    unsigned int cur_value;    /* Effective current luma used by control */
    unsigned int target_value; /* Effective target after policy adjustment */
} im_ae_result_t;

/* Diagnostics of the last frame that ran: logged, exported with the algorithm debug blobs and
 * written into the JPEG metadata. Read through im_ae_get_debug() and never used to decide. */
typedef struct {
    unsigned int scene_target_value;    /* Base scene target before any policy adjustment */
    unsigned int next_value;            /* Next target to submit when should_update is true */
    unsigned int exp_value;             /* Exposure time in effect, in sensor lines */
    unsigned int ag_value;              /* Analog gain in effect, in the multiple the algorithm computes */
    unsigned int dg_value;              /* Digital gain in effect, in the multiple the algorithm computes */
    unsigned int stable;                /* 1 while the loop holds the exposure inside its stable band */
    im_ae_scene_t scene;                /* Final scene state after this frame */
    bool metered_rect_valid;            /* True when metered_rect is the rect used for luma */
    im_ae_rect_t metered_rect;          /* Final measurement rect used to calculate cur_value */
    unsigned int inner_luma;            /* Mean luma of the no-obj window; 0 on an obj frame or without it */
    unsigned int ring_luma;             /* Mean luma of the frame outside that window; filled with inner_luma */
    im_ae_light_type_t light_type;      /* Lighting relationship of this frame, see im_ae_light_type_t */
    im_ae_rect_t meter_rect;            /* Metering area chosen for this frame, before the light policy shrinks it */
    bool meter_rect_valid;              /* True when meter_rect is usable; false means the whole frame */
    im_ae_meter_src_t meter_src;        /* Area this frame meters: obj, last rect, or no-obj */
    bool meter_mode_changed;            /* The session switched between obj and no-obj this frame */
} im_ae_debug_t;

/* ==================== frame loop and lifecycle ==================== */
/* The calls a running application makes. The instance storage is owned by the module and
 * handed out by im_ae_get_instance(): an application picks one index, initializes it, runs
 * frames, and deinitializes it before the index is used again. */

/* Number of AE instance entries the module holds storage for: the applications are independent
 * and the face application is the only one that runs two at once (RGB and IR), so two entries
 * are enough. An entry belongs to one caller; two callers initializing the same entry is
 * reported by either init function as IM_ERR_BUSY. */
#define IM_AE_INSTANCE_MAX 2

/**
 * @brief Get the storage of one AE instance.
 * @param index Position in the module's instance array, 0 to IM_AE_INSTANCE_MAX-1. It selects
 *              which array entry the caller owns; it is not a handle and carries no state
 *              itself. The caller picks it once and keeps using it for every call that takes
 *              the returned handle.
 * @return Pointer to the module-owned storage at that index, zeroed before the first init and
 *         after every im_ae_deinit(); NULL when index is out of range.
 * @note The storage is static and is never freed, so the returned pointer stays valid for the
 *       lifetime of the firmware. It is not thread-safe: the owner drives the entry from one
 *       task only.
 */
im_ae_ctx_t *im_ae_get_instance(unsigned int index);

/**
 * @brief Initialize one AE instance whose configuration comes from an INI file.
 * @param ctx Instance storage from im_ae_get_instance(). Must not be NULL.
 * @param param File and backend binding of this instance. NULL behaves like a zeroed
 *              structure: sensor 0, no bound camera.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM if ctx is NULL, if cfg_path does not fit the
 *         instance path buffer (IM_AE_CFG_PATH_MAX, 64 bytes), or if the three scene targets
 *         are all zero after the chain;
 *         IM_ERR_BUSY if ctx was already initialized and im_ae_deinit() has not run since.
 * @note Configuration chain of this mode: built-in defaults, then the keys of the file. The
 *       file is the only tuning source, so a key it omits keeps the built-in value. A
 *       missing or unreadable file does not abort the init: the instance keeps the built-in
 *       tables and the omission is logged as an error, so a deployment without its file
 *       still gets a running camera instead of a dead one.
 * @note sensor_id selects the metering path: 0 owns a CIM AE unit and is metered in hardware,
 *       any other id meters the frame in software. A NULL camera_handle still reaches the
 *       fixed exposure controller of the path, but drives no hardware metering window.
 * @note The path is copied into the context, so the setting page writeback always targets the
 *       file this instance was started with.
 * @note The context is fully zeroed before the configuration is applied, so runtime state
 *       left over from a previous session is never carried into the new one; the state
 *       machine is then reset so the context is ready to run frames.
 * @note The power-on exposure is programmed here and the write is not part of the return
 *       value: the controller may still be coming up at this point, in which case the first
 *       frames report the failure through im_ae_process(). A refused write is logged.
 */
error_code_t im_ae_init_from_ini(im_ae_ctx_t *ctx, const im_ae_ini_init_param_t *param);

/**
 * @brief Initialize one AE instance whose configuration comes from a caller table.
 * @param ctx Instance storage from im_ae_get_instance(). Must not be NULL.
 * @param param Table and backend binding of this instance. NULL behaves like a zeroed
 *              structure: sensor 0, no bound camera, no table.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM if ctx is NULL or if the three scene targets
 *         are all zero; IM_ERR_BUSY if ctx was already initialized and im_ae_deinit() has not
 *         run since.
 * @note Configuration chain of this mode: built-in defaults, then the caller table, which
 *       replaces the whole table - policy, light policy and sensor table. A NULL
 *       table does not abort the init: the instance keeps the built-in tables and the
 *       omission is logged as an error. This mode reads no file, so the setting page
 *       writeback has no target: im_ae_set_sample_param() with persist applies in memory
 *       and logs that the INI was skipped.
 * @note The sensor table is part of im_ae_cfg_t.sensor. It is validated as a whole with the
 *       same relations the INI [sensor] section uses; a table that breaks one of them is
 *       logged and replaced by the built-in profile of this build.
 * @note sensor_id, camera_handle, raw_rotation and the context lifecycle behave exactly as
 *       in im_ae_init_from_ini().
 */
error_code_t im_ae_init_from_cfg(im_ae_ctx_t *ctx, const im_ae_cfg_init_param_t *param);

/**
 * @brief Initialize one AE instance whose configuration comes from INI text in memory.
 * @param ctx Instance storage from im_ae_get_instance(). Must not be NULL.
 * @param param Buffer and backend binding of this instance. NULL behaves like a zeroed
 *              structure: sensor 0, no bound camera, no buffer.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM if ctx is NULL or if the three scene targets
 *         are all zero; IM_ERR_BUSY if ctx was already initialized and im_ae_deinit() has not
 *         run since.
 * @note This is the mode for a build that carries its tuning table in the firmware image or
 *       in a raw Flash entry instead of a file. The chain is the one of
 *       im_ae_init_from_ini() - built-in defaults, then the keys the text carries - so the
 *       same INI produces the same instance through either entry point. A missing or
 *       unparsable buffer does not abort the init: the instance keeps the built-in tables and
 *       the omission is logged as an error.
 * @note The text is parsed during this call and not retained: the caller may release the
 *       buffer as soon as the call returns. Because the text has no path, the setting page
 *       writeback has no target and im_ae_set_sample_param() with persist applies in memory
 *       and logs that the INI was skipped.
 * @note sensor_id, camera_handle, raw_rotation and the context lifecycle behave exactly as
 *       in im_ae_init_from_ini().
 */
error_code_t im_ae_init_from_buf(im_ae_ctx_t *ctx, const im_ae_buf_init_param_t *param);

/* Operations that drive the backend report their status through the return value and their
 * payload through an output parameter. The hardware-AE metering window is not a public
 * operation either: im_ae_process() drives it from the metering rect it finally decides,
 * converted to raw coordinates through the instance's declared rotation. */

/**
 * @brief Run one AE iteration on a frame.
 * @param ctx Initialized context. Must not be NULL.
 * @param frame Frame to meter. Must not be NULL.
 * @param obj_rect Obj rect the caller detected on this frame; NULL means no obj.
 * @param result_out Receives this frame's result. Must not be NULL.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM if ctx, frame or result_out is NULL, or the
 *         frame's data, dimensions or byte stride are invalid;
 *         IM_ERR_UNSUPPORTED for an unsupported format;
 *         IM_ERR_NOT_READY if the context is not initialized; the backend failure code of
 *         this frame otherwise - IM_ERR_NO_DEVICE when the metering unit is not bound,
 *         IM_ERR_HARDWARE when the sensor refused the exposure write.
 * @note A non-IM_OK return means the frame failed and result_out must not be consumed; a frame
 *       that legitimately ran no AE - the metering area has not settled - returns IM_OK with
 *       meter_hold set, and only its scene and metering fields are meaningful.
 * @note result_out is seeded with the current scene and its target before the state check, so
 *       non-NULL arguments leave a consistent result behind. A rejected frame changes no AE
 *       state or hardware setting and leaves should_update false.
 * @note On the hardware path the metering window follows this frame's final rect, is cleared
 *       when there is none and is left as it was by a frame that ran no AE; a frame whose
 *       statistics are not usable yet issues no update either - should_update stays false, the
 *       reported triple is the one still in effect and the fast-update budget is not consumed.
 * @note The module has no enable switch of its own: a caller that runs AE off simply does not
 *       call this function, and calls im_ae_reset() when it turns AE off so the next enable
 *       does not inherit the metering state of the previous session.
 */
error_code_t im_ae_process(im_ae_ctx_t *ctx,
                           const im_ae_frame_t *frame,
                           const im_ae_rect_t *obj_rect,
                           im_ae_result_t *result_out);

/**
 * @brief Report that the obj of the next frame is a different kind.
 * @param ctx Initialized context. Must not be NULL.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM if ctx is NULL; IM_ERR_NOT_READY if the
 *         context is not initialized.
 * @note One-shot event: it applies to the next frame that runs the metering step, and to that
 *       frame only. That frame drops the stable rect, so the previous obj cannot veto the new one through the
 *       overlap test, and keeps the presence counters running.
 * @note A frame that ran no AE consumes it all the same, so report it again before the following
 *       frame when the new obj has not taken over yet. Reporting it twice before one frame arms
 *       the same single event.
 * @note With tracking disabled there is no stable rect to drop; the event is consumed and
 *       changes nothing.
 */
error_code_t im_ae_notify_obj_type_changed(im_ae_ctx_t *ctx);

/**
 * @brief Ask the metering area to keep the current rect once more.
 * @param ctx Initialized context. Must not be NULL.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM if ctx is NULL; IM_ERR_NOT_READY if the
 *         context is not initialized.
 * @note One-shot request: it applies to the next frame that runs the metering step, and to that
 *       frame only. A rect change decided on that frame is deferred and the previous rect is
 *       kept for meter_rect_delay_frames frames while AE keeps running on it; with the
 *       configuration key at 0 the request is a no-op. A caller that wants the delay on several
 *       consecutive frames issues it before each of them.
 * @note The window opens once per obj episode: while one is open the request is ignored, and the
 *       first frame that carries no request makes it available again.
 * @note With tracking disabled there is no rect to keep; the request is consumed and changes
 *       nothing.
 */
error_code_t im_ae_request_rect_update_delay(im_ae_ctx_t *ctx);

/**
 * @brief Read the diagnostics of the last frame that ran.
 * @param ctx Initialized context. Must not be NULL.
 * @param out Receives the diagnostics. Must not be NULL.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM if ctx or out is NULL; IM_ERR_NOT_READY if the
 *         context is not initialized.
 * @note The snapshot is written at the end of every frame im_ae_process() returned IM_OK on,
 *       a frame that ran no AE included, so it always describes exactly one frame. A frame that
 *       failed keeps the previous snapshot, and before the first one it is all zeros.
 * @note Nothing in im_ae_debug_t may decide a branch: it mirrors the inside of the AE loop and
 *       is read by logs, the algorithm debug blobs and the JPEG metadata.
 */
error_code_t im_ae_get_debug(const im_ae_ctx_t *ctx, im_ae_debug_t *out);

/**
 * @brief Stop the AE loop and release the backend-side AE state.
 * @param ctx Initialized context. Must not be NULL.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM if ctx is NULL; IM_ERR_NOT_READY if the
 *         context is not initialized; IM_ERR_HARDWARE if the power-on exposure could not be
 *         written back to the sensor.
 * @note Clears the hardware metering window and unregisters the statistics sink when the
 *       context drives the hardware path, so neither the window nor any collected statistics
 *       are carried into the next session, then resets the backend AE state and marks the
 *       context uninitialized. The context storage stays valid and can be passed to
 *       an init function again.
 * @note The context is released whatever the power-on write does: IM_ERR_HARDWARE reports
 *       that the sensor was left at its last exposure, not that the instance is still running.
 */
error_code_t im_ae_stop(im_ae_ctx_t *ctx);

/**
 * @brief Release one AE context.
 * @param ctx Context to release. Must not be NULL.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM if ctx is NULL.
 * @note The context is zeroed but not released: the instance array entry stays module-owned and
 *       can be initialized again.
 * @note Releasing a context that was not stopped first logs a warning and detaches the
 *       statistics backend on the hardware path, so the camera interrupt cannot reach the
 *       cleared context. The sensor keeps the exposure this instance last applied and the
 *       unit keeps the metering window it was last given: call im_ae_stop() first to restore
 *       the power-on exposure and to clear the window.
 */
error_code_t im_ae_deinit(im_ae_ctx_t *ctx);

/**
 * @brief Restart the AE state machine while keeping the configuration and the binding.
 * @param ctx Initialized context. Must not be NULL.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM if ctx is NULL.
 * @note Returns the scene to normal, drops the pending-scene confirmation, clears the light policy
 *       runtime, clears the metering-area tracking, re-arms the startup fast-update window and
 *       releases the hardware metering window the session programmed. The frames right after it
 *       keep the scene they start on until the exposure settles, so a scene change is not
 *       decided on luma the loop has not regulated yet.
 * @note Both init functions and im_ae_stop() install exactly this state, so the call matters
 *       only when a session keeps running: the AE-off path of a caller that stays initialized.
 */
error_code_t im_ae_reset(im_ae_ctx_t *ctx);

/* ==================== auxiliary calls ==================== */
/* Calls an application makes beside the frame loop: reading the tables, tuning the setting
 * page values, writing a fixed exposure and measuring one rectangle. */

/**
 * @brief Get the module default configuration.
 * @param out Receives the whole table: policy, light policy and sensor table. Must not be NULL.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM if out is NULL.
 * @note The policy part is the hardware-path default and the sensor part is the built-in
 *       sensor profile. It is the starting point of an instance that keeps no INI file: take
 *       it, change the fields this instance fixes - both the policy and the sensor limits -
 *       and pass the result as im_ae_cfg_init_param_t.cfg to im_ae_init_from_cfg(). The
 *       caller owns the copy, so changing it affects no other instance.
 */
error_code_t im_ae_get_default_cfg(im_ae_cfg_t *out);

/**
 * @brief Configuration in effect on one instance.
 * @param ctx Initialized context. Must not be NULL.
 * @return Pointer to the live table of this instance - built-in defaults and the init source
 *         of this instance (INI keys or caller table), plus every im_ae_set_sample_param()
 *         update since - or NULL when ctx is NULL.
 * @note The pointer belongs to the instance and its content changes in place: it stays valid
 *       until im_ae_deinit() zeroes the context. The table is read-only to the caller; write
 *       through im_ae_set_sample_param().
 * @note The call checks ctx only: an entry that was never initialized returns its zeroed
 *       table instead of failing, so read it after a successful init.
 */
const im_ae_cfg_t *im_ae_get_sample_cfg(const im_ae_ctx_t *ctx);

/**
 * @brief Tune the values the setting page can change while AE runs, optionally persisting them.
 * @param ctx Initialized context. Must not be NULL.
 * @param param Values to apply. Must not be NULL. Zero means "keep the current value", so a
 *              call can change one scene target without rewriting the others.
 * @param persist True writes the values in effect back into the INI the instance was
 *                initialized with, so a reboot reads them again. False only changes the
 *                running instance, which is what a temporary tune wants.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM if ctx or param is NULL or if a target is
 *         above 256; IM_ERR_NOT_READY if the context is not
 *         initialized; IM_ERR_IO if persist is true and the INI could not be read or
 *         replaced. A rejected request leaves the table untouched. The values stay applied
 *         when the writeback fails.
 * @note The call only writes values: it neither restarts the state machine nor drops the
 *       pending scene or the light policy runtime, so a running AE keeps its settling counters.
 * @note The writeback is the setting page's save path. It stores the three scene targets as the
 *       values in effect, not with the "0 means keep" convention of this call, and preserves
 *       every other line. A file that already holds them is not rewritten; a missing file is
 *       reported rather than created; an instance started without an INI skips the writeback.
 * @note Not thread-safe with respect to the context: call it from the thread that owns the
 *       instance, as the setting page does.
 */
error_code_t im_ae_set_sample_param(im_ae_ctx_t *ctx,
                                     const im_ae_sample_param_t *param,
                                     bool persist);

/**
 * @brief Write one exposure triple to a camera, with no AE instance involved.
 * @param camera_handle Camera to program. Must not be NULL.
 * @param exposure Fixed triple. Must not be NULL.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM if either argument is NULL or the triple
 *         carries a zero; IM_ERR_IO if the sensor rejected the write. A rejected triple
 *         leaves the sensor untouched.
 * @note This is the manual route of the module, taken instead of im_ae_process() and never
 *       mixed with it in one code path: the call keeps no state, so an AE instance bound to
 *       the same camera meters from the exposure it last commanded itself, not from this
 *       write.
 * @note No [sensor] table limit applies here: without an instance the call cannot see exp_th,
 *       so a value this camera cannot take is refused by the driver and reported as IM_ERR_IO.
 * @note The call keeps nothing and touches no file: it writes the sensor and returns.
 */
error_code_t im_ae_set_exposure(void *camera_handle, const im_ae_exposure_t *exposure);

/**
 * @brief Mean luma of one rectangle inside an NV12 or packed YUYV frame.
 * @param frame Source frame, including its explicit format and byte stride. An invalid frame
 *              yields 0; this return cannot distinguish invalid input from a real black image.
 * @param rect Rectangle to measure; it is clamped to the frame. NULL, or a rectangle that is
 *             inverted after clamping, falls back to the whole frame.
 * @return Mean luma of the measured pixels; 0 when the frame cannot be measured.
 * @note This is the frame-derived primitive shared by the software-AE measurement path, the
 *       light policy and the control layer's full-frame path. It reads only the frame, never
 *       the AE context: the caller decides which rectangle is metered, so no edge policy
 *       lives here.
 */
unsigned int im_ae_calc_luma(const im_ae_frame_t *frame, const im_ae_rect_t *rect);

#ifdef __cplusplus
}
#endif

#endif /* IM_AE_H */
