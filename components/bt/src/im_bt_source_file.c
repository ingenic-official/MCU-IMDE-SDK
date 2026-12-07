/**
 * @file im_bt_source_file.c
 * @brief File/decoder worker. Source PCM never passes through the local Player.
 */
#include "im_bt_source_file_internal.h"

#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "im_af_decoder.h"
#include "im_af_format_convert.h"
#include "im_bt_audio_source.h"
#include "im_check.h"
#include "im_log.h"
#include "im_time.h"
#include "os/os.h"

#define IM_BT_SOURCE_FILE_STACK_BYTES (12U * 1024U)
#define IM_BT_SOURCE_DECODE_BYTES 4608U
#define IM_BT_SOURCE_CONVERT_BYTES 32768U
#define IM_BT_SOURCE_IO_TIMEOUT_MS 15000U

static DEFINE_MUTEX(s_state_lock);
static semaphore_t s_wake;
static bool s_started;
static bool s_pending;
static bool s_running;
static bool s_pause_requested;
static uint32_t s_epoch;
static uint32_t s_request_generation;
static im_bt_source_pcm_format_t s_pcm_format;
static im_bt_source_file_status_t s_file;

typedef struct {
    int fd;
    uint32_t epoch;
    uint32_t link_generation;
    uint32_t pcm_generation;
    uint32_t target_rate;
    bool started;
    bool produced;
    bool paused;
    im_af_format_convert_t *converter;
    im_af_decoder_t *decoder;
    uint8_t *converted;
    im_bt_source_pcm_format_t pcm_format;
} im_bt_source_job_t;

static uint32_t source_get_epoch(void)
{
    os_mutex_lock(&s_state_lock);
    uint32_t epoch = s_epoch;
    os_mutex_unlock(&s_state_lock);
    return epoch;
}

static bool source_get_pause_requested(void)
{
    os_mutex_lock(&s_state_lock);
    bool pause = s_pause_requested;
    os_mutex_unlock(&s_state_lock);
    return pause;
}

static bool source_alive(const im_bt_source_job_t *job)
{
    im_bt_status_t status;
    if (source_get_epoch() != job->epoch) {
        return false;
    }
    return im_bt_status_get(&status) == IM_OK && status.enabled && status.a2dp_ready &&
           status.role == IM_BT_ROLE_SOURCE && status.role_state == IM_BT_ROLE_READY &&
           status.generation == job->link_generation;
}

/* Every stop is acknowledged by its request ID AND an idle profile.
 * Do not publish the worker idle while an old stop can still hit the next file. */
static error_code_t source_stop_session(const im_bt_source_job_t *job)
{
    im_bt_status_t status;
    if (im_bt_status_get(&status) != IM_OK || status.generation != job->link_generation ||
        !status.enabled || status.role != IM_BT_ROLE_SOURCE ||
        status.role_state != IM_BT_ROLE_READY || !status.a2dp_ready) {
        return IM_OK;
    }
    uint32_t request;
    uint32_t started = sys_time_get_ms();
    error_code_t ret = im_bt_a2dp_stop_request(&request);
    if (ret != IM_OK) {
        return ret;
    }
    while (1) {
        im_bt_status_t status;
        if (im_bt_status_get(&status) != IM_OK || !status.enabled || !status.a2dp_ready ||
            status.role != IM_BT_ROLE_SOURCE || status.role_state != IM_BT_ROLE_READY ||
            status.generation != job->link_generation) {
            return IM_OK;
        }
        if (status.a2dp_idle && status.a2dp_stop_completed == request) {
            return IM_OK;
        }
        if (sys_time_get_ms() - started >= 2500U) {
            return IM_ERR_TIMEOUT;
        }
        os_msleep(10U);
    }
}

static void source_state(im_bt_source_file_state_t state, error_code_t error)
{
    os_mutex_lock(&s_state_lock);
    s_file.state = state;
    s_file.last_error = error;
    os_mutex_unlock(&s_state_lock);
}

