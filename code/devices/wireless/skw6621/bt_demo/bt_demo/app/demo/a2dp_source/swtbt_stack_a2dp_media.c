/* Worker-fed signed 16-bit PCM -> upstream Bluedroid SBC encoder -> A2DP RTP.
 * The Host consumes a bounded queue; file reads and decoding run on a worker.
 * Upstream codec sources retain their original licenses and are not modified.
 */
#define BTSTACK_FILE__ "swtbt_stack_a2dp_media.c"

#include <stdio.h>
#include <string.h>

#include "btstack_config.h"
#include "btstack_event.h"
#include "btstack_run_loop.h"
#include "classic/a2dp_source.h"
#include "classic/btstack_sbc.h"
#include "im_bt_audio_source.h"
#include "swtbt_stack_a2dp_media.h"
#include "swtbt_stack_a2dp_source.h"

#define IM_BT_MEDIA_TIMER_MS 10U
#define IM_BT_MEDIA_BACKLOG_MS 100U
#define IM_BT_MEDIA_SEND_TIMEOUT_MS 1000U
#define IM_BT_MEDIA_MAX_SEND_ERRORS 8U
#define IM_BT_MEDIA_STORAGE_BYTES 1024U
#define IM_BT_MEDIA_SBC_FRAMES_MAX 15U
#define IM_BT_MEDIA_SBC_AUDIO_FRAMES 128U
#define IM_BT_MEDIA_PCM_CHANNELS 2U
/* HCI_ACL_PAYLOAD_SIZE includes the L2CAP header. Reserve its 4 bytes and
 * the 12-byte RTP header, then include the 1-byte SBC media header below. */
#define IM_BT_MEDIA_HOST_PAYLOAD_BYTES (HCI_ACL_PAYLOAD_SIZE - 4U - 12U)

static struct {
    swtbt_stack_sbc_encoder_state_t encoder;
    swtbt_stack_timer_source_t timer;
    uint16_t cid;
    uint16_t rate;
    uint16_t frame_bytes;
    uint16_t payload_limit;
    uint16_t pending_bytes;
    uint8_t seid;
    uint8_t bitpool;
    uint8_t configured;
    uint8_t streaming;
    uint8_t waiting;
    uint8_t pending_frames;
    uint8_t send_errors;
    uint32_t epoch;
    uint32_t last_tick;
    uint32_t fraction;
    uint32_t samples_due;
    uint32_t request_at;
    uint32_t timestamp;
    uint32_t packets;
    uint32_t frames;
    uint32_t errors;
    uint32_t dropped_samples;
    uint32_t eof_since;
    int16_t pcm[IM_BT_MEDIA_SBC_AUDIO_FRAMES * IM_BT_MEDIA_PCM_CHANNELS];
    uint8_t payload[IM_BT_MEDIA_STORAGE_BYTES];
} media;

static void (*media_error_handler)(void);

void swtbt_stack_a2dp_media_stop(void)
{
    media.streaming = 0;
    media.waiting = 0;
    media.pending_frames = 0;
    media.pending_bytes = 0;
    media.samples_due = 0;
    media.fraction = 0;
    media.epoch++;
    swtbt_stack_run_loop_remove_timer(&media.timer);
}

void swtbt_stack_a2dp_media_rewind(void)
{
    swtbt_stack_a2dp_media_stop();
    im_bt_audio_source_reset(false);
}

void swtbt_stack_a2dp_media_reset(void)
{
    swtbt_stack_a2dp_media_rewind();
    media.timestamp = 0;
    media.configured = 0;
    im_bt_audio_source_reset(true);
    media.cid = 0;
    media.seid = 0;
}

static void fail_media(const char *reason)
{
    swtbt_stack_a2dp_media_stop();
    printf("[swtbt_stack_a2dp_media] stopped: %s; inspect status before restarting\n", reason);
    if (media_error_handler != NULL) {
        media_error_handler();
    }
}

void swtbt_stack_a2dp_media_set_error_handler(void (*handler)(void))
{
    media_error_handler = handler;
}

static void request_send(void)
{
    if (!media.streaming || media.waiting || media.pending_bytes == 0) {
        return;
    }
    media.waiting = 1;
    media.request_at = swtbt_stack_run_loop_get_time_ms();
    a2dp_source_stream_endpoint_request_can_send_now(media.cid, media.seid);
}

