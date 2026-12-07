#ifndef IM_TTS_UI_INTERNAL_H
#define IM_TTS_UI_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"
#include "ui_config.h"
#include "im_tts_hmi.h"
#include "im_tts_types.h"

/* UI slider granularity and initial volume. */
#define IM_TTS_SPEED_STEP       0.01f
#define IM_TTS_SPEED_STEP_COUNT 125
#define IM_TTS_VOLUME_DEFAULT   5u

#if UI_LCD_HEIGHT >= 600
#define IM_TTS_UI_PAD            12
#define IM_TTS_UI_GAP            10
#define IM_TTS_UI_TOOLBAR_H      48
#define IM_TTS_UI_BTN_H          48
#define IM_TTS_UI_BTN_GAP        10
#define IM_TTS_UI_BACK_BOX       44
#define IM_TTS_UI_LANG_W         96
#define IM_TTS_UI_SOURCE_ROW_H   40
#define IM_TTS_UI_SOURCE_GAP     6
#define IM_TTS_UI_SEL_H          24
#define IM_TTS_UI_STATE_H        32
#define IM_TTS_UI_SPEED_LABEL_H  34
#define IM_TTS_UI_SLIDER_H       24
#define IM_TTS_UI_TICKS_H        20
#define IM_TTS_UI_VOLUME_H       34
#define IM_TTS_UI_CTRL_GAP       8
#define IM_TTS_UI_VALUE_W        52
#define IM_TTS_UI_SEL_LABEL_W    92
#define IM_TTS_UI_DIR_BTN_W      112
#define IM_TTS_UI_LIST_MIN_H     220
#define IM_TTS_UI_LIST_HEAD_H    26
#define IM_TTS_UI_LIST_ROW_H     48
#define IM_TTS_UI_LIST_ROW_GAP   2
#define IM_TTS_UI_SETTINGS_PAD   10
#define IM_TTS_UI_SETTINGS_GAP   6
#define IM_TTS_UI_TONE_W         144
#else
#define IM_TTS_UI_PAD            6
#define IM_TTS_UI_GAP            6
#define IM_TTS_UI_TOOLBAR_H      44
#define IM_TTS_UI_BTN_H          44
#define IM_TTS_UI_BTN_GAP        8
#define IM_TTS_UI_BACK_BOX       44
#define IM_TTS_UI_LANG_W         74
#define IM_TTS_UI_SOURCE_ROW_H   28
#define IM_TTS_UI_SOURCE_GAP     4
#define IM_TTS_UI_SEL_H          20
#define IM_TTS_UI_STATE_H        24
#define IM_TTS_UI_SPEED_LABEL_H  24
#define IM_TTS_UI_SLIDER_H       16
#define IM_TTS_UI_TICKS_H        18
#define IM_TTS_UI_VOLUME_H       28
#define IM_TTS_UI_CTRL_GAP       4
#define IM_TTS_UI_VALUE_W        48
#define IM_TTS_UI_SEL_LABEL_W    84
#define IM_TTS_UI_DIR_BTN_W      96
#define IM_TTS_UI_LIST_MIN_H     60
#define IM_TTS_UI_LIST_HEAD_H    18
#define IM_TTS_UI_LIST_ROW_H     44
#define IM_TTS_UI_LIST_ROW_GAP   2
#define IM_TTS_UI_SETTINGS_PAD   8
#define IM_TTS_UI_SETTINGS_GAP   3
#define IM_TTS_UI_TONE_W         144
#endif

#define IM_TTS_UI_PARAM_LABEL_W  64
#define IM_TTS_UI_PARAM_GAP      6
#define IM_TTS_UI_SPEED_MARK_COUNT 6
#define IM_TTS_UI_SPEED_MARK_STEP  25
#define IM_TTS_UI_SPEED_DEFAULT_INDEX 25

#define IM_TTS_UI_SOURCE_H  (IM_TTS_UI_SOURCE_ROW_H * 2 + IM_TTS_UI_SOURCE_GAP)
#define IM_TTS_UI_CTRL_H    (IM_TTS_UI_SEL_H + IM_TTS_UI_STATE_H + IM_TTS_UI_BTN_H + \
                          2 * IM_TTS_UI_CTRL_GAP)
