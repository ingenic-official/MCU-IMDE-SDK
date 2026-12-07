#include "lvgl.h"
#include "lv_port_lvgl_mutex.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "im_log.h"
#include "ui_audio_language.h"

/* ==================== Core Configuration (Key Macros for Adjustment) ==================== */
#define SYS_STATUS_BAR_HEIGHT    50
#define CHAT_STATUS_BAR_HEIGHT   50
#define CHAT_BOX_HEIGHT          600    // Visible height of chat box
#define MSG_BOTTOM_MARGIN        30     // Margin from new msg to bottom
#define CHAT_BG_COLOR            0xE0F0FF
#define CHAT_STATUS_BG_COLOR     0xF5F7FA
#define MSG_MAX_COUNT            20     // Max cache entries (limit protection)
#define MAX_SPEECH_LEN           3072
#define STATUS_BAR_MAX_LEN       64
/** @brief Single-message height limit, with a 40 px margin as for multiple messages. */
#define MAX_SCREEN_HEIGHT_THRESH (CHAT_BOX_HEIGHT - MSG_BOTTOM_MARGIN - 40) 

/** @brief Shared spacing between message bubbles and the screen edges. */
// Sender(container right → screen right) = Receiver(container left → screen left)
#define MSG_BOX_SCREEN_MARGIN    15

/** @brief Padding around text inside a message bubble. */
#define MSG_TEXT_PADDING         10

/** @brief Maximum line width as a fraction of the chat box width (0 to 1).
 * For example, 0.66 uses about two thirds of the width for both sides. */
#define MAX_TEXT_WIDTH_RATIO     (3.0/4.0)

#define MSG_ROW_SPACING          15
#define MSG_BG_RADIUS            12
#define SENDER_BG_COLOR          0x97E185
#define RECEIVER_BG_COLOR        0xFFFFFF
#define SENDER_TEXT_COLOR        0x000000
#define RECEIVER_TEXT_COLOR      0x000000
/** @brief Estimated height of a new message, used to limit early removal. */
#define NEW_MSG_ESTIMATE_HEIGHT  (2 * MSG_TEXT_PADDING + 15) 
/** @brief Minimum number of characters to retain when trimming a message. */
#define MIN_RESERVE_CHAR_COUNT   30
/** @brief Number of characters to advance per trimming step. */
#define TRUNCATE_STEP_COUNT      10

// Font compatibility
extern lv_font_t jz_ui_font_16;
#define AUDIO_CHAT_DEFAULT_FONT &jz_ui_font_16

/* ==================== Safety Macros (LVGL 8.3.9 Compatibility) ==================== */
#define LV_OBJ_IS_VALID(obj)      (lv_obj_is_valid(obj))
#define IDX_IS_VALID(idx)         ((idx) < MSG_MAX_COUNT && (idx) != 0xFF)
#define BUF_REMAIN_LEN(buf)       (sizeof(buf) - strlen(buf) - 1)

/* ==================== Chat Message Structure ==================== */
typedef struct {
    uint16_t msg_id;          // Unique ID (larger = newer)
    lv_obj_t *cont;           // Container object
    lv_obj_t *label;          // Text label object
    uint8_t type;             // 0=sender 1=receiver
    lv_coord_t height;        // Message item height
    lv_coord_t width;         // Message item width
    uint8_t is_valid;         // Whether the item is valid
} chat_msg_t;

/* ==================== Global Status ==================== */
static lv_obj_t *original_page = NULL;
static lv_obj_t *chat_status_bar = NULL;
static lv_obj_t *chat_status_label = NULL;
static lv_obj_t *chat_box = NULL;

static chat_msg_t msg_list[MSG_MAX_COUNT] = {0};
static uint8_t msg_count = 0;
static uint16_t next_msg_id = 1;
static lv_coord_t chat_box_w = 0;
static lv_coord_t chat_box_h = CHAT_BOX_HEIGHT;

static uint8_t is_speaking = 0;
static uint8_t cur_speech_type = 0;
static uint16_t cur_speech_id = 0;
static char cur_speech_buf[MAX_SPEECH_LEN] = {0};
/** @brief Atomic guard against reentrant layout updates. */
static volatile uint8_t recalc_in_progress = 0;
/** @brief Atomic guard against reentrant full-text updates. */
static volatile uint8_t full_text_update_in_progress = 0;

