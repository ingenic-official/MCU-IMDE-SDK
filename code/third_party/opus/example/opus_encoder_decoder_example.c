/*
 * Encode 8 kHz mono PCM from SD storage, save length-prefixed Opus packets,
 * then read the packets back and decode them to PCM. Report codec time
 * separately from file I/O time. Run from a worker with a 32 KiB stack.
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "im_log.h"
#include <os.h>
#include <dfs_posix.h>
#include "im_time.h"
#include "opus_examples.h"

#include "opus.h"

/* Match the mounted FAT partition provided by the selected BSP. */
#define OPUS_TEST_SD_MOUNT        "/mscblk1p0"
#define OPUS_TEST_INPUT_PATH      OPUS_TEST_SD_MOUNT "/mono_s16le_8000.pcm"
#define OPUS_TEST_BITSTREAM_PATH  OPUS_TEST_SD_MOUNT "/mono_s16le_8000.opus"
#define OPUS_TEST_DECODED_PATH    OPUS_TEST_SD_MOUNT "/mono_s16le_8000_dec.pcm"

/* 输入文件规格：mono_s16le_8000.pcm = 8kHz 单声道 16bit 小端。 */
#define OPUS_TEST_SAMPLE_RATE     8000U
#define OPUS_TEST_CHANNELS        1U
#define OPUS_TEST_FRAME_MS        20U
#define OPUS_TEST_FRAME_SAMPLES   ((OPUS_TEST_SAMPLE_RATE * OPUS_TEST_FRAME_MS) / 1000U)
/* opus_decode 单次可解出的最大样本数：120ms。 */
#define OPUS_TEST_MAX_FRAME_SAMPLES ((OPUS_TEST_SAMPLE_RATE * 120U) / 1000U)
/* Maximum encoded Opus packet size in bytes. */
#define OPUS_TEST_MAX_PACKET_BYTES 1275U

#define OPUS_TEST_COMPLEXITY      0
/* 0 表示用库默认码率；8kHz 单声道取 16kbps。 */
#define OPUS_TEST_BITRATE         16000
#define OPUS_TEST_PROGRESS_FRAMES 100U
#define OPUS_TEST_MOUNT_TIMEOUT_MS 5000U

static opus_int16 s_frame[OPUS_TEST_FRAME_SAMPLES * OPUS_TEST_CHANNELS];
static opus_int16 s_decode_frame[OPUS_TEST_MAX_FRAME_SAMPLES * OPUS_TEST_CHANNELS];
static uint8_t s_packet[OPUS_TEST_MAX_PACKET_BYTES];
/* 码流文件记录：2 字节小端包长 + 包体，一次 write 写出。 */
static uint8_t s_record[2U + OPUS_TEST_MAX_PACKET_BYTES];

/* FAT 可能短读，必须补满；read() 返回 0 表示到达文件尾。 */
static int opus_test_read_full(int fd, void *buf, size_t size)
{
    size_t done = 0;
    char *p = (char *)buf;

    while (done < size) {
        int n = read(fd, p + done, size - done);

        if (n < 0)
            return -1;
        if (n == 0)
            return (int)done;
        done += (size_t)n;
    }
    return (int)done;
}

/* FAT 也可能短写，必须补满。 */
static int opus_test_write_full(int fd, const void *buf, size_t size)
{
    size_t done = 0;
    const char *p = (const char *)buf;

    while (done < size) {
        int n = write(fd, p + done, size - done);

        if (n <= 0)
            return -1;
        done += (size_t)n;
    }
    return 0;
}

/* SD 卡热插拔，等待挂载点出现。 */
static int opus_test_wait_sd(void)
{
    uint64_t start_us = sys_time_get_us();

    while (access(OPUS_TEST_SD_MOUNT, F_OK) != 0) {
        if ((sys_time_get_us() - start_us) >=
            ((uint64_t)OPUS_TEST_MOUNT_TIMEOUT_MS * 1000U)) {
            IM_LOGE("opus: %s not mounted", OPUS_TEST_SD_MOUNT);
            return -1;
        }
        os_msleep(100);
    }
    return 0;
}

