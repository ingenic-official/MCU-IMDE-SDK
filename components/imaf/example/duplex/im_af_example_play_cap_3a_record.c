#include <os.h>
#include <stdio.h>
#include <string.h>
#include "im_af_cap.h"
#include "im_af_examples.h"
#include "im_af_player.h"
#include "im_log.h"

/* The playback source must be 16 kHz mono S16LE: enable_fmt_conv is off, so
 * the file format has to match the fixed player output format.
 * TEMP(clock test C2): play the raw 16 kHz PCM file instead of the WAV. To go
 * back to the WAV test source, uncomment the two WAV lines and comment out the
 * two PCM lines below. */
// #define IM_AF_EXAMPLE_DUPLEX_3A_PLAY_PATH "/mscblk1p0/3a_test.wav"
// #define IM_AF_EXAMPLE_DUPLEX_3A_PLAY_FILE_TYPE IM_AF_PLAYER_FILE_TYPE_WAV
#define IM_AF_EXAMPLE_DUPLEX_3A_PLAY_PATH "/mscblk1p0/mono_s16le_16000.pcm"
#define IM_AF_EXAMPLE_DUPLEX_3A_PLAY_FILE_TYPE IM_AF_PLAYER_FILE_TYPE_PCM
#define IM_AF_EXAMPLE_DUPLEX_3A_CAP_PATH \
    "/mscblk1p0/3a/im_af_cap_raw_s16le_16k.pcm"
#define IM_AF_EXAMPLE_DUPLEX_3A_LOOP_PATH \
    "/mscblk1p0/3a/im_af_loopback_s16le_16k.pcm"
#define IM_AF_EXAMPLE_DUPLEX_3A_PROCESSED_PATH \
    "/mscblk1p0/3a/im_af_cap_3a_s16le_16k.pcm"
/* The 3A tuning file ships in the resource fs, so no SD card is required. */
#define IM_AF_EXAMPLE_DUPLEX_3A_INI_PATH "/fs/audio/config/voxa.ini"
/* Play the source file once and record the whole run (up to 15 minutes) of the
 * cap, loop and 3A outputs. */
#define IM_AF_EXAMPLE_DUPLEX_3A_RECORD_MS (1u * 10u * 1000u)
/* Hard cap of the record loop: the nominal window plus margin, so a playback
 * that ends right at 15 minutes is terminated by the COMPLETE event instead of
 * being cut off by the window expiring first. */
#define IM_AF_EXAMPLE_DUPLEX_3A_RECORD_MAX_MS \
    (IM_AF_EXAMPLE_DUPLEX_3A_RECORD_MS + 5000u)
/* After a playback COMPLETE the capture keeps running for this long, so the
 * frames still in the 3A pipeline and the writer queue are recorded too. */
#define IM_AF_EXAMPLE_DUPLEX_3A_RECORD_TAIL_MS 500u
/* Progress log interval while recording; the run lasts 15 minutes. */
#define IM_AF_EXAMPLE_DUPLEX_3A_PROGRESS_MS 60000u
#define IM_AF_EXAMPLE_DUPLEX_3A_POLL_MS 10u
#define IM_AF_EXAMPLE_DUPLEX_3A_PLAYER_START_TIMEOUT_MS 3000u
/* Capture keeps running for this long after playback stops, so the LOOP
 * re-arm and the reference path are exercised in the log. */
#define IM_AF_EXAMPLE_DUPLEX_3A_PLAYER_STOPPED_MS 200u
/* TEMP(test): 0 = normal duplex 3A recording; 1 = playback only (no cap, no
 * 3A, no SD); 2 = full duplex 3A chain but no SD files or writes. Used to tell
 * which part of the workload starves the AIC playback ring. */
#define IM_AF_EXAMPLE_DUPLEX_3A_TEST_MODE 0
/* The capture callback runs in the capture pipeline and must never wait on the
 * SD card: a slow write would stall the AIC streams and XRUN the playback that
 * shares the controller. Frames are copied into this bounded queue instead and
 * handed to a dedicated low-priority writer thread. The queue holds about
 * 330 ms of the three 16 kHz mono outputs, enough to ride out SD stalls; once
 * it is full the newest frame is dropped and counted. */