/* ==================== Function Prototypes ==================== */
static void chat_recalc_all_msg_pos(void);
static uint8_t chat_create_new_speech(uint8_t type, uint16_t *out_msg_id);
static void chat_remove_oldest_msg(void);
static lv_coord_t chat_calc_total_height(void);
/** @brief Trim the beginning of one message to fit the available height. */
static uint8_t chat_truncate_single_msg_head(chat_msg_t *msg);
void chat_start_speech(uint8_t type);
void chat_set_speech_text(uint8_t type, const char *text);
void chat_append_speech_text(uint8_t type, const char *append_text);
void chat_end_speech(uint8_t type);
void chat_update_status_bar(const char *status);
void chat_ui_init(lv_obj_t *orig_page);
void chat_ui_deinit(void);
static uint8_t chat_get_sorted_valid_msgs(chat_msg_t **sorted_list, uint8_t max_len);
/** @brief Replace the text accumulated for a streamed message. */
void chat_update_speech_full_text(uint8_t type, const char *full_text);

/* ==================== Calculate Total Height of All Valid Messages ==================== */
static lv_coord_t chat_calc_total_height(void) {
    lv_coord_t total = 0;
    for(uint8_t i = 0; i < MSG_MAX_COUNT; i++) {
        if(msg_list[i].is_valid && LV_OBJ_IS_VALID(msg_list[i].cont)) {
            total += msg_list[i].height + MSG_ROW_SPACING;
        }
    }
    if(total > 0) total -= MSG_ROW_SPACING; // No spacing for last item
    return total;
}

/* ==================== Sort Valid Messages by ID ==================== */
static uint8_t chat_get_sorted_valid_msgs(chat_msg_t **sorted_list, uint8_t max_len) {
    if(sorted_list == NULL || max_len == 0) return 0;

    chat_msg_t *valid_msgs[MSG_MAX_COUNT] = {NULL};
    uint8_t valid_count = 0;
    for(uint8_t i = 0; i < MSG_MAX_COUNT; i++) {
        if(msg_list[i].is_valid && LV_OBJ_IS_VALID(msg_list[i].cont)) {
            valid_msgs[valid_count++] = &msg_list[i];
            if(valid_count >= max_len) break;
        }
    }

    /* Sort only when necessary. */
    for(uint8_t i = 0; i < valid_count - 1; i++) {
        uint8_t min_idx = i;
        for(uint8_t j = i + 1; j < valid_count; j++) {
            if(valid_msgs[j]->msg_id < valid_msgs[min_idx]->msg_id) {
                min_idx = j;
            }
        }
        if(min_idx != i) {
            chat_msg_t *tmp = valid_msgs[i];
            valid_msgs[i] = valid_msgs[min_idx];
            valid_msgs[min_idx] = tmp;
        }
    }

    for(uint8_t i = 0; i < valid_count; i++) {
        sorted_list[i] = valid_msgs[i];
    }
    return valid_count;
}

/* ==================== Delete Oldest Message (Precise Positioning) ==================== */
static void chat_remove_oldest_msg(void) {
    if(msg_count == 0) return;

    uint8_t oldest_idx = 0xFF;
    uint16_t oldest_id = 0xFFFF;
    for(uint8_t i = 0; i < MSG_MAX_COUNT; i++) {
        if(msg_list[i].is_valid && LV_OBJ_IS_VALID(msg_list[i].cont) && msg_list[i].msg_id < oldest_id) {
            oldest_id = msg_list[i].msg_id;
            oldest_idx = i;
        }
    }

    /* Recheck the object before deletion. */
    if(oldest_idx == 0xFF || !msg_list[oldest_idx].is_valid || !LV_OBJ_IS_VALID(msg_list[oldest_idx].cont)) {
        IM_LOGE("Skip delete oldest msg: invalid idx or object (idx: %d)\n", oldest_idx);
        return;
    }


    if(oldest_idx != 0xFF && msg_list[oldest_idx].is_valid) {
        /* Avoid blocking animation or task-handler calls while the outer lock is held. */
        if(LV_OBJ_IS_VALID(msg_list[oldest_idx].label)) {
            lv_obj_del(msg_list[oldest_idx].label);
            msg_list[oldest_idx].label = NULL;
        }
        if(LV_OBJ_IS_VALID(msg_list[oldest_idx].cont)) {
            lv_obj_del(msg_list[oldest_idx].cont);
            msg_list[oldest_idx].cont = NULL;
        }
        
        /* Only mark the message invalid; do not perform additional blocking work. */
        msg_list[oldest_idx].is_valid = 0;
        msg_list[oldest_idx].msg_id = 0;
        msg_count--;

        IM_LOGD("Delete oldest message (ID: %d), remaining: %d, total height: %d\n", 
               oldest_id, msg_count, chat_calc_total_height());
    }
}

