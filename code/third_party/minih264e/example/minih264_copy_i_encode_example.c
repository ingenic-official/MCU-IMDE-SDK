/*
 * minih264_copy_i_encode_example.c - minih264e I/P 混合帧软编示例
 *
 * 输入：SD 卡 ui_vga_90f.yuv，640x480 I420，共 90 帧。
 * 编码：GOP=30，固定 QP30，Baseline/CAVLC，I/P 混合帧。
 * 输出：逐帧写 Annex-B 码流到 minih264_ui_vga_90f_ip.h264。
 *
 * 每帧从 SD 卡读取，H264E_encode() 输出后立即写文件；不会一次性加载
 * 90 帧（约 39.6 MiB）到内存。pure-encode 耗时只统计 H264E_encode()。
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <board_msc.h>
#include <dfs_posix.h>
#include <im_msc_device.h>
#include <im_time.h>
#include <im_utils.h>
#include <malloc.h>
#include <os/thread.h>
#include <soc/g32s10/lds_symbol.h>

#include "minih264e.h"

/* SD 卡挂载点，须与所选 BSP 注册的设备和分区一致。 */
#define SD_MOUNT        "/mscblk1p0"
#define INPUT_FILE      SD_MOUNT "/ui_vga_90f.yuv"
#define OUTPUT_H264     SD_MOUNT "/minih264_ui_vga_90f_ip.h264"

#define FRAME_WIDTH     640
#define FRAME_HEIGHT    480
#define ENC_WIDTH       FRAME_WIDTH
#define ENC_HEIGHT      FRAME_HEIGHT
#define FRAME_COUNT     90
#define GOP_SIZE        30
#define QP_CONSTANT     30
#define STAT_INTERVAL   10      /* 每 10 帧打一次累计纯编码 fps */

#if H264E_PROFILE
static unsigned long long profile_ticks[2][H264E_PROFILE_COUNT];
static uint32_t profile_ticks_per_us = 1;
static uint64_t profile_frame_total_us[2];
static uint32_t profile_frames[2];
static int profile_current_frame_type;
#if H264E_PROFILE_MB_SAMPLE_LOG2
unsigned minih264_profile_sample_weight = 1;
unsigned minih264_profile_sample_phase;
#endif

#if defined(H264E_PROFILE_RISCV_TIMER_ADDRESS) && defined(__riscv)
unsigned long long *minih264_profile_tick_totals = profile_ticks[0];
#else
unsigned long long minih264_profile_clock(void)
{
    return (unsigned long long)sys_time_get_us();
}

void minih264_profile_add(int category, unsigned long long elapsed_us)
{
    if ((unsigned)category < H264E_PROFILE_COUNT)
        profile_ticks[profile_current_frame_type][category] += elapsed_us;
}
#endif