static bool source_path_valid(const char *path)
{
    if (path == NULL || strnlen(path, IM_BT_SOURCE_PATH_MAX) >= IM_BT_SOURCE_PATH_MAX) {
        return false;
    }
    if (strncmp(path, "/data/", 6U) != 0 && strncmp(path, "/fs/", 4U) != 0 &&
        strncmp(path, "/mscblk1p0/", 11U) != 0) {
        return false;
    }
    /* No relative components; don't let a file request escape its source root. */
    const char *component = path + 1;
    while (*component != '\0') {
        size_t length = strcspn(component, "/");
        if (length == 0U || (length == 1U && component[0] == '.') ||
            (length == 2U && component[0] == '.' && component[1] == '.')) {
            return false;
        }
        component += length;
        if (*component == '/') {
            ++component;
        }
    }
    return true;
}

static error_code_t source_read_exact(int fd, void *buffer, uint32_t bytes)
{
    uint8_t *out = buffer;
    while (bytes != 0U) {
        ssize_t got = read(fd, out, bytes);
        if (got <= 0) {
            return IM_ERR_IO;
        }
        out += got;
        bytes -= (uint32_t)got;
    }
    return IM_OK;
}

static uint16_t source_le16(const uint8_t *value)
{
    return (uint16_t)value[0] | ((uint16_t)value[1] << 8);
}

static uint32_t source_le32(const uint8_t *value)
{
    return (uint32_t)value[0] | ((uint32_t)value[1] << 8) | ((uint32_t)value[2] << 16) |
           ((uint32_t)value[3] << 24);
}

static error_code_t source_converter(im_bt_source_job_t *job, const im_af_pcm_format_t *input)
{
    im_af_pcm_format_t output = {
        .sample_rate_hz = job->target_rate,
        .channels = 2U,
        .bits_per_sample = 16U,
        .sample_format = IM_AF_SAMPLE_S16LE,
    };
    if (input->sample_rate_hz < 8000U || input->sample_rate_hz > 48000U || input->channels == 0U ||
        input->channels > 2U) {
        return IM_ERR_UNSUPPORTED;
    }
    int ret = im_af_format_convert_init(input, &output, &job->converter);
    return ret == IM_AF_OK ? IM_OK : IM_ERR_UNSUPPORTED;
}

static error_code_t source_start(im_bt_source_job_t *job)
{
    if (job->started) {
        return IM_OK;
    }
    if (!source_alive(job)) {
        return IM_ERR_NOT_READY;
    }
    error_code_t ret = im_bt_a2dp_play();
    if (ret == IM_OK) {
        job->started = true;
        source_state(IM_BT_SOURCE_FILE_PLAYING, IM_OK);
    }
    return ret;
}

static error_code_t source_pause(im_bt_source_job_t *job)
{
    while (source_get_pause_requested()) {
        if (!source_alive(job)) {
            return IM_ERR_NOT_READY;
        }
        if (!job->paused) {
            if (job->started) {
                error_code_t ret = im_bt_a2dp_pause();
                if (ret != IM_OK) {
                    return ret;
                }
            }
            job->paused = true;
            source_state(IM_BT_SOURCE_FILE_PAUSED, IM_OK);
        }
        os_msleep(10U);
    }
    if (job->paused && job->started) {
        uint32_t wait = sys_time_get_ms();
        while (1) {
            im_bt_status_t status;
            if (!source_alive(job)) {
                return IM_ERR_NOT_READY;
            }
            (void)im_bt_status_get(&status);
            if (status.a2dp_idle) {
                break;
            }
            if (sys_time_get_ms() - wait >= IM_BT_SOURCE_IO_TIMEOUT_MS) {
                return IM_ERR_TIMEOUT;
            }
            os_msleep(10U);
        }
        im_bt_audio_source_status_t input;
        (void)im_bt_audio_source_status_get(&input);
        if (!input.eos || input.buffered_frames != 0U) {
            error_code_t ret = im_bt_a2dp_play();
            if (ret != IM_OK) {
                return ret;
            }
        }
    }
    if (job->paused) {
        job->paused = false;
        source_state(job->started ? IM_BT_SOURCE_FILE_PLAYING : IM_BT_SOURCE_FILE_LOADING, IM_OK);
    }
    return IM_OK;
}