/** @brief Trim the beginning of a single message while retaining its tail. */
static uint8_t chat_truncate_single_msg_head(chat_msg_t *msg) {
    if(msg == NULL || !msg->is_valid || !LV_OBJ_IS_VALID(msg->cont) || !LV_OBJ_IS_VALID(msg->label)) {
        return 0; /* Invalid message; cannot trim it. */
    }
    if(msg->height <= MAX_SCREEN_HEIGHT_THRESH) {
        return 1; /* The message already fits. */
    }

    /* Read the original text and its length. */
    const char *orig_text = lv_label_get_text(msg->label);
    if(orig_text == NULL || strlen(orig_text) <= MIN_RESERVE_CHAR_COUNT) {
        return 0; /* Too short to trim without crossing the minimum retained length. */
    }
    uint32_t text_len = strlen(orig_text);
    char temp_buf[MAX_SPEECH_LEN] = {0};
    strncpy(temp_buf, orig_text, text_len);

    /* Trim until the message fits or the minimum retained length is reached. */
    lv_coord_t cur_h = msg->height;
    uint32_t truncate_offset = 0; /* Number of characters removed from the start. */
    while(cur_h > MAX_SCREEN_HEIGHT_THRESH && (text_len - truncate_offset) > MIN_RESERVE_CHAR_COUNT) {
        /* Advance by one trimming step. */
        truncate_offset += TRUNCATE_STEP_COUNT;
        if((text_len - truncate_offset) < MIN_RESERVE_CHAR_COUNT) {
            truncate_offset = text_len - MIN_RESERVE_CHAR_COUNT;
        }

        /* Display the remaining text and refresh the layout. */
        lv_label_set_text(msg->label, &temp_buf[truncate_offset]);
        lv_obj_update_layout(msg->label);

        /* Recompute the rendered height. */
        lv_coord_t new_label_h = lv_obj_get_height(msg->label);
        lv_coord_t new_cont_h = new_label_h + 2 * MSG_TEXT_PADDING;
        lv_obj_set_height(msg->cont, new_cont_h);

        /* Update the message height and check whether it fits. */
        cur_h = new_cont_h;
        msg->height = cur_h;
    }

        /* Log the trimming result. */
    if(truncate_offset > 0) {
        //printf("Truncate single msg head (ID: %d), cut %d chars, remain %d chars, new height: %d\n",
        //       msg->msg_id, truncate_offset, text_len - truncate_offset, msg->height);
        return 1; /* Trimming succeeded. */
    } else {
        return 0; /* No trimming was performed. */
    }
}