static void minih264_profile_reset(void)
{
#if H264E_PROFILE_MB_SAMPLE_LOG2
    minih264_profile_sample_weight = 1;
    minih264_profile_sample_phase = 0;
#endif
    memset(profile_ticks, 0, sizeof(profile_ticks));
    memset(profile_frame_total_us, 0, sizeof(profile_frame_total_us));
    memset(profile_frames, 0, sizeof(profile_frames));
    profile_current_frame_type = 0;
#if defined(H264E_PROFILE_RISCV_TIMER_ADDRESS) && defined(__riscv)
    minih264_profile_tick_totals = profile_ticks[0];
    {
        uint64_t start_us, elapsed_us;
        unsigned start_ticks, elapsed_ticks, measured_scale;
        unsigned configured_scale = H264E_PROFILE_TIMER_HZ / 1000000;

        /* Validate the counter's rate once, outside pure-encode timing.
         * Fine-grained regions never perform this timer conversion. */
        start_us = sys_time_get_us();
        start_ticks = minih264_profile_tick_clock();
        do {
            elapsed_us = sys_time_get_us() - start_us;
        } while (elapsed_us < 2000);
        elapsed_ticks = minih264_profile_tick_clock() - start_ticks;
        measured_scale = (unsigned)((elapsed_ticks + elapsed_us / 2) / elapsed_us);
        profile_ticks_per_us = configured_scale ? configured_scale : 1;
        if (measured_scale &&
            (measured_scale * 100 < configured_scale * 98 ||
             measured_scale * 100 > configured_scale * 102))
            profile_ticks_per_us = measured_scale;
        printf("minih264: profile clock=mtime32 scale=%lu MHz timer_check=%u MHz%s\n",
               (unsigned long)profile_ticks_per_us, measured_scale,
               measured_scale ? "" : " counter stopped");
        /* Measure actual target MMIO + counter-update cost. This empty-region
         * probe is outside encode timing; do not subtract it from frame time. */
        start_ticks = minih264_profile_tick_clock();
        for (unsigned i = 0; i < 16384; i++) {
            H264E_PROFILE_BEGIN(probe_start);
            H264E_PROFILE_END(H264E_PROFILE_CAVLC, probe_start);
        }
        elapsed_ticks = minih264_profile_tick_clock() - start_ticks;
        printf("minih264: profile empty_region_ns=%llu mb_sample=1/%u internal_us=%s frame_time=exact\n",
            (unsigned long long)elapsed_ticks * 1000 / profile_ticks_per_us / 16384,
            1u << H264E_PROFILE_MB_SAMPLE_LOG2,
            H264E_PROFILE_MB_SAMPLE_LOG2 ? "estimated" : "measured");
        memset(profile_ticks, 0, sizeof(profile_ticks));
    }
#endif
}

static void minih264_profile_begin_frame(int is_i_frame)
{
#if H264E_PROFILE_MB_SAMPLE_LOG2
    /* Odd increment rotates through every phase, including across IDRs. */
    minih264_profile_sample_phase += 5;
    minih264_profile_sample_weight = 1;
#endif
    profile_current_frame_type = is_i_frame != 0;
    profile_frames[profile_current_frame_type]++;
#if defined(H264E_PROFILE_RISCV_TIMER_ADDRESS) && defined(__riscv)
    minih264_profile_tick_totals = profile_ticks[profile_current_frame_type];
#endif
}

static void minih264_profile_report(const char *tag)
{
    static const char *const names[] = {
        "inter", "intra16", "intra4", "chroma", "dctq", "recon",
        "cavlc", "deblock", "refcopy", "header", "ratecontrol", "mbwrite",
        "inter_cand", "inter_diamond", "inter_frac",
        "me_integer", "me_subpel", "skip_test", "frac_score",
        "dc_quant", "mb_syntax", "save_edges", "hpel_prep"
    };
    static const int top_level[] = {
        H264E_PROFILE_INTER_MODE, H264E_PROFILE_INTRA_16, H264E_PROFILE_INTRA_4,
        H264E_PROFILE_CHROMA, H264E_PROFILE_MB_WRITE, H264E_PROFILE_DEBLOCK,
        H264E_PROFILE_REFERENCE_COPY, H264E_PROFILE_HEADER,
        H264E_PROFILE_RATE_CONTROL, H264E_PROFILE_HPEL_PREP
    };
    int frame_type;

    for (frame_type = 0; frame_type < 2; frame_type++) {
        uint64_t top_covered = 0;
        uint32_t frames = profile_frames[frame_type];
        int category;
        int top;

        for (top = 0; top < (int)(sizeof(top_level) / sizeof(top_level[0])); top++)
            top_covered += profile_ticks[frame_type][top_level[top]];
        top_covered /= profile_ticks_per_us;

        /* Row zero accumulates P frames; row one accumulates I frames. */
        printf("profile %s %c: frames=%lu total_us=%llu top_covered_us=%llu other_us=%llu\n",
               tag, frame_type ? 'I' : 'P', (unsigned long)frames,
               (unsigned long long)profile_frame_total_us[frame_type],
               (unsigned long long)top_covered,
               (unsigned long long)(profile_frame_total_us[frame_type] > top_covered ?
                   profile_frame_total_us[frame_type] - top_covered : 0));
        printf("profile %s %c avg_us%s:", tag, frame_type ? 'I' : 'P',
               H264E_PROFILE_MB_SAMPLE_LOG2 ? "_est" : "");
        for (category = 0; category < H264E_PROFILE_COUNT; category++)
        {
            /* The board logger has a short per-line buffer. Keep child
             * hotspots visible instead of silently truncating after inter. */
            if (category && !(category % 8))
                printf("\nprofile %s %c detail%u:",tag,frame_type ? 'I':'P',
                    (unsigned)category/8);
            printf(" %s=%llu", names[category],
                   (unsigned long long)(frames ?
                       profile_ticks[frame_type][category] / profile_ticks_per_us / frames : 0));
        }
        printf("\n");
    }
}
#else
#define minih264_profile_reset() do { } while (0)
#define minih264_profile_begin_frame(is_i_frame) do { } while (0)
#define minih264_profile_report(tag) do { } while (0)
#endif