static error_code_t source_push(im_bt_source_job_t *job, const void *pcm, uint32_t bytes)
{
    uint32_t consumed = 0U, produced = 0U;
    int ret = im_af_format_convert_process(job->converter, pcm, bytes, &consumed, job->converted,
                                           IM_BT_SOURCE_CONVERT_BYTES, &produced);
    if (ret != IM_AF_OK || consumed != bytes || produced % 4U != 0U) {
        return IM_ERR_IO;
    }
    uint32_t offset = 0U;
    uint32_t stalled = sys_time_get_ms();
    while (offset < produced) {
        if (!source_alive(job)) {
            return IM_ERR_NOT_READY;
        }
        if (job->paused || source_get_pause_requested()) {
            error_code_t paused = source_pause(job);
            if (paused != IM_OK) {
                return paused;
            }
            stalled = sys_time_get_ms();
        }
        uint32_t frames = (produced - offset) / 4U;
        if (frames > 1024U) {
            frames = 1024U;
        }
        error_code_t result = im_bt_audio_source_write(
            job->pcm_generation, (const int16_t *)(job->converted + offset), frames);
        if (result == IM_ERR_BUSY) {
            if (sys_time_get_ms() - stalled >= IM_BT_SOURCE_IO_TIMEOUT_MS) {
                return IM_ERR_TIMEOUT;
            }
            os_msleep(5U);
            continue;
        }
        if (result != IM_OK) {
            return result;
        }
        job->produced = true;
        offset += frames * 4U;
        stalled = sys_time_get_ms();
        im_bt_audio_source_status_t queue;
        (void)im_bt_audio_source_status_get(&queue);
        if (!job->started && queue.buffered_frames >= 1024U) {
            result = source_start(job);
            if (result != IM_OK) {
                return result;
            }
        }
    }
    return IM_OK;
}

static error_code_t source_pcm(im_bt_source_job_t *job)
{
    im_af_pcm_format_t format = {
        .sample_rate_hz = job->pcm_format.sample_rate_hz,
        .channels = job->pcm_format.channels,
        .bits_per_sample = 16U,
        .sample_format = IM_AF_SAMPLE_S16LE,
    };
    struct stat info;
    uint32_t frame_bytes = format.channels * 2U;
    if (fstat(job->fd, &info) != 0 || info.st_size <= 0 ||
        (uint64_t)info.st_size % frame_bytes != 0U) {
        return IM_ERR_INVALID_PARAM;
    }
    error_code_t ret = source_converter(job, &format);
    if (ret != IM_OK) {
        return ret;
    }
    int16_t pcm[512];
    uint64_t remaining = (uint64_t)info.st_size;
    while (remaining != 0U) {
        if (!source_alive(job)) {
            return IM_ERR_NOT_READY;
        }
        uint32_t bytes = remaining < sizeof(pcm) ? (uint32_t)remaining : sizeof(pcm);
        ret = source_read_exact(job->fd, pcm, bytes);
        if (ret == IM_OK) {
            ret = source_push(job, pcm, bytes);
        }
        if (ret != IM_OK) {
            return ret;
        }
        remaining -= bytes;
    }
    return IM_OK;
}