/* PCM 文件 -> Opus 码流文件。返回 0 成功。 */
static int opus_test_encode(void)
{
    OpusEncoder *encoder = NULL;
    int fd_in = -1;
    int fd_out = -1;
    const size_t frame_bytes = sizeof(s_frame);
    const int frame_samples = (int)OPUS_TEST_FRAME_SAMPLES;
    off_t file_bytes;
    unsigned long pcm_bytes = 0U;
    unsigned long stream_bytes = 0U;
    unsigned long frame_index = 0U;
    uint64_t encode_us = 0U;
    int error = OPUS_OK;
    int padded = 0;
    int status = -1;

    fd_in = open(OPUS_TEST_INPUT_PATH, O_RDONLY, 0);
    if (fd_in < 0) {
        IM_LOGE("opus: open input %s failed", OPUS_TEST_INPUT_PATH);
        return -1;
    }
    file_bytes = lseek(fd_in, 0, SEEK_END);
    if (file_bytes <= 0 || lseek(fd_in, 0, SEEK_SET) < 0) {
        IM_LOGE("opus: invalid input size %ld", (long)file_bytes);
        goto out;
    }

    fd_out = open(OPUS_TEST_BITSTREAM_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd_out < 0) {
        IM_LOGE("opus: open output %s failed", OPUS_TEST_BITSTREAM_PATH);
        goto out;
    }

    encoder = opus_encoder_create((opus_int32)OPUS_TEST_SAMPLE_RATE,
                                  (int)OPUS_TEST_CHANNELS,
                                  OPUS_APPLICATION_AUDIO, &error);
    if (encoder == NULL || error != OPUS_OK) {
        IM_LOGE("opus: encoder create failed error=%d", error);
        goto out;
    }
    if (opus_encoder_ctl(encoder, OPUS_SET_COMPLEXITY(OPUS_TEST_COMPLEXITY)) != OPUS_OK) {
        IM_LOGE("opus: set complexity failed");
        goto out;
    }
    if (OPUS_TEST_BITRATE > 0 &&
        opus_encoder_ctl(encoder, OPUS_SET_BITRATE(OPUS_TEST_BITRATE)) != OPUS_OK) {
        IM_LOGE("opus: set bitrate failed");
        goto out;
    }

    IM_LOGI("opus: encode start: %s -> %s (in_bytes=%ld, %u Hz, %u ch, %u samples/frame, bitrate=%d)",
           OPUS_TEST_INPUT_PATH, OPUS_TEST_BITSTREAM_PATH, (long)file_bytes,
           OPUS_TEST_SAMPLE_RATE, OPUS_TEST_CHANNELS, (unsigned int)frame_samples,
           OPUS_TEST_BITRATE);

    for (;;) {
        int got = opus_test_read_full(fd_in, s_frame, frame_bytes);
        int packet_bytes;
        unsigned int packet_len;
        uint64_t t0;

        if (got < 0) {
            IM_LOGE("opus: read %s failed", OPUS_TEST_INPUT_PATH);
            goto out;
        }
        if (got == 0)
            break;                      /* 文件正常读完 */
        if (((unsigned int)got & 1U) != 0U) {
            IM_LOGE("opus: odd trailing pcm byte count=%d", got);
            goto out;
        }
        if ((size_t)got < frame_bytes) {
            /* 最后一帧不足 20ms：补 0 到整帧再编码，避免丢尾部样本。 */
            memset((char *)s_frame + got, 0, frame_bytes - (size_t)got);
            padded = 1;
        }
        pcm_bytes += (unsigned long)got;

        t0 = sys_time_get_us();
        packet_bytes = opus_encode(encoder, s_frame, frame_samples, s_packet,
                                   (opus_int32)sizeof(s_packet));
        encode_us += (sys_time_get_us() - t0);
        if (packet_bytes <= 0) {
            IM_LOGE("opus: encode failed frame=%lu error=%d",
                   frame_index, packet_bytes);
            goto out;
        }

        packet_len = (unsigned int)packet_bytes;
        s_record[0] = (uint8_t)(packet_len & 0xffU);
        s_record[1] = (uint8_t)((packet_len >> 8) & 0xffU);
        memcpy(s_record + 2U, s_packet, (size_t)packet_len);
        if (opus_test_write_full(fd_out, s_record, (size_t)packet_len + 2U) < 0) {
            IM_LOGE("opus: write %s failed", OPUS_TEST_BITSTREAM_PATH);
            goto out;
        }
        stream_bytes += (unsigned long)packet_len + 2U;
        frame_index++;
        if (frame_index == 1U || (frame_index % OPUS_TEST_PROGRESS_FRAMES) == 0U) {
            IM_LOGI("opus: encoding frame=%lu pcm_bytes=%lu stream_bytes=%lu",
                   frame_index, pcm_bytes, stream_bytes);
        }
    }

    if (frame_index == 0U) {
        IM_LOGE("opus: input has no pcm frame");
        goto out;
    }
    status = 0;

out:
    if (fd_out >= 0)
        close(fd_out);
    if (fd_in >= 0)
        close(fd_in);
    if (encoder != NULL)
        opus_encoder_destroy(encoder);

    if (status == 0) {
        if (padded)
            IM_LOGI("opus: last frame padded with zeros");
        IM_LOGI("opus: encode done frames=%lu pcm_bytes=%lu stream_bytes=%lu pure_encode_us=%llu",
               frame_index, pcm_bytes, stream_bytes,
               (unsigned long long)encode_us);
    } else if (fd_out >= 0) {
        IM_LOGW("opus: encode aborted, partial %s kept", OPUS_TEST_BITSTREAM_PATH);
    }
    return status;
}