#define IM_TTS_UI_SETTINGS_H (2 * IM_TTS_UI_SPEED_LABEL_H + IM_TTS_UI_TICKS_H + \
                           IM_TTS_UI_VOLUME_H + \
                           3 * IM_TTS_UI_SETTINGS_GAP + 2 * IM_TTS_UI_SETTINGS_PAD + 2)

#define IM_TTS_UI_COLOR_PAGE     0xE0F0FF
#define IM_TTS_UI_COLOR_PRIMARY  0x3b72c8
#define IM_TTS_UI_COLOR_STOP     0xc86d61
#define IM_TTS_UI_COLOR_TEXT     0x20334a
#define IM_TTS_UI_COLOR_MUTED    0x63758b
#define IM_TTS_UI_COLOR_CARD     0xf8fbfd
#define IM_TTS_UI_COLOR_BORDER   0xc9dbe5
#define IM_TTS_UI_COLOR_SELECT   0xdeebfb

/* The back icon is stored in TTS's own resource directory and remains available when camera configuration is disabled. */
#define IM_TTS_UI_BACK_ICON  "tts/pic/back_20x20.png"

/* Page cache: retain up to three responses; file rows grow dynamically with the loaded count. */
#define IM_TTS_UI_PAGE_SLOTS 3
#define IM_TTS_UI_ROW_POOL   IM_TTS_BATCH_MAX


#define IM_TTS_UI_SPEED_MERGE_MS 80

typedef enum {
    IM_TTS_UI_LANG_ZH = 0,
    IM_TTS_UI_LANG_EN
} im_tts_ui_lang_t;

/* Text table: language switching resets existing widget text without rebuilding the page. */
typedef enum {
    IM_TTS_TXT_TITLE = 0,
    IM_TTS_TXT_SOURCE,
    IM_TTS_TXT_CHOOSE_DIR,
    IM_TTS_TXT_FILES,
    IM_TTS_TXT_SELECTED,
    IM_TTS_TXT_NONE,
    IM_TTS_TXT_READY,
    IM_TTS_TXT_STARTING,
    IM_TTS_TXT_PLAYING,
    IM_TTS_TXT_PAUSING,
    IM_TTS_TXT_PAUSED,
    IM_TTS_TXT_RESUMING,
    IM_TTS_TXT_STOPPING,
    IM_TTS_TXT_STOPPED,
    IM_TTS_TXT_COMPLETE,
    IM_TTS_TXT_ENGINE_LOADING,
    IM_TTS_TXT_ENGINE_READY,
    IM_TTS_TXT_ENGINE_ERROR,
    IM_TTS_TXT_LOADING,
    IM_TTS_TXT_LIST_EMPTY,
    IM_TTS_TXT_ERR_LIST_DISPLAY,
    IM_TTS_TXT_DIR_EMPTY,
    IM_TTS_TXT_DIR_TXT_CHECKING,
    IM_TTS_TXT_DIR_TXT_FOUND,
    IM_TTS_TXT_DIR_TXT_NONE,
    IM_TTS_TXT_DIR_TXT_ERROR,
    IM_TTS_TXT_SD_UNAVAILABLE,
    IM_TTS_TXT_LOAD_NEXT,
    IM_TTS_TXT_LOAD_PREV,
    IM_TTS_TXT_RANGE_MORE,
    IM_TTS_TXT_RANGE_TOTAL,
    IM_TTS_TXT_PLAY,
    IM_TTS_TXT_STOP,
    IM_TTS_TXT_PAUSE,
    IM_TTS_TXT_RESUME,
    IM_TTS_TXT_SPEED,
    IM_TTS_TXT_VOLUME,
    IM_TTS_TXT_TONE,
    IM_TTS_TXT_DIR_TITLE,
    IM_TTS_TXT_DIR_UP,
    IM_TTS_TXT_DIR_CANCEL,
    IM_TTS_TXT_DIR_CONFIRM,
    IM_TTS_TXT_ERR_PARAM,
    IM_TTS_TXT_ERR_PLAY,
    IM_TTS_TXT_MAX
} im_tts_ui_text_id_t;