#define IM_AF_EXAMPLE_DUPLEX_3A_WRITE_QUEUE_DEPTH 32u
#define IM_AF_EXAMPLE_DUPLEX_3A_WRITE_SLOT_BYTES 1024u
/* Frames are accumulated per output and written in block-aligned batches.
 * Appending one 640-byte packet at a time makes FatFs rewrite the last
 * sector(s) of the file on every call (read-modify-write), and a single such
 * write was measured holding the shared SD device for hundreds of
 * milliseconds. Writes are sized to stay a multiple of the 512-byte sector. */
#define IM_AF_EXAMPLE_DUPLEX_3A_WRITE_BATCH_BYTES 8192u
#define IM_AF_EXAMPLE_DUPLEX_3A_WRITER_STACK_SIZE 4096u
#define IM_AF_EXAMPLE_DUPLEX_3A_WRITER_IDLE_MS 100u
/* The AIC playback ring holds 300 ms of PCM. The player reads one 10 ms period
 * from the same SD card the recorder writes to, and an 8 KiB recording write
 * has been measured holding the volume for ~90 ms; with the default 100 ms ring
 * the AIC drains it during such a stall and XRUNs. */
#define IM_AF_EXAMPLE_DUPLEX_3A_PLAY_RING_MS 300u
/* Logical volume (percent) for the duplex 3A demo. The board runs the ICOD
 * analog PGA at +19.5 dB (the g32s10x SDK default), so cap 76 - about -1 dB
 * ICOD ADC digital gain - is the audio-service working point and avoids
 * stacking digital gain on top of the analog stage. play 100 is 0 dB PWMA
 * attenuation, so the acoustic echo matches the full-scale LOOP reference
 * and the AEC sees a consistent reference level. */
#define IM_AF_EXAMPLE_DUPLEX_3A_PLAY_VOLUME 85u
#define IM_AF_EXAMPLE_DUPLEX_3A_CAP_VOLUME 76u

typedef enum {
    IM_AF_EXAMPLE_DUPLEX_3A_OUTPUT_CAP = 0,
    IM_AF_EXAMPLE_DUPLEX_3A_OUTPUT_LOOP,
    IM_AF_EXAMPLE_DUPLEX_3A_OUTPUT_PROCESSED,
    IM_AF_EXAMPLE_DUPLEX_3A_OUTPUT_COUNT,
} im_af_example_duplex_3a_output_t;

typedef struct {
    im_af_example_duplex_3a_output_t output;
    uint32_t bytes;
    uint8_t data[IM_AF_EXAMPLE_DUPLEX_3A_WRITE_SLOT_BYTES];
} im_af_example_duplex_3a_write_slot_t;

typedef struct {
    FILE *cap_file;
    FILE *loop_file;
    FILE *processed_file;
    uint64_t cap_bytes;
    uint64_t loop_bytes;
    uint64_t processed_bytes;
    volatile uint32_t io_error;
    uint32_t dropped;
    struct mutex lock;
    thread_cond_t cond;
    thread_ptr_t writer;
    bool writer_stop;
    uint32_t write_head;
    uint32_t write_tail;
    uint32_t write_count;
    im_af_example_duplex_3a_write_slot_t
        slots[IM_AF_EXAMPLE_DUPLEX_3A_WRITE_QUEUE_DEPTH];
    /* Per-output staging for the batched SD writes. Only the writer thread
     * touches these. */
    uint32_t stage_bytes[IM_AF_EXAMPLE_DUPLEX_3A_OUTPUT_COUNT];
    uint8_t stage[IM_AF_EXAMPLE_DUPLEX_3A_OUTPUT_COUNT]
                 [IM_AF_EXAMPLE_DUPLEX_3A_WRITE_BATCH_BYTES];
} im_af_example_duplex_3a_record_t;