static error_code_t source_wav(im_bt_source_job_t *job)
{
    uint8_t header[16];
    im_af_pcm_format_t format = {0};
    struct stat info;
    if (fstat(job->fd, &info) != 0 || info.st_size < 12 ||
        source_read_exact(job->fd, header, 12U) != IM_OK || memcmp(header, "RIFF", 4U) != 0 ||
        memcmp(header + 8U, "WAVE", 4U) != 0) {
        return IM_ERR_UNSUPPORTED;
    }
    uint64_t remaining = source_le32(header + 4U);
    if (remaining < 4U || remaining + 8U > (uint64_t)info.st_size) {
        return IM_ERR_IO;
    }
    remaining -= 4U;
    while (remaining >= 8U && source_alive(job)) {
        if (source_read_exact(job->fd, header, 8U) != IM_OK) {
            return IM_ERR_IO;
        }
        uint32_t length = source_le32(header + 4U);
        uint64_t padded = (uint64_t)length + (length & 1U);
        remaining -= 8U;
        if (padded > remaining) {
            return IM_ERR_IO;
        }
        if (memcmp(header, "fmt ", 4U) == 0) {
            if (length < 16U || source_read_exact(job->fd, header, 16U) != IM_OK) {
                return IM_ERR_IO;
            }
            if (source_le16(header) != 1U || source_le16(header + 14U) != 16U) {
                return IM_ERR_UNSUPPORTED;
            }
            format.channels = source_le16(header + 2U);
            format.sample_rate_hz = source_le32(header + 4U);
            format.bits_per_sample = 16U;
            format.sample_format = IM_AF_SAMPLE_S16LE;
            if (format.channels < 1U || format.channels > 2U ||
                source_le16(header + 12U) != format.channels * 2U) {
                return IM_ERR_UNSUPPORTED;
            }
            if (lseek(job->fd, (off_t)(padded - 16U), SEEK_CUR) < 0) {
                return IM_ERR_IO;
            }
        } else if (memcmp(header, "data", 4U) == 0) {
            if (format.sample_rate_hz == 0U || length == 0U ||
                length % (format.channels * 2U) != 0U) {
                return IM_ERR_UNSUPPORTED;
            }
            error_code_t ret = source_converter(job, &format);
            if (ret != IM_OK) {
                return ret;
            }
            int16_t pcm[512];
            while (length != 0U) {
                if (!source_alive(job)) {
                    return IM_ERR_NOT_READY;
                }
                uint32_t bytes = length < sizeof(pcm) ? length : sizeof(pcm);
                ret = source_read_exact(job->fd, pcm, bytes);
                if (ret == IM_OK) {
                    ret = source_push(job, pcm, bytes);
                }
                if (ret != IM_OK) {
                    return ret;
                }
                length -= bytes;
            }
            return IM_OK;
        } else if (lseek(job->fd, (off_t)padded, SEEK_CUR) < 0) {
            return IM_ERR_IO;
        }
        remaining -= padded;
    }
    return IM_ERR_UNSUPPORTED;
}

static error_code_t source_mp3(im_bt_source_job_t *job)
{
    im_af_decoder_config_t cfg = {0};
    if (im_af_decoder_init(IM_AF_DECODER_TYPE_MP3, &cfg, &job->decoder) != IM_AF_OK) {
        return IM_ERR_UNSUPPORTED;
    }
    uint8_t input[1024];
    int16_t *pcm = malloc(IM_BT_SOURCE_DECODE_BYTES);
    if (pcm == NULL) {
        return IM_ERR_NO_MEMORY;
    }
    uint32_t available = 0U, offset = 0U, no_progress = 0U;
    bool eof = false;
    error_code_t result = IM_OK;
    while (source_alive(job)) {
        if (offset == available && !eof) {
            ssize_t got = read(job->fd, input, sizeof(input));
            if (got < 0) {
                result = IM_ERR_IO;
                break;
            }
            eof = got == 0;
            available = (uint32_t)got;
            offset = 0U;
        }
        uint32_t consumed = 0U, produced = 0U;
        int ret = im_af_decoder_process(job->decoder, input + offset, available - offset, eof, pcm,
                                        IM_BT_SOURCE_DECODE_BYTES, &consumed, &produced);
        offset += consumed;
        if (ret < 0) {
            result = IM_ERR_IO;
            break;
        }
        if (produced != 0U) {
            if (job->converter == NULL) {
                im_af_pcm_format_t format;
                if (im_af_decoder_get_output_format(job->decoder, &format) != IM_AF_OK) {
                    result = IM_ERR_IO;
                    break;
                }
                result = source_converter(job, &format);
            }
            if (result == IM_OK) {
                result = source_push(job, pcm, produced);
            }
            if (result != IM_OK) {
                break;
            }
        }
        if (ret == IM_AF_DECODER_COMPLETE) {
            break;
        }
        if (consumed == 0U && produced == 0U) {
            if (++no_progress > 256U) {
                result = IM_ERR_IO;
                break;
            }
        } else {
            no_progress = 0U;
        }
    }
    free(pcm);
    return source_alive(job) ? result : IM_ERR_NOT_READY;
}

