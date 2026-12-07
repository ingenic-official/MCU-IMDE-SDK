#ifndef IM_TTS_HMI_H
#define IM_TTS_HMI_H

#include "hmi_service.h"
#include "im_tts_types.h"
#include "im_tts_text_select.h"

/*
 * UI -> app commands, carried in im_hmi_msg_t.cmd for IM_HMI_TYPE_TTS. The UI posts a command to the service
 * queue for playback/browsing, matching the other apps' HMI convention; the app's HMI
 * adapter decodes it and calls the matching request API. Posting only means the command was queued -
 * accept/reject is reported back as an app -> UI event.
 */
typedef enum {
    IM_TTS_APP_CMD_PLAY = 0,
    IM_TTS_APP_CMD_PAUSE,
    IM_TTS_APP_CMD_RESUME,
    IM_TTS_APP_CMD_STOP,
    IM_TTS_APP_CMD_BROWSE,
    IM_TTS_APP_CMD_DEINIT /* Exit barrier, queued after the last UI command. */
} im_tts_app_cmd_t;

/* Playback request: copy the complete path on submission; workers do not read the UI's last browse directory. */
typedef struct {
    im_tts_source_t src;             /* Used to revalidate the path's partition. */
    char     path[IM_TTS_FILE_PATH_MAX]; /* Complete TXT path. */
} im_tts_play_request_t;

/* PLAY/BROWSE payload; the outer HMI cmd selects the active union member. */
typedef struct {
    union {
        im_tts_play_request_t play;
        im_tts_browse_request_t browse;
    };
} im_tts_app_request_t;

/* app -> UI events */
typedef enum {
    IM_TTS_UI_CMD_LIST_READY = 0,   /* File batch succeeded; names/cursor/next_cursor/has_more are valid. */
    IM_TTS_UI_CMD_LIST_EMPTY,       /* No matching TXT files in the directory. */
    IM_TTS_UI_CMD_DIR_LIST_READY,   /* Subdirectory batch succeeded. */
    IM_TTS_UI_CMD_DIR_LIST_EMPTY,   /* No subdirectories under the candidate directory. */
    IM_TTS_UI_CMD_SRC_UNAVAILABLE,  /* SD is not mounted or the partition root cannot be opened. */
    IM_TTS_UI_CMD_ENGINE_READY,     /* Engine and model are ready for this session. */
    IM_TTS_UI_CMD_ENGINE_ERROR,     /* Preparation failed; leaving and re-entering reloads the engine. */
    IM_TTS_UI_CMD_PLAY_STARTED,     /* The first PCM frame was written to the player. */
    IM_TTS_UI_CMD_PLAY_PAUSED,      /* Pause was confirmed by the player. */
    IM_TTS_UI_CMD_PLAY_RESUMED,     /* Resume was confirmed by the player. */
    IM_TTS_UI_CMD_PLAY_COMPLETE,    /* Playback completed naturally. */
    IM_TTS_UI_CMD_PLAY_STOPPED,     /* Explicit stop and cleanup completed. */
    IM_TTS_UI_CMD_PARAM_APPLIED,    /* Parameters were sent to the SDK and apply to later synthesis. */
    IM_TTS_UI_CMD_PARAM_ERROR,      /* Parameter update failed; the UI must restore the actual value. */
    IM_TTS_UI_CMD_ERROR,           /* Terminal playback error. */
    IM_TTS_UI_CMD_PLAY_CONTROL_ERROR, /* Pause/resume failed; distinct from browse or terminal playback errors. */
    IM_TTS_UI_CMD_EXIT_APP,         /* Payload-free HMI marker: old producers and preceding UI events are finished. */
    IM_TTS_UI_CMD_BROWSE_ERROR      /* Browse failure/rejection, carrying the request identity. */
} im_tts_ui_cmd_t;

/* Error and parameter events carry this payload; ordinary state events carry none. */
typedef struct {
    int      result;     /* 0 or IM_TTS_ERR_*. */
    float    speed;      /* Applied/requested speed for parameter confirmations/errors. */
    uint16_t tone_id;    /* Applied/requested voice: 0 = female, 1 = male. */
} im_tts_ui_msg_t;

/* Browse results only. The UI keeps the requested directory and uses browse_id
 * to discard batches from an older refresh/scroll request. */
typedef struct {
    uint32_t browse_id;  /* Browse job ID used to discard stale batches. */
    int      result;     /* 0 or IM_TTS_ERR_*. */
    int      kind;       /* im_tts_browse_kind_t. */
    int      count;      /* Number of valid names in this batch. */
    int      has_more;   /* Whether matching entries remain after this batch. */
    uint32_t cursor;     /* Filtered index of the first entry in this batch. */
    uint32_t next_cursor;/* Cursor for the next batch request. */
    int      txt_present; /* Whether directory scanning found at least one TXT. */
    char     names[IM_TTS_BATCH_MAX][IM_TTS_FILE_NAME_MAX]; /* Names in this batch. */
} im_tts_ui_browse_result_t;

/*
 * Typed HMI senders, all defined in im_tts_hmi.c. The outer im_hmi_msg_t.cmd carries
 * the command/event; each sender selects the payload and length from that value.
 * HMI copies nonempty payloads; callers keep ownership and may reuse them on return.
 * All senders return 0 when queued, -1 on failure. Queue acceptance is not playback
 * confirmation; the app reports the outcome later through a UI event.
 */
void im_tts_service_hmi_handler(const im_hmi_msg_t *msg);
/* UI/LVGL thread only. PLAY/BROWSE require request; PAUSE/RESUME/STOP/DEINIT carry none.
 * Retry DEINIT enqueue failures; after it queues, wait for EXIT_APP before reopening. */
int im_tts_ui_send_msg_to_service(im_tts_app_cmd_t cmd,
                                  const im_tts_app_request_t *request);

/* Error/parameter events require status; browse events require result.
 * Other state events carry no payload; unused arguments may be NULL.
 * EXIT_APP remains a payload-free FIFO marker emitted after service teardown.
 * Browse result: LIST_READY/EMPTY, DIR_LIST_READY/EMPTY, SRC_UNAVAILABLE, BROWSE_ERROR. */
int im_tts_app_send_msg_to_ui(im_tts_ui_cmd_t event,
                             const im_tts_ui_msg_t *status,
                             const im_tts_ui_browse_result_t *result);

#endif /* IM_TTS_HMI_H */