/** @brief Reposition messages, trimming one oversized message or dropping older messages. */
static void chat_recalc_all_msg_pos(void) {
    /* Use an atomic guard with a memory barrier to prevent reentry. */
    if(__atomic_test_and_set(&recalc_in_progress, __ATOMIC_ACQUIRE)) {
        return;
    }

    if(!LV_OBJ_IS_VALID(chat_box) || msg_count == 0) {
        __atomic_clear(&recalc_in_progress, __ATOMIC_RELEASE);
        return;
    }

    lv_coord_t total_h = chat_calc_total_height();
    uint8_t del_count = 0;

    /* Trim a single oversized message; with multiple messages, remove whole messages. */
    if(msg_count == 1 && total_h > MAX_SCREEN_HEIGHT_THRESH) {
        /* Find the single message and trim its leading text. */
        for(uint8_t i = 0; i < MSG_MAX_COUNT; i++) {
            if(msg_list[i].is_valid && LV_OBJ_IS_VALID(msg_list[i].cont)) {
                chat_truncate_single_msg_head(&msg_list[i]);
                break; /* Only one valid message needs trimming. */
            }
        }
        /* Recompute the total height after trimming. */
        total_h = chat_calc_total_height();
    } else {
        /* Remove the oldest complete message when several messages fill the screen. */
        uint8_t cur_valid_count = chat_get_sorted_valid_msgs(NULL, MSG_MAX_COUNT); /* Count valid messages. */
        IM_LOGD("total_h:%d %d, msg_count:%d del_count:%d cur_valid_count:%d \n",
                    total_h, MAX_SCREEN_HEIGHT_THRESH, msg_count, del_count, cur_valid_count);
        while(total_h > MAX_SCREEN_HEIGHT_THRESH && msg_count > 1 && del_count < 2) {
            /* Leave at least one message in the view. */
            chat_remove_oldest_msg();
            total_h = chat_calc_total_height();
            del_count++;
        }
    }

    /* Reposition the remaining messages. */
    chat_msg_t *sorted_msgs[MSG_MAX_COUNT] = {NULL};
    uint8_t valid_count = chat_get_sorted_valid_msgs(sorted_msgs, MSG_MAX_COUNT);
    if(valid_count == 0) {
        __atomic_clear(&recalc_in_progress, __ATOMIC_RELEASE);
        return;
    }

    // Recalculate total height after deletion
    total_h = chat_calc_total_height();
    // Anchor to bottom: start_y = (visible height - total height)
    lv_coord_t start_y = (MAX_SCREEN_HEIGHT_THRESH - total_h);
    if(start_y < 0) start_y = 0;
    lv_coord_t cur_y = start_y;

    // Update positions one by one (new msg at bottom)
    for(uint8_t i = 0; i < valid_count; i++) {
        chat_msg_t *msg = sorted_msgs[i];
        if(msg == NULL || !msg->is_valid || !LV_OBJ_IS_VALID(msg->cont) || !LV_OBJ_IS_VALID(msg->label)) {
            continue;
        }

        lv_obj_set_y(msg->cont, cur_y);

        /* Use the same horizontal margin for both sides. */
        lv_coord_t cont_x = (msg->type == 0) ? 
            (chat_box_w - msg->width - MSG_BOX_SCREEN_MARGIN - MSG_TEXT_PADDING*2) : 
            MSG_BOX_SCREEN_MARGIN;
        lv_obj_set_x(msg->cont, cont_x);
        
        /* Keep text alignment consistent. */
        lv_obj_set_x(msg->label, MSG_TEXT_PADDING);
        lv_obj_set_style_text_align(msg->label, LV_TEXT_ALIGN_LEFT, 0);

        /* Vertically center the label. */
        lv_coord_t label_h = lv_obj_get_height(msg->label);
        lv_obj_set_y(msg->label, (msg->height - label_h) >> 1); /* Halve the remaining height. */

        cur_y += msg->height + MSG_ROW_SPACING;
    }

    lv_obj_invalidate(chat_box);
    
    /* Release the atomic reentry guard. */
    __atomic_clear(&recalc_in_progress, __ATOMIC_RELEASE);
}