/* The queue is too large for the caller's stack, and the example runs once per
 * boot, so the record lives in BSS. */
static im_af_example_duplex_3a_record_t im_af_example_duplex_3a_record_ctx;

typedef struct {
    struct mutex lock;
    thread_cond_t cond;
    bool done;
    im_af_player_event_t event;
} im_af_example_duplex_3a_player_wait_t;

static FILE *im_af_example_duplex_3a_output_file(
    const im_af_example_duplex_3a_record_t *record,
    im_af_example_duplex_3a_output_t output)
{
    switch (output) {
    case IM_AF_EXAMPLE_DUPLEX_3A_OUTPUT_CAP:
        return record->cap_file;
    case IM_AF_EXAMPLE_DUPLEX_3A_OUTPUT_LOOP:
        return record->loop_file;
    case IM_AF_EXAMPLE_DUPLEX_3A_OUTPUT_PROCESSED:
        return record->processed_file;
    default:
        return NULL;
    }
}

static uint64_t *im_af_example_duplex_3a_output_bytes(
    im_af_example_duplex_3a_record_t *record,
    im_af_example_duplex_3a_output_t output)
{
    switch (output) {
    case IM_AF_EXAMPLE_DUPLEX_3A_OUTPUT_CAP:
        return &record->cap_bytes;
    case IM_AF_EXAMPLE_DUPLEX_3A_OUTPUT_LOOP:
        return &record->loop_bytes;
    case IM_AF_EXAMPLE_DUPLEX_3A_OUTPUT_PROCESSED:
        return &record->processed_bytes;
    default:
        return NULL;
    }
}

/* Only copies the borrowed frame into the queue. The frame is valid only for
 * the duration of the callback, so the copy has to happen here; the SD write
 * itself runs on the writer thread. A full queue drops the frame instead of
 * blocking the capture pipeline. */
static void im_af_example_duplex_3a_record_output_cb(
    im_af_cap_output_t output_mask, const im_af_frame_t *frame,
    void *user_data)
{
    im_af_example_duplex_3a_record_t *record =
        (im_af_example_duplex_3a_record_t *)user_data;
    im_af_example_duplex_3a_write_slot_t *slot;
    im_af_example_duplex_3a_output_t output;

    if (record == NULL || frame == NULL || frame->data == NULL ||
        frame->bytes == 0u) {
        if (record != NULL) {
            record->io_error = 1u;
        }
        return;
    }
    switch (output_mask) {
    case IM_AF_CAP_OUTPUT_CAP:
        output = IM_AF_EXAMPLE_DUPLEX_3A_OUTPUT_CAP;
        break;
    case IM_AF_CAP_OUTPUT_LOOP:
        output = IM_AF_EXAMPLE_DUPLEX_3A_OUTPUT_LOOP;
        break;
    case IM_AF_CAP_OUTPUT_PROCESSED:
        output = IM_AF_EXAMPLE_DUPLEX_3A_OUTPUT_PROCESSED;
        break;
    default:
        record->io_error = 1u;
        return;
    }
    if (frame->bytes > IM_AF_EXAMPLE_DUPLEX_3A_WRITE_SLOT_BYTES) {
        record->io_error = 1u;
        return;
    }

    os_mutex_lock(&record->lock);
    if (record->write_count >= IM_AF_EXAMPLE_DUPLEX_3A_WRITE_QUEUE_DEPTH) {
        record->dropped++;
        os_mutex_unlock(&record->lock);
        return;
    }
    slot = &record->slots[record->write_head];
    slot->output = output;
    slot->bytes = frame->bytes;
    memcpy(slot->data, frame->data, frame->bytes);
    record->write_head = (record->write_head + 1u) %
                         IM_AF_EXAMPLE_DUPLEX_3A_WRITE_QUEUE_DEPTH;
    record->write_count++;
    os_thread_cond_signal(&record->cond);
    os_mutex_unlock(&record->lock);
}