static error_code_t source_finish(im_bt_source_job_t *job)
{
    if (!job->produced) {
        return IM_ERR_UNSUPPORTED;
    }
    error_code_t ret = im_bt_audio_source_eos(job->pcm_generation);
    if (ret == IM_OK) {
        ret = source_start(job);
    }
    if (ret != IM_OK) {
        return ret;
    }
    source_state(IM_BT_SOURCE_FILE_DRAINING, IM_OK);
    uint32_t started_ms = sys_time_get_ms();
    while (source_alive(job)) {
        im_bt_audio_source_status_t queue;
        im_bt_status_t status;
        if (job->paused || source_get_pause_requested()) {
            ret = source_pause(job);
            if (ret != IM_OK) {
                return ret;
            }
            started_ms = sys_time_get_ms();
        }
        (void)im_bt_audio_source_status_get(&queue);
        (void)im_bt_status_get(&status);
        if (queue.generation != job->pcm_generation) {
            return IM_ERR_NOT_READY;
        }
        if (queue.buffered_frames == 0U && status.a2dp_idle &&
            sys_time_get_ms() - started_ms >= 250U) {
            return IM_OK;
        }
        if (sys_time_get_ms() - started_ms >= IM_BT_SOURCE_IO_TIMEOUT_MS) {
            return IM_ERR_TIMEOUT;
        }
        os_msleep(10U);
    }
    return IM_ERR_NOT_READY;
}

static void source_thread(void *data)
{
    (void)data;
    while (1) {
        char path[IM_BT_SOURCE_PATH_MAX];
        im_bt_source_job_t job = {.fd = -1};
        os_semaphore_wait(&s_wake);
        os_mutex_lock(&s_state_lock);
        if (!s_pending) {
            os_mutex_unlock(&s_state_lock);
            continue;
        }
        s_pending = false;
        s_running = true;
        /* A replaced file publishes IDLE while it unwinds; the new request
         * must show LOADING again. */
        s_file.state = IM_BT_SOURCE_FILE_LOADING;
        job.epoch = s_epoch;
        job.link_generation = s_request_generation;
        job.pcm_format = s_pcm_format;
        memcpy(path, s_file.path, sizeof(path));
        os_mutex_unlock(&s_state_lock);
        error_code_t ret = IM_OK;
        /* Stop/acknowledge an existing stream before starting a new PCM epoch. */
        ret = source_stop_session(&job);
        im_bt_audio_source_status_t queue;
        (void)im_bt_audio_source_status_get(&queue);
        job.target_rate = queue.sample_rate_hz;
        if (!source_alive(&job)) {
            ret = IM_ERR_NOT_READY;
        }
        if (ret == IM_OK) {
            ret = im_bt_audio_source_begin(&job.pcm_generation);
        }
        if (ret == IM_OK) {
            job.fd = open(path, O_RDONLY);
            if (job.fd < 0) {
                ret = IM_ERR_IO;
            } else {
                struct stat info;
                if (fstat(job.fd, &info) != 0 || !S_ISREG(info.st_mode)) {
                    ret = IM_ERR_INVALID_PARAM;
                }
            }
        }
        if (ret == IM_OK) {
            job.converted = malloc(IM_BT_SOURCE_CONVERT_BYTES);
            if (job.converted == NULL) {
                ret = IM_ERR_NO_MEMORY;
            }
        }
        if (ret == IM_OK) {
            os_mutex_lock(&s_state_lock);
            s_file.sample_rate_hz = job.target_rate;
            os_mutex_unlock(&s_state_lock);
            const char *ext = strrchr(path, '.');
            ret = strcasecmp(ext, ".wav") == 0   ? source_wav(&job)
                  : strcasecmp(ext, ".pcm") == 0 ? source_pcm(&job)
                                                 : source_mp3(&job);
        }
        if (ret == IM_OK) {
            ret = source_finish(&job);
        }
        if (job.fd >= 0) {
            close(job.fd);
        }
        im_af_decoder_deinit(job.decoder);
        im_af_format_convert_deinit(job.converter);
        free(job.converted);
        /* Even on an error/cancel, the worker owns protocol stop until it
         * publishes s_running=false. The role-control caller waits for that. */
        error_code_t stop_ret = source_stop_session(&job);
        if (ret == IM_OK) {
            ret = stop_ret;
        }
        bool cancelled =
            stop_ret == IM_OK && source_get_epoch() != job.epoch;
        source_state(cancelled      ? IM_BT_SOURCE_FILE_IDLE
                     : ret == IM_OK ? IM_BT_SOURCE_FILE_COMPLETE
                                    : IM_BT_SOURCE_FILE_ERROR,
                     cancelled ? IM_OK : ret);
        if (ret != IM_OK && !cancelled) {
            IM_LOGW("bt file: playback failed %s: %d", path, (int)ret);
        }
        os_mutex_lock(&s_state_lock);
        s_running = false;
        os_mutex_unlock(&s_state_lock);
    }
}