/* Bounded page cache: each page records its start index, count, more flag, and names. */
typedef struct {
    char     names[IM_TTS_UI_PAGE_SLOTS][IM_TTS_BATCH_MAX][IM_TTS_FILE_NAME_MAX];
    uint32_t start[IM_TTS_UI_PAGE_SLOTS];
    int      count[IM_TTS_UI_PAGE_SLOTS];
    bool     has_more[IM_TTS_UI_PAGE_SLOTS];
    bool     valid[IM_TTS_UI_PAGE_SLOTS];
    int      view;   /* Slot of the currently displayed window; -1 means nothing is displayable yet. */
} im_tts_ui_pager_t;

typedef struct {
    char name[IM_TTS_FILE_NAME_MAX];
    lv_obj_t *obj;
} im_tts_ui_file_row_t;


/* UI page cache: store display data and LVGL objects only; the app owns actual playback state. */
typedef struct {
    im_tts_source_t src;             /* Current Flash/SD source. */
    im_tts_play_state_t play_state;        /* Playback state presented by the latest business event. */
    im_tts_engine_state_t engine_state; /* Latest engine state: loading, ready, or failed. */
    im_tts_ui_lang_t lang;
    int status_id; /* Nonnegative text ID or a negative shared IM_TTS_ERR_* code. */
    char confirmed[IM_TTS_SRC_COUNT][IM_TTS_DIR_PATH_MAX]; /* Confirmed directory for each source. */
    char selected_name[IM_TTS_FILE_NAME_MAX]; /* Selected file name for display only. */
    char selected_path[IM_TTS_FILE_PATH_MAX]; /* Complete path used by playback requests. */
    int speed_index;
    int speed_applied_index;
    uint32_t volume;
    uint32_t volume_applied;
    uint16_t tone_index;
    uint16_t tone_applied_index;
    bool leaving;               /* Do not process new UI actions while leaving the page. */
    bool release_queued;        /* Exactly one RELEASE may be in the service queue. */
    bool released;              /* RELEASED was consumed; all previous UI events have returned. */
    bool return_home;           /* A back-button exit switches pages after confirmation. */
    lv_timer_t *release_timer;  /* Survives widget deletion to retry/finish asynchronous exit. */
    /* File list and directory popup use independent page caches and browse IDs. */
    im_tts_ui_pager_t files;
    uint32_t files_browse_id;
    bool files_busy;
    bool files_empty;
    char files_dir[IM_TTS_DIR_PATH_MAX];
    im_tts_ui_pager_t dirs;
    uint32_t dirs_browse_id;
    bool dirs_busy;
    bool dirs_empty;
    bool dir_open;
    char dir_candidate[IM_TTS_DIR_PATH_MAX];
    bool dir_txt_known;
    bool dir_txt_error;
    bool dir_has_txt;
    /* File rows grow with the actual directory count; directory-popup rows are fixed. */
    im_tts_ui_file_row_t *rows;
    int row_count;
    int row_capacity;
    bool files_updating;
    lv_obj_t * row_next;
    lv_obj_t * selected_row;
    char dir_row_names[IM_TTS_UI_ROW_POOL][IM_TTS_FILE_NAME_MAX];
    lv_obj_t * dir_rows[IM_TTS_UI_ROW_POOL];
    int dir_row_count;
    lv_obj_t * dir_row_prev;
    lv_obj_t * dir_row_next;
    /* The following widgets/timers belong only to this page; cancel timers and clear pointers on exit. */
    lv_obj_t * page;
    lv_obj_t * title;
    lv_obj_t * lang_zh;
    lv_obj_t * lang_en;
    lv_obj_t * source_label;
    lv_obj_t * source_dd;
    lv_obj_t * path_label;
    lv_obj_t * dir_btn;
    lv_obj_t * dir_btn_label;
    lv_obj_t * files_label;
    lv_obj_t * count_label;
    lv_obj_t * list;
    lv_obj_t * list_empty;
    lv_obj_t * selected_label;
    lv_obj_t * selected_value;
    lv_obj_t * state_label;
    lv_obj_t * tone_dd;
    lv_obj_t * tone_label;
    lv_obj_t * main_btn;
    lv_obj_t * main_label;
    lv_obj_t * second_btn;
    lv_obj_t * second_label;
    lv_obj_t * speed_label;
    lv_obj_t * speed_value;
    lv_obj_t * speed_slider;
    lv_obj_t * speed_ticks[IM_TTS_UI_SPEED_MARK_COUNT];
    lv_timer_t * speed_timer;
    lv_obj_t * volume_label;
    lv_obj_t * volume_slider;
    lv_obj_t * volume_value;
    lv_timer_t * volume_timer;
    lv_obj_t * dir_dialog;
    lv_obj_t * dir_title_label;
    lv_obj_t * dir_candidate_label;
    lv_obj_t * dir_txt_status_label;
    lv_obj_t * dir_up_btn;
    lv_obj_t * dir_up_label;
    lv_obj_t * dir_list;
    lv_obj_t * dir_list_empty;
} im_tts_ui_context_t;