/* Write one accumulated batch to its file, then restart the staging area. */
static void im_af_example_duplex_3a_stage_flush(
    im_af_example_duplex_3a_record_t *record,
    im_af_example_duplex_3a_output_t output)
{
    uint64_t *bytes_written;
    uint32_t bytes;
    bool write_failed;
    FILE *file;

    bytes = record->stage_bytes[output];
    if (bytes == 0u) {
        return;
    }
    record->stage_bytes[output] = 0u;

    file = im_af_example_duplex_3a_output_file(record, output);
    bytes_written = im_af_example_duplex_3a_output_bytes(record, output);
    write_failed = file == NULL || bytes_written == NULL ||
                   fwrite(record->stage[output], 1u, bytes, file) != bytes;
    if (write_failed) {
        record->io_error = 1u;
    } else {
        /* The record-window progress log on the caller's thread reads these. */
        os_mutex_lock(&record->lock);
        *bytes_written += bytes;
        os_mutex_unlock(&record->lock);
    }
}

static void im_af_example_duplex_3a_writer(void *data)
{
    im_af_example_duplex_3a_record_t *record =
        (im_af_example_duplex_3a_record_t *)data;
    im_af_example_duplex_3a_write_slot_t *slot;
    im_af_example_duplex_3a_output_t output;
    uint32_t index;

    for (;;) {
        os_mutex_lock(&record->lock);
        while (!record->writer_stop && record->write_count == 0u) {
            (void)os_thread_cond_wait_timeout(
                &record->cond, &record->lock,
                IM_AF_EXAMPLE_DUPLEX_3A_WRITER_IDLE_MS);
        }
        if (record->write_count == 0u) {
            /* Stop requested and everything queued has been staged. */
            os_mutex_unlock(&record->lock);
            break;
        }
        /* Reserve the tail slot: it stays behind write_count until the frame
         * is copied out, so the producer cannot overwrite it while unlocked. */
        slot = &record->slots[record->write_tail];
        output = slot->output;
        os_mutex_unlock(&record->lock);

        /* Flush before overflowing rather than after, so every batch stays a
         * multiple of the SD sector size and FatFs never has to rewrite the
         * partially filled tail sector. */
        if (record->stage_bytes[output] + slot->bytes >
            IM_AF_EXAMPLE_DUPLEX_3A_WRITE_BATCH_BYTES) {
            im_af_example_duplex_3a_stage_flush(record, output);
        }
        memcpy(record->stage[output] + record->stage_bytes[output], slot->data,
               slot->bytes);
        record->stage_bytes[output] += slot->bytes;

        os_mutex_lock(&record->lock);
        record->write_tail = (record->write_tail + 1u) %
                             IM_AF_EXAMPLE_DUPLEX_3A_WRITE_QUEUE_DEPTH;
        record->write_count--;
        os_mutex_unlock(&record->lock);
    }
    for (index = 0u; index < IM_AF_EXAMPLE_DUPLEX_3A_OUTPUT_COUNT; ++index) {
        im_af_example_duplex_3a_stage_flush(
            record, (im_af_example_duplex_3a_output_t)index);
    }
}