error_code_t im_bt_source_file_prepare(void)
{
    if (s_started) {
        return IM_OK;
    }
    if (os_semaphore_init(&s_wake, 0U) != 0) {
        return IM_ERR_NO_MEMORY;
    }
    if (os_thread_create("bt_file", IM_BT_SOURCE_FILE_STACK_BYTES, source_thread, NULL) == NULL) {
        os_semaphore_uninit(&s_wake);
        return IM_ERR_NO_MEMORY;
    }
    s_started = true;
    return IM_OK;
}

error_code_t im_bt_source_file_submit(const char *path, const im_bt_source_pcm_format_t *format)
{
    IM_PARAM_CHECK(path != NULL);
    if (!source_path_valid(path)) {
        return IM_ERR_INVALID_PARAM;
    }
    const char *ext = strrchr(path, '.');
    if (ext == NULL || (strcasecmp(ext, ".wav") != 0 && strcasecmp(ext, ".mp3") != 0 &&
                        strcasecmp(ext, ".pcm") != 0)) {
        return IM_ERR_UNSUPPORTED;
    }
    if (format != NULL &&
        (strcasecmp(ext, ".pcm") != 0 || format->sample_rate_hz < 8000U ||
         format->sample_rate_hz > 48000U || format->channels < 1U || format->channels > 2U)) {
        return IM_ERR_INVALID_PARAM;
    }
    im_bt_status_t status;
    error_code_t ret = im_bt_status_get(&status);
    if (ret != IM_OK) {
        return ret;
    }
    if (!s_started || !status.enabled || !status.a2dp_ready || status.role != IM_BT_ROLE_SOURCE ||
        status.role_state != IM_BT_ROLE_READY) {
        return IM_ERR_NOT_READY;
    }
    os_mutex_lock(&s_state_lock);
    /* Replace whatever is queued or playing: the epoch bump cancels the
     * running stream and the worker picks this request up when it unwinds. */
    s_epoch++;
    s_request_generation = status.generation;
    s_pcm_format = format != NULL ? *format : (im_bt_source_pcm_format_t){16000U, 1U};
    s_file.state = IM_BT_SOURCE_FILE_LOADING;
    s_pause_requested = false;
    s_file.last_error = IM_OK;
    s_file.sample_rate_hz = 0U;
    memcpy(s_file.path, path, strlen(path) + 1U);
    s_pending = true;
    os_mutex_unlock(&s_state_lock);
    os_semaphore_post(&s_wake);
    return IM_OK;
}

error_code_t im_bt_service_source_stop(void)
{
    os_mutex_lock(&s_state_lock);
    s_epoch++;
    s_pending = false;
    s_pause_requested = false;
    if (!s_running) {
        s_file.state = IM_BT_SOURCE_FILE_IDLE;
        s_file.last_error = IM_OK;
    }
    os_mutex_unlock(&s_state_lock);
    return IM_OK;
}

error_code_t im_bt_service_source_pause(bool pause)
{
    os_mutex_lock(&s_state_lock);
    if (!s_running && !s_pending) {
        os_mutex_unlock(&s_state_lock);
        return IM_ERR_NOT_READY;
    }
    s_pause_requested = pause;
    os_mutex_unlock(&s_state_lock);
    return IM_OK;
}

error_code_t im_bt_source_file_stop_wait(void)
{
    (void)im_bt_service_source_stop();
    uint32_t start = sys_time_get_ms();
    while (1) {
        os_mutex_lock(&s_state_lock);
        bool running = s_running;
        os_mutex_unlock(&s_state_lock);
        if (!running) {
            return IM_OK;
        }
        if (sys_time_get_ms() - start >= 3000U) {
            return IM_ERR_TIMEOUT;
        }
        os_msleep(10U);
    }
}

error_code_t im_bt_service_source_file_status_get(im_bt_source_file_status_t *status_out)
{
    IM_PARAM_CHECK(status_out != NULL);
    os_mutex_lock(&s_state_lock);
    *status_out = s_file;
    os_mutex_unlock(&s_state_lock);
    return IM_OK;
}