/* ==================== Create New Message (Unified Text Length) ==================== */
static uint8_t chat_create_new_speech(uint8_t type, uint16_t *out_msg_id) {
    if(!LV_OBJ_IS_VALID(chat_box) || out_msg_id == NULL) {
        IM_LOGE("Failed to create message: chat box not initialized\n");
        return 0xFF;
    }

    /* Remove old messages early if the estimated height leaves too little room. */
    lv_coord_t cur_total_h = chat_calc_total_height();
    lv_coord_t est_total_h = cur_total_h + NEW_MSG_ESTIMATE_HEIGHT + MSG_ROW_SPACING + 5; /* 5 px margin. */
    uint8_t del_count = 0;
    /* Remove at most two old messages. */
    while(est_total_h > MAX_SCREEN_HEIGHT_THRESH && msg_count > 0 && del_count < 2) {
        chat_remove_oldest_msg();
        cur_total_h = chat_calc_total_height();
        est_total_h = cur_total_h + NEW_MSG_ESTIMATE_HEIGHT + MSG_ROW_SPACING + 5;
        del_count++;
    }

    /* Reserve one slot when the message array is full. */
    while(msg_count >= MSG_MAX_COUNT - 1) {
        chat_remove_oldest_msg();
    }

    /* Find a free slot. */
    uint8_t new_idx = 0xFF;
    for(uint8_t i = 0; i < MSG_MAX_COUNT; i++) {
        if(!msg_list[i].is_valid && !LV_OBJ_IS_VALID(msg_list[i].cont)) {
            new_idx = i;
            break;
        }
    }
    if(new_idx == 0xFF) {
        IM_LOGE("Failed to create message: no empty slot\n");
        return 0xFF;
    }

    // Initialize message item
    uint16_t new_id = next_msg_id++;
    memset(&msg_list[new_idx], 0, sizeof(chat_msg_t));
    msg_list[new_idx].msg_id = new_id;
    msg_list[new_idx].type = type;
    *out_msg_id = new_id;

    /* Compute the text width. */
    lv_coord_t max_text_width = (lv_coord_t)(chat_box_w * MAX_TEXT_WIDTH_RATIO);
    lv_coord_t label_w = max_text_width - 2 * MSG_TEXT_PADDING;

    /* Create the message container. */
    lv_obj_t *cont = lv_obj_create(chat_box);
    if(!LV_OBJ_IS_VALID(cont)) {
        IM_LOGE("Failed to create container\n");
        return 0xFF;
    }
    lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(cont, 0, 0);
    lv_obj_set_style_bg_opa(cont, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(cont, lv_color_hex(type==0?SENDER_BG_COLOR:RECEIVER_BG_COLOR), 0);
    lv_obj_set_style_border_opa(cont, LV_OPA_0, 0);
    lv_obj_set_style_radius(cont, MSG_BG_RADIUS, 0);
    msg_list[new_idx].cont = cont;

    /* Create the message label. */
    lv_obj_t *label = lv_label_create(cont);
    if(!LV_OBJ_IS_VALID(label)) {
        lv_obj_del(cont);
        msg_list[new_idx].cont = NULL;
        IM_LOGE("Failed to create label\n");
        return 0xFF;
    }
    lv_label_set_text(label, "");
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    /* Set common padding on all sides. */
    lv_obj_set_style_pad_left(label, MSG_TEXT_PADDING, 0);
    lv_obj_set_style_pad_right(label, MSG_TEXT_PADDING, 0);
    lv_obj_set_style_pad_top(label, MSG_TEXT_PADDING, 0);
    lv_obj_set_style_pad_bottom(label, MSG_TEXT_PADDING, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(type==0?SENDER_TEXT_COLOR:RECEIVER_TEXT_COLOR), 0);
    lv_obj_set_style_text_font(label, AUDIO_CHAT_DEFAULT_FONT, 0);
    lv_obj_set_width(label, label_w);
    msg_list[new_idx].label = label;

    /* Compute the message dimensions. */
    lv_obj_update_layout(label);
    lv_coord_t label_h = lv_obj_get_height(label);
    msg_list[new_idx].height = label_h + 2 * MSG_TEXT_PADDING;
    msg_list[new_idx].width = label_w + 2 * MSG_TEXT_PADDING;
    lv_obj_set_size(cont, msg_list[new_idx].width, msg_list[new_idx].height);

    msg_list[new_idx].is_valid = 1;
    msg_count++;

    IM_LOGD("Create message success (ID: %d, type: %s), text width: %d, total height: %d\n", 
           new_id, type==0?"sender":"receiver", label_w, chat_calc_total_height());
    return new_idx;
}

/* Speech-related interfaces. */
void chat_start_speech(uint8_t type) {
    if(is_speaking) {
        chat_end_speech(cur_speech_type);
    }

    is_speaking = 1;
    cur_speech_type = type;
    cur_speech_id = 0;
    memset(cur_speech_buf, 0, sizeof(cur_speech_buf));

    uint16_t new_id = 0;
    uint8_t new_idx = chat_create_new_speech(type, &new_id);
    if(new_idx == 0xFF) {
        is_speaking = 0;
        IM_LOGE("Failed to start speech\n");
        return;
    }
    cur_speech_id = new_id;

    chat_update_status_bar(type == 0 ? UI_AUDIO_CHAT_SPEAKING : UI_AUDIO_CHAT_LISTENING);

    chat_recalc_all_msg_pos();
    IM_LOGD("%s speech start (ID: %d)\n", type==0?"Sender":"Receiver", new_id);
}

void chat_set_speech_text(uint8_t type, const char *text) {
    if(!is_speaking || type != cur_speech_type || cur_speech_id == 0 || text == NULL || strlen(text) == 0) {
        return;
    }

    uint8_t cur_idx = 0xFF;
    for(uint8_t i = 0; i < MSG_MAX_COUNT; i++) {
        if(msg_list[i].is_valid && LV_OBJ_IS_VALID(msg_list[i].cont) && msg_list[i].msg_id == cur_speech_id) {
            cur_idx = i;
            break;
        }
    }
    if(cur_idx == 0xFF) return;

    /* Copy the replacement text. */
    size_t text_len = strlen(text);
    if(text_len >= BUF_REMAIN_LEN(cur_speech_buf)) {
        text_len = BUF_REMAIN_LEN(cur_speech_buf);
    }
    strncpy(cur_speech_buf, text, text_len);
    cur_speech_buf[text_len] = '\0';

    lv_obj_t *label = msg_list[cur_idx].label;
    if(!LV_OBJ_IS_VALID(label)) return;
    lv_label_set_text(label, cur_speech_buf);

    /* Recompute the message height. */
    lv_obj_update_layout(label);
    lv_coord_t label_h = lv_obj_get_height(label);
    msg_list[cur_idx].height = label_h + 2 * MSG_TEXT_PADDING;
    lv_obj_set_height(msg_list[cur_idx].cont, msg_list[cur_idx].height);

    chat_recalc_all_msg_pos();
}

void chat_append_speech_text(uint8_t type, const char *append_text) {
    if(!is_speaking || type != cur_speech_type || cur_speech_id == 0 || append_text == NULL || strlen(append_text) == 0) {
        return;
    }

    uint8_t cur_idx = 0xFF;
    for(uint8_t i = 0; i < MSG_MAX_COUNT; i++) {
        if(msg_list[i].is_valid && LV_OBJ_IS_VALID(msg_list[i].cont) && msg_list[i].msg_id == cur_speech_id) {
            cur_idx = i;
            break;
        }
    }
    if(cur_idx == 0xFF) return;

    /* Append the new text. */
    size_t remain_len = BUF_REMAIN_LEN(cur_speech_buf);
    if(remain_len == 0) return;
    size_t append_len = strlen(append_text);
    if(append_len > remain_len) append_len = remain_len;
    strncat(cur_speech_buf, append_text, append_len);

    lv_obj_t *label = msg_list[cur_idx].label;
    if(!LV_OBJ_IS_VALID(label)) return;
    lv_label_set_text(label, cur_speech_buf);

    /* Recompute the message height. */
    lv_obj_update_layout(label);
    lv_coord_t label_h = lv_obj_get_height(label);
    msg_list[cur_idx].height = label_h + 2 * MSG_TEXT_PADDING;
    lv_obj_set_height(msg_list[cur_idx].cont, msg_list[cur_idx].height);

    chat_recalc_all_msg_pos();
}

/** @brief Replace the text accumulated for a streamed speech message. */
void chat_update_speech_full_text(uint8_t type, const char *full_text) {
    /* Prevent reentry using an atomic guard. */
    if(__atomic_test_and_set(&full_text_update_in_progress, __ATOMIC_ACQUIRE)) {
        IM_LOGD("Skip full text update: update in progress (cur_type: %d, req_type: %d)\n", cur_speech_type, type);
        return;
    }

    /* Validate the text before checking the conversation state. */
    if(full_text == NULL || strlen(full_text) == 0) {
        IM_LOGD("Skip full text update: empty full text (cur_type: %d, req_type: %d)\n", cur_speech_type, type);
        __atomic_clear(&full_text_update_in_progress, __ATOMIC_RELEASE);
        return;
    }

    /* Check that the chat UI is available. */
    if(!LV_OBJ_IS_VALID(chat_box)) {
        IM_LOGD("Skip full text update: chat box invalid (cur_type: %d, req_type: %d)\n", cur_speech_type, type);
        __atomic_clear(&full_text_update_in_progress, __ATOMIC_RELEASE);
        return;
    }

    /* Start a speech session if none is active. */
    if(!is_speaking || cur_speech_id == 0) {
        IM_LOGD("Full text update: no active speech, start new speech (req_type: %d)\n", type);
        chat_start_speech(type);
        /* Verify that the session started. */
        if(!is_speaking || cur_speech_id == 0) {
            IM_LOGD("Skip full text update: failed to start new speech (req_type: %d)\n", type);
            __atomic_clear(&full_text_update_in_progress, __ATOMIC_RELEASE);
            return;
        }
    }

    /* Switch speech sessions if the message type changed. */
    if(type != cur_speech_type) {
        printf("Full text update: speech type change (cur_type: %d → req_type: %d)\n", cur_speech_type, type);
        chat_start_speech(type);
        if(!is_speaking || cur_speech_id == 0) {
           IM_LOGD("Skip full text update: failed to change speech type (cur_type: %d, req_type: %d)\n", cur_speech_type, type);
            __atomic_clear(&full_text_update_in_progress, __ATOMIC_RELEASE);
            return;
        }
    }

    /* Find the message slot for the current speech session. */
    uint8_t cur_idx = 0xFF;
    for(uint8_t i = 0; i < MSG_MAX_COUNT; i++) {
    /* Validate the slot and its LVGL objects before accessing them. */
        if(msg_list[i].is_valid && LV_OBJ_IS_VALID(msg_list[i].cont) && 
           LV_OBJ_IS_VALID(msg_list[i].label) && msg_list[i].msg_id == cur_speech_id) {
            cur_idx = i;
            break;
        }
    }
    if(cur_idx == 0xFF) {
        IM_LOGD("Skip full text update: cannot find msg (ID: %d, cur_type: %d, req_type: %d)\n", 
               cur_speech_id, cur_speech_type, type);
        __atomic_clear(&full_text_update_in_progress, __ATOMIC_RELEASE);
        return;
    }

    /* Copy only the text that fits in the buffer. */
    size_t full_text_len = strlen(full_text);
    size_t buf_size = sizeof(cur_speech_buf);
    int full_text_offset = 0;
    if(full_text_len >= buf_size) {
        full_text_offset = full_text_len - buf_size;
        full_text_len = buf_size - 1;
        IM_LOGD("Warn: full text too long, truncate to %zu bytes (ID: %d)\n", full_text_len, cur_speech_id);
    }
    memset(cur_speech_buf, 0, buf_size);
    strncpy(cur_speech_buf, full_text + full_text_offset, full_text_len);
    cur_speech_buf[full_text_len] = '\0';

    /* Recheck the label before updating it. */
    lv_obj_t *label = msg_list[cur_idx].label;
    lv_obj_t *cont = msg_list[cur_idx].cont;
    if(!LV_OBJ_IS_VALID(label) || !LV_OBJ_IS_VALID(cont)) {
        IM_LOGI("Skip full text update: label/cont invalid (ID: %d, idx: %d)\n", cur_speech_id, cur_idx);
        __atomic_clear(&full_text_update_in_progress, __ATOMIC_RELEASE);
        return;
    }

    lv_label_set_text(label, cur_speech_buf);
    lv_obj_update_layout(label);

    /* Update the message height. */
    lv_coord_t label_h = lv_obj_get_height(label);
    msg_list[cur_idx].height = label_h + 2 * MSG_TEXT_PADDING;
    lv_obj_set_height(cont, msg_list[cur_idx].height);

    /* Recompute the layout using its own reentry guard. */
    chat_recalc_all_msg_pos();

    /* Release the full-text update guard. */
    __atomic_clear(&full_text_update_in_progress, __ATOMIC_RELEASE);
    //printf("Full text update success (ID: %d, type: %d, text len: %zu)\n", cur_speech_id, type, full_text_len);
}

void chat_end_speech(uint8_t type) {
    if(!is_speaking || type != cur_speech_type || cur_speech_id == 0) return;

    is_speaking = 0;
    uint16_t temp_id = cur_speech_id;
    cur_speech_id = 0;
    memset(cur_speech_buf, 0, sizeof(cur_speech_buf));

    chat_recalc_all_msg_pos();

    #if 0
    char status[STATUS_BAR_MAX_LEN] = {0};
    snprintf(status, sizeof(status), "%s", type==0?"Sender":"Receiver");
    chat_update_status_bar(status);
    #endif

    IM_LOGD("%s speech end (ID: %d)\n", type==0?"Sender":"Receiver", temp_id);
}

/* ==================== UI Init/Deinit ==================== */
void chat_ui_init(lv_obj_t *orig_page) {
    if(!LV_OBJ_IS_VALID(orig_page)) {
       IM_LOGE("Init failed: invalid page object\n");
        return;
    }

    /* Clear old messages. */
    for(uint8_t i = 0; i < MSG_MAX_COUNT; i++) {
        if(LV_OBJ_IS_VALID(msg_list[i].label)) lv_obj_del(msg_list[i].label);
        if(LV_OBJ_IS_VALID(msg_list[i].cont)) lv_obj_del(msg_list[i].cont);
        msg_list[i].is_valid = 0;
        msg_list[i].label = NULL;
        msg_list[i].cont = NULL;
    }
    msg_count = 0;
    next_msg_id = 1;
    is_speaking = 0;
    recalc_in_progress = 0;
    /* Initialize the reentry guard. */
    full_text_update_in_progress = 0;

    original_page = orig_page;
    chat_box_w = lv_obj_get_width(original_page);
    if(chat_box_w <= 0) chat_box_w = 480;

    chat_status_bar = lv_obj_create(original_page);
    if(!LV_OBJ_IS_VALID(chat_status_bar)) return;
    lv_coord_t status_bar_w = (lv_coord_t)(chat_box_w * (2.0/5.0));
    lv_obj_set_size(chat_status_bar, status_bar_w, CHAT_STATUS_BAR_HEIGHT);
    lv_obj_align(chat_status_bar, LV_ALIGN_TOP_MID, 0, SYS_STATUS_BAR_HEIGHT);
    lv_obj_set_style_bg_opa(chat_status_bar, LV_OPA_0, 0);
    lv_obj_set_style_border_opa(chat_status_bar, LV_OPA_0, 0);
    lv_obj_set_style_border_width(chat_status_bar, 0, 0);
    lv_obj_set_style_radius(chat_status_bar, 0, 0);
    lv_obj_set_style_pad_all(chat_status_bar, 0, 0);
    lv_obj_clear_flag(chat_status_bar, LV_OBJ_FLAG_SCROLLABLE);

    /* Create the status label. */
    chat_status_label = lv_label_create(chat_status_bar);
    if(!LV_OBJ_IS_VALID(chat_status_label)) {
        lv_obj_del(chat_status_bar);
        chat_status_bar = NULL;
        return;
    }
    lv_label_set_text(chat_status_label, UI_AUDIO_CHAT_CONNECTING);
    lv_label_set_long_mode(chat_status_label, LV_LABEL_LONG_CLIP);
    /* Set common label padding on all sides. */
    lv_obj_set_style_text_align(chat_status_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_align(chat_status_label, LV_ALIGN_CENTER, 0);
    lv_obj_align(chat_status_label, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_pad_all(chat_status_label, 0, 0);
    lv_obj_set_style_text_font(chat_status_label, AUDIO_CHAT_DEFAULT_FONT, 0);

    /* Create the chat box. */
    chat_box = lv_obj_create(original_page);
    if(!LV_OBJ_IS_VALID(chat_box)) {
        lv_obj_del(chat_status_label);
        lv_obj_del(chat_status_bar);
        chat_status_label = NULL;
        chat_status_bar = NULL;
        return;
    }
    lv_obj_set_size(chat_box, chat_box_w, chat_box_h);
    lv_obj_set_pos(chat_box, 0, SYS_STATUS_BAR_HEIGHT + CHAT_STATUS_BAR_HEIGHT);
    lv_obj_set_style_bg_color(chat_box, lv_color_hex(CHAT_BG_COLOR), 0);
    lv_obj_set_style_border_opa(chat_box, LV_OPA_0, 0);
    lv_obj_clear_flag(chat_box, LV_OBJ_FLAG_SCROLLABLE);

    IM_LOGD("Chat UI init success (width: %d, status bar width: %d)\n", chat_box_w, status_bar_w);
}

void chat_update_status_bar(const char *status) {
    if(!LV_OBJ_IS_VALID(chat_status_label)) return;
    
    char safe_status[STATUS_BAR_MAX_LEN] = {0};
    const char *s = (status == NULL) ? UI_AUDIO_CHAT_CONNECTING : status;
    strncpy(safe_status, s, sizeof(safe_status)-1);
    
    lv_label_set_text(chat_status_label, safe_status);
    lv_obj_update_layout(chat_status_label);
    lv_obj_invalidate(chat_status_bar);
    IM_LOGD("update chat status bar, %s \n", safe_status);
}

void chat_ui_deinit(void) {
    lv_anim_del_all();
    recalc_in_progress = 1;
    /* Block updates while tearing down the chat UI. */
    full_text_update_in_progress = 1;

    for(uint8_t i = 0; i < MSG_MAX_COUNT; i++) {
        if(LV_OBJ_IS_VALID(msg_list[i].label)) lv_obj_del(msg_list[i].label);
        if(LV_OBJ_IS_VALID(msg_list[i].cont)) lv_obj_del(msg_list[i].cont);
        msg_list[i].is_valid = 0;
        msg_list[i].label = NULL;
        msg_list[i].cont = NULL;
    }
    msg_count = 0;

    /* Delete the UI objects. */
    if(LV_OBJ_IS_VALID(chat_status_label)) lv_obj_del(chat_status_label);
    if(LV_OBJ_IS_VALID(chat_status_bar)) lv_obj_del(chat_status_bar);
    if(LV_OBJ_IS_VALID(chat_box)) lv_obj_del(chat_box);

    /* Reset the chat state. */
    original_page = NULL;
    chat_status_label = NULL;
    chat_status_bar = NULL;
    chat_box = NULL;
    is_speaking = 0;
    cur_speech_id = 0;
    recalc_in_progress = 0;
    full_text_update_in_progress = 0;
    memset(cur_speech_buf, 0, sizeof(cur_speech_buf));

   IM_LOGI("Chat UI deinit success\n");
}