/* Private UI APIs: call only on the LVGL thread or while holding the LVGL lock.
 * The page owns context; callers must not retain or access its widget pointers after leaving.
 */
im_tts_ui_context_t *im_tts_ui_context(void);
/* Browsing and playback are independent; browsing is disabled only during stop cleanup or page exit. */
bool im_tts_ui_browse_allowed(void);
const char *im_tts_ui_speed_label(int index);
bool im_tts_ui_valid(lv_obj_t *obj);
const char *im_tts_ui_text(int id);
float im_tts_ui_speed_value(int index);
int im_tts_ui_speed_index_from_value(float speed);
int im_tts_ui_pager_store(im_tts_ui_pager_t *p, const im_tts_ui_browse_result_t *evt);
lv_obj_t *im_tts_ui_button(lv_obj_t *parent, const char *text,
                               lv_coord_t width, lv_coord_t height,
                               lv_event_cb_t cb, lv_obj_t **out_label);
lv_obj_t *im_tts_ui_label(lv_obj_t *parent, const char *text);
lv_obj_t *im_tts_ui_list_row(lv_obj_t *parent, bool with_dot,
                                 lv_event_cb_t cb, const void *user_data,
                                 lv_obj_t **out_label);
lv_obj_t *im_tts_ui_row(lv_obj_t *parent, lv_coord_t height);
void im_tts_ui_dir_open_event_cb(lv_event_t *e);
void im_tts_ui_main_event_cb(lv_event_t *e);
void im_tts_ui_second_event_cb(lv_event_t *e);
void im_tts_ui_source_event_cb(lv_event_t *e);
void im_tts_ui_tone_event_cb(lv_event_t *e);
void im_tts_ui_speed_event_cb(lv_event_t *e);
void im_tts_ui_build_dir_dialog(lv_obj_t *parent);
void im_tts_ui_build_files(lv_obj_t *parent);
void im_tts_ui_dirs_clear_rows(void);
void im_tts_ui_dirs_show(int slot);
void im_tts_ui_files_clear_rows(void);
bool im_tts_ui_files_show(int slot);
void im_tts_ui_highlight(lv_obj_t *row);
void im_tts_ui_hmi_handler(const im_hmi_msg_t *msg);
void im_tts_ui_pager_reset(im_tts_ui_pager_t *p);
void im_tts_ui_render(void);
void im_tts_ui_refresh_speed(void);
void im_tts_ui_refresh_tone_options(void);
void im_tts_ui_request_files(uint32_t cursor);
void im_tts_ui_set_label_text(lv_obj_t *label, const char *text);
void im_tts_ui_speed_timer_cb(lv_timer_t *timer);
int im_tts_ui_volume_apply(void);
void im_tts_ui_volume_restore(void);
void im_tts_ui_volume_timer_cb(lv_timer_t *timer);
void im_tts_ui_volume_event_cb(lv_event_t *e);

#endif /* IM_TTS_UI_INTERNAL_H */