/* 读满指定字节（FAT 的 read 可能分段返回，需循环） */
static int read_full(int fd, void *buf, size_t size)
{
    size_t done = 0;
    char *p = (char *)buf;

    while (done < size) {
        int n = read(fd, p + done, size - done);
        if (n <= 0)
            return -1;
        done += (size_t)n;
    }
    return 0;
}

/* 写满指定字节（FAT 的 write 可能分段返回，需循环） */
static int write_all(int fd, const unsigned char *buf, int size)
{
    int written = 0;

    while (written < size) {
        int ret = write(fd, buf + written, size - written);
        if (ret <= 0)
            return -1;
        written += ret;
    }
    return 0;
}

/* newlib 堆使用/剩余（minih264e 的 malloc 走 newlib，不是 FreeRTOS heap） */
static unsigned long mem_used(void)
{
    struct mallinfo mi = mallinfo();
    return (unsigned long)mi.uordblks;
}

static unsigned long mem_free(void)
{
    unsigned long total = (uintptr_t)&_user_heap_end - (uintptr_t)&_user_heap_start;
    unsigned long used = mem_used();
    return (total > used) ? (total - used) : 0;
}

static void minih264_copy_i_encode_do(void)
{
    H264E_create_param_t create_param;
    H264E_run_param_t run_param;
    H264E_persist_t *encoder = NULL;
    H264E_scratch_t *scratch = NULL;
    H264E_io_yuv_t io;
    unsigned char *i420 = NULL;
    unsigned char *plane_u = NULL;
    unsigned char *plane_v = NULL;
    unsigned char *coded_data = NULL;
    int y_size = FRAME_WIDTH * FRAME_HEIGHT;
    int uv_size = (FRAME_WIDTH / 2) * (FRAME_HEIGHT / 2);
    int enc_y_size = ENC_WIDTH * ENC_HEIGHT;
    int enc_uv_size = (ENC_WIDTH / 2) * (ENC_HEIGHT / 2);
    int frame_size = enc_y_size + enc_uv_size * 2;
    int persist_size = 0;
    int scratch_size = 0;
    int coded_size = 0;
    int status = 0;
    int fd_in = -1;
    int fd_out = -1;
    int encoded = 0;
    int total_output_bytes = 0;
    int i;
    uint64_t total_enc_us = 0;
    uint64_t t_start, t_end;

    printf("minih264 I/P encode start: %dx%d, %d frames, GOP=%d, QP=%d, input=%s\n",
           FRAME_WIDTH, FRAME_HEIGHT, FRAME_COUNT, GOP_SIZE, QP_CONSTANT, INPUT_FILE);

    if (access(SD_MOUNT, F_OK) != 0) {
        printf("minih264: %s not mounted\n", SD_MOUNT);
        return;
    }

    /* 1. GOP=30，默认帧类型会自动生成 I,P,P,...,I,P,... */
    memset(&create_param, 0, sizeof(create_param));
    create_param.width      = FRAME_WIDTH;
    create_param.height     = FRAME_HEIGHT;
    create_param.gop        = GOP_SIZE;
    /* 单独重建缓冲允许帧末直接交换重建/参考指针，省去整帧复制。
     * VGA I420 多用约 0.5 MiB，输入仍然逐帧读入。 */
    create_param.const_input_flag = 1;
    create_param.max_long_term_reference_frames = 0;
    create_param.temporal_denoise_flag = 0;
    create_param.fine_rate_control_flag = 0;
    create_param.vbv_size_bytes = 0;
    create_param.sps_id     = 0;

    /* 2. 分配一帧 I420 缓冲，每帧从 SD 卡重新读入。 */
    printf("minih264: mem[baseline] used=%lu free=%lu\n", mem_used(), mem_free());
    i420 = memalign(256, IM_ALIGN_UP(frame_size, 256));
    if (!i420) {
        printf("minih264: i420 alloc failed (%d bytes)\n", frame_size);
        return;
    }
    memset(i420, 0, IM_ALIGN_UP(frame_size, 256));
    plane_u = i420 + enc_y_size;
    plane_v = plane_u + enc_uv_size;

    fd_in = open(INPUT_FILE, O_RDONLY, 0);
    if (fd_in < 0) {
        printf("minih264: open input %s failed\n", INPUT_FILE);
        free(i420);
        return;
    }

    /* 3. 打开编码器（sizeof 算持久/scratch 内存 -> 分配 -> init） */
    status = H264E_sizeof(&create_param, &persist_size, &scratch_size);
    if (status != H264E_STATUS_SUCCESS) {
        printf("minih264: H264E_sizeof failed status=%d\n", status);
        goto cleanup;
    }

    encoder = memalign(64, IM_ALIGN_UP(persist_size, 64));
    scratch = memalign(64, IM_ALIGN_UP(scratch_size, 64));
    if (!encoder || !scratch) {
        printf("minih264: encoder/scratch alloc failed (persist=%d scratch=%d)\n",
               persist_size, scratch_size);
        goto cleanup;
    }
    memset(encoder, 0, IM_ALIGN_UP(persist_size, 64));
    memset(scratch, 0, IM_ALIGN_UP(scratch_size, 64));

    status = H264E_init(encoder, &create_param);
    if (status != H264E_STATUS_SUCCESS) {
        printf("minih264: H264E_init failed status=%d\n", status);
        goto cleanup;
    }
    printf("minih264: mem[after open] used=%lu free=%lu\n", mem_used(), mem_free());
    minih264_profile_reset();

    /* 4. 默认帧类型由 GOP 驱动；固定 QP30，BALANCED 保留去块滤波。 */
    memset(&run_param, 0, sizeof(run_param));
    run_param.encode_speed       = H264E_SPEED_BALANCED;
    run_param.frame_type         = H264E_FRAME_TYPE_DEFAULT;
    run_param.qp_min             = QP_CONSTANT;
    run_param.qp_max             = QP_CONSTANT;
    run_param.desired_frame_bytes = 0;
    run_param.desired_nalu_bytes  = 0;

    /* 5. 输入帧描述（planar I420）。 */
    io.yuv[0] = i420;
    io.yuv[1] = plane_u;
    io.yuv[2] = plane_v;
    io.stride[0] = ENC_WIDTH;
    io.stride[1] = ENC_WIDTH / 2;
    io.stride[2] = ENC_WIDTH / 2;

    fd_out = open(OUTPUT_H264, O_CREAT | O_WRONLY | O_TRUNC, 0666);
    if (fd_out < 0) {
        printf("minih264: open output %s failed\n", OUTPUT_H264);
        goto cleanup;
    }

    /* 6. 逐帧读取、编码并立即写出；scratch 输出在下一帧会被覆盖。 */
    t_start = sys_time_get_us();
    for (i = 0; i < FRAME_COUNT; i++) {
        uint64_t t0;
        char frame_type;

        if (read_full(fd_in, i420, y_size) < 0 ||
            read_full(fd_in, plane_u, uv_size) < 0 ||
            read_full(fd_in, plane_v, uv_size) < 0) {
            printf("minih264: read frame %d from %s failed\n", i + 1, INPUT_FILE);
            break;
        }

        t0 = sys_time_get_us();
        minih264_profile_begin_frame((encoded % GOP_SIZE) == 0);
        status = H264E_encode(encoder, scratch, &run_param, &io, &coded_data, &coded_size);
        uint64_t t1 = sys_time_get_us();
        uint64_t frame_us = t1 - t0;

        if (status != H264E_STATUS_SUCCESS) {
            printf("minih264: encode failed status=%d\n", status);
            break;
        }

        if (write_all(fd_out, coded_data, coded_size) < 0) {
            printf("minih264: write frame %d failed\n", encoded + 1);
            break;
        }

        total_enc_us += frame_us;
#if H264E_PROFILE
        profile_frame_total_us[encoded % GOP_SIZE == 0] += frame_us;
#endif
        total_output_bytes += coded_size;
        encoded++;
        frame_type = (((encoded - 1) % GOP_SIZE) == 0) ? 'I' : 'P';

        printf("minih264: frame %d type=%c size=%d time=%llu us\n",
               encoded, frame_type, coded_size, (unsigned long long)frame_us);

        if (encoded % STAT_INTERVAL == 0) {
            printf("minih264: [%d frames] avg %.2f ms/frame, pure-encode fps %.3f, mem used=%lu free=%lu\n",
                   encoded,
                   (double)total_enc_us / 1000.0 / (double)encoded,
                   total_enc_us ? (double)encoded * 1000000.0 / (double)total_enc_us : 0.0,
                   mem_used(), mem_free());
            minih264_profile_report("10f");
        }
    }
    t_end = sys_time_get_us();
    uint64_t elapsed_us = t_end - t_start;
    int close_result = close(fd_out);
    fd_out = -1;
    if (close_result < 0)
        printf("minih264: close output failed\n");

    /* 7. 总结。 */
    printf("minih264: encode end, %d frames, elapsed %llu us, avg %.2f ms/frame, fps %.3f\n",
           encoded,
           (unsigned long long)elapsed_us,
           encoded ? (double)elapsed_us / 1000.0 / (double)encoded : 0.0,
           (double)(encoded > 0 ? encoded : 1) * 1000000.0 / (double)(t_end - t_start));
    if (total_enc_us > 0)
        printf("minih264: pure-encode fps: %.3f (frames=%d, enc=%llu us)\n",
               (double)encoded * 1000000.0 / (double)total_enc_us,
               encoded, (unsigned long long)total_enc_us);
    minih264_profile_report("final");
    printf("minih264: output %s, frames=%d bytes=%d complete=%s\n",
           OUTPUT_H264, encoded, total_output_bytes,
           encoded == FRAME_COUNT && close_result == 0 ? "yes" : "no");
    printf("minih264: mem[after encode] used=%lu free=%lu\n", mem_used(), mem_free());

cleanup:
    if (fd_out >= 0)
        close(fd_out);
    if (fd_in >= 0)
        close(fd_in);
    free(scratch);
    free(encoder);
    free(i420);
}

static void minih264_copy_i_encode_thread(void *data)
{
    (void)data;
    os_thread_detach(NULL);
    minih264_copy_i_encode_do();
}

int main(void)
{
    error_code_t result = board_msc_register_devices();

    if (result == IM_OK)
        result = im_msc_device_start_all();
    if (result != IM_OK) {
        printf("minih264: SD controller start failed (%d)\n", (int)result);
        return (int)result;
    }

    /* Use the same 64 KiB worker stack as the x264 example. */
    if (!os_thread_create("minih264e", 65536U, minih264_copy_i_encode_thread, NULL)) {
        printf("minih264: encode thread create failed\n");
        return IM_ERR_NO_MEMORY;
    }
    return IM_OK;
}
