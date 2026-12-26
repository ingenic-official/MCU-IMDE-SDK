/**
 * @file smart_track_app.h
 * @brief Smart-track application lifecycle and shared detection constants.
 */
#ifndef __SMART_TRACK_APP_H__
#define __SMART_TRACK_APP_H__

#include <stdint.h>

/** Name of the smart-track detection worker thread. */
#define SMART_TRACK_APP_NAME "smart_track_det"

/** Maximum target name length accepted by the tracking algorithm. */
#define JZ_SMART_TRACK_MAX_NAME_LENGTH 16
/** Number of frames cached per target by the image buffer. */
#define JZ_SMART_TRACK_FRAME_CAPACITY 2
/** Width of the detection image buffer, in pixels. */
#define JZ_SMART_TRACK_IMG_BUF_WIDTH 640
/** Height of the detection image buffer, in pixels. */
#define JZ_SMART_TRACK_IMG_BUF_HEIGHT 480
/** Maximum number of detections handled per frame. */
#define JZ_SMART_TRACK_DET_MAX_NUM 30U
/** Line width used to draw detection boxes, in pixels. */
#define JZ_SMART_TRACK_DET_DRAW_LINE_WIDTH 30

/** Class id reported for a person detection. */
#define JZ_PERSON_CLASS 0
/** Class id reported for the thumbs up gesture. */
#define JZ_GESTURE_THUMBS_UP 17
/** Class id reported for the OK gesture. */
#define JZ_GESTURE_OK 18
/** Class id reported for the stop gesture. */
#define JZ_GESTURE_STOP 14
/** Path of the combined MGK (ReID + personDet + gestureDet) on the flash filesystem. */
#define JZ_MULTI_OBJ_MODEL_PATH "/fs/smart_track/model/s10_multi_person_ges_reid.mgk"
/** Model type string required by the person detection library. */
#define JZ_PERSON_DET_MODEL_TYPE "personDet"
/** Model type string required by the gesture detection library. */
#define JZ_GESTURE_DET_MODEL_TYPE "gestureDet"

/**
 * @brief debug_tools stage handles for the smart-track pipeline.
 */
typedef struct {
    int module;      /**< Whole-module stage. */
    int person_det;  /**< Person detection stage. */
    int gesture_det; /**< Gesture detection stage. */
    int soft_ae;     /**< Software auto-exposure stage. */
    int save_pic;    /**< Picture saving stage. */
    int rec_all;     /**< Overall recognition stage. */
} jz_smart_track_time_stats;

/**
 * @brief Initialise the smart-track application.
 * @return 0 on success, -1 on failure.
 */
int jz_smart_track_init(void);

/**
 * @brief Start the smart-track application.
 * @return 0 on success, -1 on failure.
 */
int jz_smart_track_start(void);

/**
 * @brief Stop and release the smart-track application.
 * @return 0 on success.
 */
int jz_smart_track_stop(void);

#endif /* __SMART_TRACK_APP_H__ */