/* Opus 码流文件(从 SD 卡读回) -> PCM 文件。返回 0 成功。 */
static int opus_test_decode(void)
{
    OpusDecoder *decoder = NULL;
    int fd_in = -1;
    int fd_out = -1;
    unsigned long packet_count = 0U;
    unsigned long pcm_bytes = 0U;
    uint64_t decode_us = 0U;
    int error = OPUS_OK;
    int status = -1;

    fd_in = open(OPUS_TEST_BITSTREAM_PATH, O_RDONLY, 0);
    if (fd_in < 0) {
        IM_LOGE("opus: open bitstream %s failed", OPUS_TEST_BITSTREAM_PATH);
        return -1;
    }
    fd_out = open(OPUS_TEST_DECODED_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd_out < 0) {
        IM_LOGE("opus: open output %s failed", OPUS_TEST_DECODED_PATH);
        goto out;
    }

    decoder = opus_decoder_create((opus_int32)OPUS_TEST_SAMPLE_RATE,
                                  (int)OPUS_TEST_CHANNELS, &error);
    if (decoder == NULL || error != OPUS_OK) {
        IM_LOGE("opus: decoder create failed error=%d", error);
        goto out;
    }
    IM_LOGI("opus: decode start: %s -> %s",
           OPUS_TEST_BITSTREAM_PATH, OPUS_TEST_DECODED_PATH);

    for (;;) {
        uint8_t length_field[2];
        unsigned int packet_len;
        int got = opus_test_read_full(fd_in, length_field, sizeof(length_field));
        int decoded;
        size_t pcm_frame_bytes;
        uint64_t t0;

        if (got < 0) {
            IM_LOGE("opus: read %s failed", OPUS_TEST_BITSTREAM_PATH);
            goto out;
        }
        if (got == 0)
            break;                      /* 码流正常读完 */
        if (got != (int)sizeof(length_field)) {
            IM_LOGE("opus: truncated length field");
            goto out;
        }

        packet_len = (unsigned int)length_field[0] |
                     ((unsigned int)length_field[1] << 8);
        if (packet_len == 0U || packet_len > sizeof(s_packet)) {
            IM_LOGE("opus: invalid packet length %u", packet_len);
            goto out;
        }
        if (opus_test_read_full(fd_in, s_packet, packet_len) != (int)packet_len) {
            IM_LOGE("opus: truncated packet payload");
            goto out;
        }

        t0 = sys_time_get_us();
        decoded = opus_decode(decoder, s_packet, (opus_int32)packet_len,
                              s_decode_frame, (int)OPUS_TEST_MAX_FRAME_SAMPLES, 0);
        decode_us += (sys_time_get_us() - t0);
        if (decoded <= 0) {
            IM_LOGE("opus: decode failed packet=%lu error=%d",
                   packet_count, decoded);
            goto out;
        }

        /* s16le：RISC-V 为小端，样本可直接按内存顺序写出。 */
        pcm_frame_bytes = (size_t)decoded * OPUS_TEST_CHANNELS * sizeof(opus_int16);
        if (opus_test_write_full(fd_out, s_decode_frame, pcm_frame_bytes) < 0) {
            IM_LOGE("opus: write %s failed", OPUS_TEST_DECODED_PATH);
            goto out;
        }
        pcm_bytes += (unsigned long)pcm_frame_bytes;
        packet_count++;
    }

    if (packet_count == 0U) {
        IM_LOGE("opus: bitstream has no packet");
        goto out;
    }
    status = 0;
    IM_LOGI("opus: decode done packets=%lu pcm_bytes=%lu pure_decode_us=%llu",
           packet_count, pcm_bytes, (unsigned long long)decode_us);

out:
    if (fd_out >= 0)
        close(fd_out);
    if (fd_in >= 0)
        close(fd_in);
    if (decoder != NULL)
        opus_decoder_destroy(decoder);
    return status;
}

void opus_sd_file_test_start(void)
{
    if (opus_test_wait_sd() != 0) {
        return;
    }

    if (opus_test_encode() != 0) {
        IM_LOGE("opus: encode stage failed");
    } else if (opus_test_decode() != 0) {
        IM_LOGE("opus: decode stage failed");
    } else {
        IM_LOGI("opus: sd file test done, decoded pcm = %s",
               OPUS_TEST_DECODED_PATH);
    }
}