static void build_packet(void)
{
    uint32_t frames = media.samples_due / IM_BT_MEDIA_SBC_AUDIO_FRAMES;
    uint32_t fitting = (media.payload_limit - 1U) / media.frame_bytes;
    unsigned int i;
    if (frames > fitting) {
        frames = fitting;
    }
    if (frames > IM_BT_MEDIA_SBC_FRAMES_MAX) {
        frames = IM_BT_MEDIA_SBC_FRAMES_MAX;
    }
    if (frames == 0) {
        return;
    }
    for (i = 0; i < frames; i++) {
        if (im_bt_audio_source_read(media.pcm, IM_BT_MEDIA_SBC_AUDIO_FRAMES) != IM_OK) {
            break;
        }
        swtbt_stack_sbc_encoder_process_data(media.pcm);
        memcpy(&media.payload[1U + i * media.frame_bytes], swtbt_stack_sbc_encoder_sbc_buffer(),
               media.frame_bytes);
    }
    frames = i;
    if (frames == 0U) {
        /* Do not accumulate a burst while the file worker is starved. */
        media.samples_due = 0U;
        return;
    }
    media.payload[0] = (uint8_t)frames;
    media.samples_due -= frames * IM_BT_MEDIA_SBC_AUDIO_FRAMES;
    media.pending_frames = (uint8_t)frames;
    media.pending_bytes = (uint16_t)(1U + frames * media.frame_bytes);
}

static void timer_handler(swtbt_stack_timer_source_t *timer)
{
    uint32_t now;
    uint32_t elapsed;
    uint32_t limit;
    uint64_t accumulated;
    uint64_t due;
    (void)timer;
    if (!media.streaming) {
        return;
    }
    im_bt_audio_source_status_t input;
    (void)im_bt_audio_source_status_get(&input);
    now = swtbt_stack_run_loop_get_time_ms();
    if (!media.pending_bytes && input.eos && input.buffered_frames == 0U) {
        if (media.eof_since == 0U) {
            media.eof_since = now;
        }
        if (now - media.eof_since >= 150U) {
            (void)swtbt_stack_a2dp_pause_on_host();
            swtbt_stack_a2dp_media_stop();
            return;
        }
    }
    elapsed = now - media.last_tick;
    media.last_tick = now;
    accumulated = (uint64_t)elapsed * media.rate + media.fraction;
    media.fraction = (uint32_t)(accumulated % 1000U);
    due = media.samples_due + accumulated / 1000U;
    limit = media.rate * IM_BT_MEDIA_BACKLOG_MS / 1000U;
    if (due > limit) {
        uint64_t dropped = due - limit;
        uint64_t total = media.dropped_samples + dropped;
        media.dropped_samples = total > UINT32_MAX ? UINT32_MAX : (uint32_t)total;
        due = limit;
    }
    media.samples_due = (uint32_t)due;
    if (media.waiting && now - media.request_at >= IM_BT_MEDIA_SEND_TIMEOUT_MS) {
        media.errors++;
        fail_media("CAN_SEND_NOW timeout");
        return;
    }
    if (!media.pending_bytes) {
        build_packet();
    }
    /* Arm before requesting; the L2CAP grant can be synchronous. */
    swtbt_stack_run_loop_set_timer(&media.timer, IM_BT_MEDIA_TIMER_MS);
    swtbt_stack_run_loop_add_timer(&media.timer);
    request_send();
}

bool swtbt_stack_a2dp_media_configure(const uint8_t *event)
{
    uint16_t rate;
    uint8_t mode;
    uint8_t channels;
    uint8_t bitpool_min;
    uint8_t bitpool_max;
    swtbt_stack_sbc_channel_mode_t encoder_mode;
    swtbt_stack_a2dp_media_reset();
    if (event == NULL || event[0] != HCI_EVENT_A2DP_META || event[1] < 16 ||
        event[2] != A2DP_SUBEVENT_SIGNALING_MEDIA_CODEC_SBC_CONFIGURATION) {
        return false;
    }
    rate = a2dp_subevent_signaling_media_codec_sbc_configuration_get_sampling_frequency(event);
    mode = a2dp_subevent_signaling_media_codec_sbc_configuration_get_channel_mode(event);
    channels = a2dp_subevent_signaling_media_codec_sbc_configuration_get_num_channels(event);
    bitpool_min =
        a2dp_subevent_signaling_media_codec_sbc_configuration_get_min_bitpool_value(event);
    bitpool_max =
        a2dp_subevent_signaling_media_codec_sbc_configuration_get_max_bitpool_value(event);
    if ((rate != 44100 && rate != 48000) || channels != 2 ||
        a2dp_subevent_signaling_media_codec_sbc_configuration_get_media_type(event) !=
            AVDTP_AUDIO ||
        a2dp_subevent_signaling_media_codec_sbc_configuration_get_block_length(event) != 16 ||
        a2dp_subevent_signaling_media_codec_sbc_configuration_get_subbands(event) != 8 ||
        a2dp_subevent_signaling_media_codec_sbc_configuration_get_allocation_method(event) !=
            AVDTP_SBC_ALLOCATION_METHOD_LOUDNESS ||
        bitpool_min < 2 || bitpool_min > bitpool_max || bitpool_max > 53) {
        return false;
    }
    if (mode == AVDTP_CHANNEL_MODE_STEREO) {
        encoder_mode = SBC_CHANNEL_MODE_STEREO;
    } else if (mode == AVDTP_CHANNEL_MODE_JOINT_STEREO) {
        encoder_mode = SBC_CHANNEL_MODE_JOINT_STEREO;
    } else {
        return false;
    }
    media.cid = a2dp_subevent_signaling_media_codec_sbc_configuration_get_a2dp_cid(event);
    media.seid = a2dp_subevent_signaling_media_codec_sbc_configuration_get_local_seid(event);
    if (media.cid == 0 || media.seid == 0 || media.seid > 0x3e) {
        return false;
    }
    media.rate = rate;
    media.bitpool = bitpool_max;
    swtbt_stack_sbc_encoder_init(&media.encoder, SBC_MODE_STANDARD, 16, 8,
                                 SBC_ALLOCATION_METHOD_LOUDNESS, rate, bitpool_max, encoder_mode);
    /* This encoder computes u16PacketLength only when packing a frame, not
     * during Init. Prime with silence before doing any MTU arithmetic. */
    memset(media.pcm, 0, sizeof(media.pcm));
    swtbt_stack_sbc_encoder_process_data(media.pcm);
    media.frame_bytes = swtbt_stack_sbc_encoder_sbc_buffer_length();
    if (media.frame_bytes == 0 ||
        swtbt_stack_sbc_encoder_num_audio_frames() != IM_BT_MEDIA_SBC_AUDIO_FRAMES) {
        return false;
    }
    media.packets = 0;
    media.frames = 0;
    media.errors = 0;
    media.dropped_samples = 0;
    media.send_errors = 0;
    media.configured = 1;
    im_bt_audio_source_configure(rate);
    media.timer.process = timer_handler;
    printf("[swtbt_stack_a2dp_media] SBC rate=%u stereo=%s bitpool=%u frame=%u bytes; file PCM\n",
           media.rate, mode == AVDTP_CHANNEL_MODE_STEREO ? "stereo" : "joint", media.bitpool,
           media.frame_bytes);
    return true;
}

