/**
 * @file im_audio_device.h
 * @brief Neutral board-declared audio device table types shared by BSP and middleware.
 */
#ifndef IM_AUDIO_DEVICE_H
#define IM_AUDIO_DEVICE_H

#include "im_audio_buffer_types.h"
#include "im_audio_controller_adapter.h"
#include "im_audio_dai_types.h"
#include "im_audio_transport.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Audio Core direction aliases the Basic Stream direction values. */
typedef im_audio_stream_t audio_direction_t;

#define AUDIO_DIRECTION_PLAYBACK IM_AUDIO_STREAM_PLAYBACK
#define AUDIO_DIRECTION_CAPTURE  IM_AUDIO_STREAM_CAPTURE
#define AUDIO_DIRECTION_LOOP     IM_AUDIO_STREAM_LOOP

/** @brief Hardware lifecycle state of one board-declared Audio Core device. */
typedef enum {
    AUDIO_DEVICE_STATE_RESET = 0U,
    AUDIO_DEVICE_STATE_READY,
    AUDIO_DEVICE_STATE_ERROR,
} audio_device_state_t;

/**
 * @brief Default clock domain shared by every AIC stream on this SoC.
 * @note Domain 0 is the core-local CLINT mtime domain sampled at DMA ISR
 *       entry. Timestamps from different devices are comparable only after
 *       the application establishes clock synchronization (for example PTP
 *       or a shared reference pulse) and assigns a distinct domain id.
 */
#define AUDIO_CLOCK_DOMAIN_LOCAL_MTIME 0U

/** Forward declaration matching the common codec device interface. */
typedef struct audio_codec_device audio_codec_device_t;

/**
 * @brief One fixed controller-to-codec path declared by the selected board.
 *
 * The board owns every referenced object for the Audio Core lifetime. Audio Core writes
 * only the runtime fields (@ref state, @ref configured, @ref active); all
 * other fields are immutable board wiring. A NULL codec endpoint describes a
 * controller-only path (for example PWMA) or a controller-local LOOP path.
 */
typedef struct audio_device {
    /** Immutable unique name used by audio_device_get(). */
    const char *name;
    /** Controller endpoint used by every stream on this device. */
    im_audio_controller_t *controller;
    /** Optional codec endpoint; NULL for controller-only or LOOP devices. */
    audio_codec_device_t *codec;
    /** Single stream direction exposed by this device. */
    audio_direction_t direction;
    /** Fixed serial-bus wiring; NULL for controller-only devices. */
    const im_audio_dai_bus_config_t *dai_bus;
    /** Persistent transport resource used by this direction. */
    const im_audio_stream_transport_t *transport;
    /** Clock-domain identifier assigned to timestamps of this device. */
    uint32_t clock_domain_id;
    /** Audio Core-managed hardware lifecycle state. */
    audio_device_state_t state;
    /** Audio Core-managed: the controller/codec path is configured. */
    bool configured;
    /** Audio Core-managed: the hardware path is currently started. */
    bool active;
} audio_device_t;

/**
 * @brief Board-declared Audio Core device table.
 * @note One selected BSP exposes its static table through
 *       board_audio_config_get() declared in the BSP board_audio.h.
 *       Applications open one device per directional stream.
 */
typedef struct {
    audio_device_t *devices;
    uint32_t device_count;
} board_audio_config_t;

#ifdef __cplusplus
}
#endif

#endif /* IM_AUDIO_DEVICE_H */