static int im_af_example_duplex_3a_writer_start(
    im_af_example_duplex_3a_record_t *record)
{
    if (record == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    os_mutex_init(&record->lock);
    os_thread_cond_init(&record->cond);
    record->writer_stop = false;
    record->write_head = 0u;
    record->write_tail = 0u;
    record->write_count = 0u;
    record->writer = os_thread_create("im_af_sd_writer",
                                      IM_AF_EXAMPLE_DUPLEX_3A_WRITER_STACK_SIZE,
                                      im_af_example_duplex_3a_writer, record);
    if (record->writer == NULL) {
        return IM_AF_ERR_NOT_READY;
    }
    /* Below the audio tasks, so an SD stall can never delay the capture
     * pipeline that feeds this queue. */
    os_thread_set_priority(record->writer, OS_priority_low);
    return IM_AF_OK;
}

/* Stops the producer before this is called. The writer drains whatever is
 * still queued and only then exits, so once join returns every frame the
 * callback accepted has reached stdio. */
static void im_af_example_duplex_3a_writer_stop(
    im_af_example_duplex_3a_record_t *record)
{
    if (record == NULL || record->writer == NULL) {
        return;
    }
    os_mutex_lock(&record->lock);
    record->writer_stop = true;
    os_thread_cond_broadcast(&record->cond);
    os_mutex_unlock(&record->lock);
    (void)os_thread_join(record->writer, NULL);
    record->writer = NULL;
}

static void im_af_example_duplex_3a_close_files(
    im_af_example_duplex_3a_record_t *record)
{
    if (record == NULL) {
        return;
    }
    if (record->cap_file != NULL) {
        fclose(record->cap_file);
        record->cap_file = NULL;
    }
    if (record->loop_file != NULL) {
        fclose(record->loop_file);
        record->loop_file = NULL;
    }
    if (record->processed_file != NULL) {
        fclose(record->processed_file);
        record->processed_file = NULL;
    }
}

static int im_af_example_duplex_3a_open_files(
    im_af_example_duplex_3a_record_t *record)
{
    if (record == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    record->cap_file = fopen(IM_AF_EXAMPLE_DUPLEX_3A_CAP_PATH, "wb");
    record->loop_file =
        fopen(IM_AF_EXAMPLE_DUPLEX_3A_LOOP_PATH, "wb");
    record->processed_file =
        fopen(IM_AF_EXAMPLE_DUPLEX_3A_PROCESSED_PATH, "wb");
    if (record->cap_file == NULL || record->loop_file == NULL ||
        record->processed_file == NULL) {
        im_af_example_duplex_3a_close_files(record);
        return IM_AF_ERR_IO;
    }
    return IM_AF_OK;
}

static void im_af_example_duplex_3a_player_event(
    im_af_player_handle_t player,
    im_af_player_event_t event,
    void *user_data)
{
    im_af_example_duplex_3a_player_wait_t *wait =
        (im_af_example_duplex_3a_player_wait_t *)user_data;

    (void)player;
    if (wait == NULL ||
        (event != IM_AF_PLAYER_EVENT_COMPLETE &&
         event != IM_AF_PLAYER_EVENT_ERROR &&
         event != IM_AF_PLAYER_EVENT_STOPPED)) {
        return;
    }

    os_mutex_lock(&wait->lock);
    if (!wait->done) {
        wait->event = event;
        wait->done = true;
        os_thread_cond_broadcast(&wait->cond);
    }
    os_mutex_unlock(&wait->lock);
}

/* The player worker brings playback up asynchronously after
 * im_af_player_open_file() returns. Wait for the task to reach RUNNING before
 * measuring the record window. */
static int im_af_example_duplex_3a_wait_player_running(
    im_af_player_handle_t player)
{
    uint32_t waited_ms = 0u;
    im_af_player_task_state_t state;
    int ret;

    for (;;) {
        ret = im_af_player_get_state(player, &state);
        if (ret != IM_AF_OK) {
            return ret;
        }
        if (state == IM_AF_PLAYER_RUNNING) {
            return IM_AF_OK;
        }
        if (state == IM_AF_PLAYER_COMPLETED ||
            state == IM_AF_PLAYER_STOPPED ||
            state == IM_AF_PLAYER_ERROR) {
            return IM_AF_ERR_BAD_STATE;
        }
        if (waited_ms >= IM_AF_EXAMPLE_DUPLEX_3A_PLAYER_START_TIMEOUT_MS) {
            return IM_AF_ERR_TIMEOUT;
        }
        os_msleep(IM_AF_EXAMPLE_DUPLEX_3A_POLL_MS);
        waited_ms += IM_AF_EXAMPLE_DUPLEX_3A_POLL_MS;
    }
}

static int im_af_example_duplex_3a_cap_start(
    const im_af_cap_cfg_t *cap_cfg,
    im_af_example_duplex_3a_record_t *record)
{
    int ret = im_af_cap_init(cap_cfg);

    if (ret != IM_AF_OK) {
        return ret;
    }
    ret = im_af_cap_set_volume(IM_AF_EXAMPLE_DUPLEX_3A_CAP_VOLUME);
    if (ret != IM_AF_OK) {
        im_af_cap_deinit();
        return ret;
    }
    ret = im_af_cap_subscribe(im_af_example_duplex_3a_record_output_cb,
                              record);
    if (ret == IM_AF_OK) {
        ret = im_af_cap_start();
        if (ret == IM_AF_OK) {
            return IM_AF_OK;
        }
        im_af_cap_unsubscribe(im_af_example_duplex_3a_record_output_cb,
                              record);
    }
    im_af_cap_deinit();
    return ret;
}

static void im_af_example_duplex_3a_log_progress(
    im_af_example_duplex_3a_record_t *record, uint32_t elapsed_ms)
{
    uint64_t cap_bytes;
    uint64_t loop_bytes;
    uint64_t processed_bytes;
    uint32_t dropped;

    /* In TEST_MODE 2 the writer is never started and its lock is not
     * initialized, so there is nothing to report either. */
    if (record == NULL || record->writer == NULL) {
        return;
    }

    os_mutex_lock(&record->lock);
    cap_bytes = record->cap_bytes;
    loop_bytes = record->loop_bytes;
    processed_bytes = record->processed_bytes;
    dropped = record->dropped;
    os_mutex_unlock(&record->lock);

    IM_LOGI("im_af duplex 3A: %u ms recorded, cap=%llu loop=%llu "
            "processed=%llu bytes, dropped=%u",
            (unsigned int)elapsed_ms, (unsigned long long)cap_bytes,
            (unsigned long long)loop_bytes,
            (unsigned long long)processed_bytes, (unsigned int)dropped);
}

/* Record for the whole playback run. The hard window is the normal end when
 * the playback file is longer than the recording; a player COMPLETE (the file
 * ended first) ends it after a short tail so the frames still queued behind
 * the capture callback are written too. */
static int im_af_example_duplex_3a_wait_record_window(
    im_af_example_duplex_3a_record_t *record,
    im_af_example_duplex_3a_player_wait_t *wait, uint32_t window_ms)
{
    uint32_t remaining_ms = window_ms;
    uint32_t elapsed_ms = 0u;
    uint32_t slice_ms;
    int wait_ret;
    im_af_player_event_t event;

    if (wait == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }

    os_mutex_lock(&wait->lock);
    while (!wait->done && remaining_ms > 0u) {
        slice_ms = remaining_ms < IM_AF_EXAMPLE_DUPLEX_3A_PROGRESS_MS ?
                   remaining_ms : IM_AF_EXAMPLE_DUPLEX_3A_PROGRESS_MS;
        wait_ret = os_thread_cond_wait_timeout(&wait->cond, &wait->lock,
                                               slice_ms);
        if (wait_ret < 0 && !wait->done) {
            remaining_ms -= slice_ms;
            elapsed_ms += slice_ms;
            if (remaining_ms > 0u) {
                im_af_example_duplex_3a_log_progress(record, elapsed_ms);
            }
        }
    }
    if (!wait->done) {
        /* Window expired: the playback is still running and is stopped by the
         * caller after capture shuts down. */
        os_mutex_unlock(&wait->lock);
        return IM_AF_OK;
    }
    event = wait->event;
    os_mutex_unlock(&wait->lock);

    if (event == IM_AF_PLAYER_EVENT_COMPLETE) {
        os_msleep(IM_AF_EXAMPLE_DUPLEX_3A_RECORD_TAIL_MS);
        return IM_AF_OK;
    }
    return IM_AF_ERR_IO;
}

int im_af_example_play_cap_3a_record(void)
{
    im_af_cap_cfg_t cap_cfg;
    im_af_example_duplex_3a_record_t *record =
        &im_af_example_duplex_3a_record_ctx;
    im_af_player_cfg_t player_cfg;
    im_af_player_task_cfg_t player_task_cfg;
    im_af_example_duplex_3a_player_wait_t player_wait = {0};
    im_af_player_handle_t player = IM_AF_PLAYER_INVALID_HANDLE;
    bool player_initialized = false;
    const bool play_only = (IM_AF_EXAMPLE_DUPLEX_3A_TEST_MODE == 1);
    const bool no_sd = play_only || (IM_AF_EXAMPLE_DUPLEX_3A_TEST_MODE == 2);
    int ret;

    memset(record, 0, sizeof(*record));
    os_mutex_init(&player_wait.lock);
    os_thread_cond_init(&player_wait.cond);
    player_wait.event = IM_AF_PLAYER_EVENT_ERROR;

    if (!no_sd) {
        ret = im_af_example_duplex_3a_open_files(record);
        if (ret != IM_AF_OK) {
            return IM_AF_ERR_IO;
        }
        ret = im_af_example_duplex_3a_writer_start(record);
        if (ret != IM_AF_OK) {
            IM_LOGE("im_af duplex 3A: writer thread start failed ret=%d",
                    (int)ret);
            im_af_example_duplex_3a_close_files(record);
            return ret;
        }
    }

    /* Capture is always on in this scenario; the player brings the AIC
     * playback stream up later. im_af_player_init() takes the shared playback
     * service reference, so the LOOP reference opened below always finds a
     * configured playback stream even though playback is not running yet. */
    ret = im_af_player_cfg_default(&player_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    player_cfg.use_aic_path = true;
    player_cfg.output_buffer_time_ms = IM_AF_EXAMPLE_DUPLEX_3A_PLAY_RING_MS;
    /* The raw PCM is already in the fixed 16 kHz mono output format. */
    player_cfg.enable_fmt_conv = false;
    ret = im_af_player_init(&player_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    player_initialized = true;
    ret = im_af_player_set_volume(IM_AF_EXAMPLE_DUPLEX_3A_PLAY_VOLUME);
    if (ret != IM_AF_OK) {
        goto out;
    }
    if (!play_only) {
        ret = im_af_cap_cfg_default(&cap_cfg);
        if (ret != IM_AF_OK) {
            goto out;
        }
        cap_cfg.loop_enabled = true;
        cap_cfg.cap_output_mask = IM_AF_CAP_OUTPUT_CAP |
                                  IM_AF_CAP_OUTPUT_LOOP |
                                  IM_AF_CAP_OUTPUT_PROCESSED;
        cap_cfg.audio_3a.enabled = true;
        cap_cfg.audio_3a.loop_cap_diff_ms = 20;
        memcpy(cap_cfg.audio_3a.ini_path, IM_AF_EXAMPLE_DUPLEX_3A_INI_PATH,
               sizeof(IM_AF_EXAMPLE_DUPLEX_3A_INI_PATH));
        ret = im_af_example_duplex_3a_cap_start(&cap_cfg, record);
        if (ret != IM_AF_OK) {
            goto out;
        }
    }
    {
        im_af_player_file_cfg_t file_cfg;

        ret = im_af_player_task_cfg_set_default(&player_task_cfg);
        if (ret != IM_AF_OK) {
            goto out;
        }
        player_task_cfg.name = "im_af_play";
        player_task_cfg.pri = IM_AF_PLAYER_PRI_LOW;
        player_task_cfg.event_cb = im_af_example_duplex_3a_player_event;
        player_task_cfg.user_data = &player_wait;
        ret = im_af_player_file_cfg_set_default(&file_cfg);
        if (ret != IM_AF_OK) {
            goto out;
        }
        file_cfg.file_type = IM_AF_EXAMPLE_DUPLEX_3A_PLAY_FILE_TYPE;
        IM_LOGI("im_af duplex 3A: playing %s (type %d), recording up to %u ms",
                IM_AF_EXAMPLE_DUPLEX_3A_PLAY_PATH,
                (int)IM_AF_EXAMPLE_DUPLEX_3A_PLAY_FILE_TYPE,
                (unsigned int)IM_AF_EXAMPLE_DUPLEX_3A_RECORD_MS);
        ret = im_af_player_open_file(IM_AF_EXAMPLE_DUPLEX_3A_PLAY_PATH,
                                     &file_cfg, &player_task_cfg, &player);
    }
    if (ret != IM_AF_OK) {
        goto out;
    }
    ret = im_af_example_duplex_3a_wait_player_running(player);
    if (ret != IM_AF_OK) {
        goto out;
    }
    ret = im_af_example_duplex_3a_wait_record_window(
        record, &player_wait, IM_AF_EXAMPLE_DUPLEX_3A_RECORD_MAX_MS);
    if (ret != IM_AF_OK) {
        goto out;
    }

    /* Stop playback while capture keeps running: the device layer stops the
     * shared playback stream and re-arms the LOOP so 3A keeps its reference.
     * The capture side keeps producing during the short idle window. */
    if (player != IM_AF_PLAYER_INVALID_HANDLE) {
        ret = im_af_player_close(player);
        player = IM_AF_PLAYER_INVALID_HANDLE;
        if (ret != IM_AF_OK) {
            goto out;
        }
        os_msleep(IM_AF_EXAMPLE_DUPLEX_3A_PLAYER_STOPPED_MS);
    }

out:
    if (!play_only) {
        /* Close capture before the player service: the LOOP stream must be
         * gone before the shared playback stream may be closed, and the
         * device layer releases the playback dependency with it. */
        im_af_cap_stop();
        im_af_cap_unsubscribe(im_af_example_duplex_3a_record_output_cb,
                              record);
        im_af_cap_deinit();
    }
    if (!no_sd) {
        /* The producer is gone. Let the writer drain whatever is still queued
         * and exit before the files are flushed and closed. */
        im_af_example_duplex_3a_writer_stop(record);
    }
    if (player != IM_AF_PLAYER_INVALID_HANDLE) {
        im_af_player_close(player);
    }
    if (player_initialized) {
        im_af_player_deinit();
    }
    if (!no_sd) {
        if (fflush(record->cap_file) != 0 ||
            fflush(record->loop_file) != 0 ||
            fflush(record->processed_file) != 0) {
            ret = ret != IM_AF_OK ? ret : IM_AF_ERR_IO;
        }
        im_af_example_duplex_3a_close_files(record);
        if (record->io_error != 0u) {
            ret = ret != IM_AF_OK ? ret : IM_AF_ERR_IO;
        }
        if (record->dropped != 0u) {
            IM_LOGW("im_af duplex 3A: dropped %u frame(s), SD writer could not "
                    "keep up",
                    (unsigned int)record->dropped);
        }
        if ((record->cap_bytes == 0u || record->loop_bytes == 0u ||
             record->processed_bytes == 0u)) {
            ret = ret != IM_AF_OK ? ret : IM_AF_ERR_NOT_READY;
        }
    }
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af duplex 3A: failed, ret=%d, cap=%llu, "
                "loop=%llu, processed=%llu bytes, dropped=%u",
                ret, (unsigned long long)record->cap_bytes,
                (unsigned long long)record->loop_bytes,
                (unsigned long long)record->processed_bytes,
                (unsigned int)record->dropped);
    } else if (play_only) {
        IM_LOGI("im_af duplex 3A: play-only run finished without XRUN");
    } else if (no_sd) {
        IM_LOGI("im_af duplex 3A: full-chain run without SD writes finished "
                "without XRUN");
    } else {
        IM_LOGI("im_af duplex 3A: wrote cap=%llu, loop=%llu, "
                "processed=%llu bytes, dropped=%u",
                (unsigned long long)record->cap_bytes,
                (unsigned long long)record->loop_bytes,
                (unsigned long long)record->processed_bytes,
                (unsigned int)record->dropped);
    }
    return ret;
}