bool swtbt_stack_a2dp_media_start(uint16_t cid, uint8_t seid)
{
    int limit;
    if (!media.configured || cid != media.cid || seid != media.seid) {
        return false;
    }
    if (media.streaming) {
        return true;
    }
    limit = a2dp_max_media_payload_size(cid, seid);
    if (limit > (int)IM_BT_MEDIA_STORAGE_BYTES) {
        limit = IM_BT_MEDIA_STORAGE_BYTES;
    }
    if (limit > (int)IM_BT_MEDIA_HOST_PAYLOAD_BYTES) {
        limit = IM_BT_MEDIA_HOST_PAYLOAD_BYTES;
    }
    if (limit <= (int)media.frame_bytes) {
        return false;
    }
    media.payload_limit = (uint16_t)limit;
    media.pending_bytes = 0;
    media.pending_frames = 0;
    media.waiting = 0;
    media.send_errors = 0;
    media.samples_due = 0;
    media.fraction = 0;
    media.eof_since = 0U;
    media.last_tick = swtbt_stack_run_loop_get_time_ms();
    media.streaming = 1;
    media.epoch++;
    swtbt_stack_run_loop_set_timer(&media.timer, IM_BT_MEDIA_TIMER_MS);
    swtbt_stack_run_loop_add_timer(&media.timer);
    return true;
}

void swtbt_stack_a2dp_media_can_send_now(uint16_t cid, uint8_t seid)
{
    uint8_t status;
    uint32_t epoch;
    if (!media.streaming || !media.waiting || cid != media.cid || seid != media.seid ||
        !media.pending_bytes) {
        return;
    }
    media.waiting = 0;
    epoch = media.epoch;
    status = a2dp_source_stream_send_media_payload_rtp(media.cid, media.seid, 0, media.timestamp,
                                                       media.payload, media.pending_bytes);
    if (media.epoch != epoch || !media.streaming) {
        return;
    }
    if (status != ERROR_CODE_SUCCESS) {
        media.errors++;
        if (++media.send_errors >= IM_BT_MEDIA_MAX_SEND_ERRORS) {
            fail_media("repeated media send failure");
        }
        /* Keep the same encoded packet/timestamp. Retry on the next tick,
         * never recursively inside a synchronous CAN_SEND_NOW callback. */
        return;
    }
    media.send_errors = 0;
    media.packets++;
    media.frames += media.pending_frames;
    media.timestamp += media.pending_frames * IM_BT_MEDIA_SBC_AUDIO_FRAMES;
    media.pending_bytes = 0;
    media.pending_frames = 0;
}

void swtbt_stack_a2dp_media_status(void)
{
    printf("[swtbt_stack_a2dp_media] configured=%u streaming=%u rate=%u bitpool=%u "
           "frame_bytes=%u payload_limit=%u packets=%lu frames=%lu errors=%lu "
           "dropped_samples=%lu timestamp=%lu waiting=%u\n",
           media.configured, media.streaming, media.rate, media.bitpool, media.frame_bytes,
           media.payload_limit, (unsigned long)media.packets, (unsigned long)media.frames,
           (unsigned long)media.errors, (unsigned long)media.dropped_samples,
           (unsigned long)media.timestamp, media.waiting);
}
