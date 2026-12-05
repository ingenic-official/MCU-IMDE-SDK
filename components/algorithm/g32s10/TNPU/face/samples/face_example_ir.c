/*
 *        (C) COPYRIGHT Ingenic Limited.
 *             ALL RIGHTS RESERVED
 *
 * File       : face_example_ir.c
 * Authors    : czhang@alg_server_218.ivs
 * Create Time: 2025-04-09:15:21:57
 * Description:
 */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <os/thread.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <errno.h>
#include <math.h>
#include <limits.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdarg.h>
#include "common/im_include_bin.h"
#include <dfs.h>
#include <dfs_fs.h>
#include <dfs_file.h>
#include <dfs_posix.h>
#include "ivs_common.h"
#include "ivs_inf_faceCap.h"
#include "ivs_interface.h"
#include "facerec.h"
#include "face_liveness.h"

// #define ONLY_DET

#ifdef MODEL_BUFF
IM_INCBIN(FaceSixModel, FACE_SAMPLE_SIX_MGK);
#endif

#ifndef FACE_SENSOR_SIZE
#define FACE_SENSOR_SIZE 2
#endif

#if FACE_SENSOR_SIZE < 2
#error "The face image sample needs two FaceCap sensors (IR=0, RGB=1)"
#endif

#define SAMPLE_IR_SENSOR_INDEX 0
#define SAMPLE_RGB_SENSOR_INDEX 1
#define SAMPLE_LIVENESS_THRESHOLD 0.5f
#define SAMPLE_COMPARE_THRESHOLD 1.2f

#define TAG "SAMPLE-FACECAP"
#define SAMPLE_FACE_CLASS_ID 0

#define MAX_ID_LEN 64
#define MAX_FILEPATH_LEN 256

static rec_handle_t rec_handle;
static faceliveness_handle_t liveness_handle;

static char* six_model_data = NULL;

typedef struct {
    char id[MAX_ID_LEN];
    fr_core_feature_t feature;
} face_lib_item_t;

typedef struct {
    face_lib_item_t* items;
    int count;
    int capacity;
} face_lib_t;

typedef struct {
    const char *input_dir;
    const char *face_lib_path;
    int frame_width;
    int frame_height;
    int ir_sensor_index;
    int rgb_sensor_index;
    bool register_mode;
    float liveness_threshold;
    float compare_threshold;
} sample_config_t;

typedef struct {
    sample_config_t config;
    IMPIVSInterface *facecap;
    face_lib_t face_lib;
    unsigned char *rgb_buffer;
    unsigned char *ir_buffer;
    int frame_size;
    char **rgb_files;
    int rgb_file_count;
    char **ir_files;
    int ir_file_count;
    int registration_success;
    int registration_failed;
    int recognition_success;
    int recognition_failed;
} sample_context_t;

typedef struct {
    bool passed;
    int track_id;
    float score;
    faceliveness_output_t output;
} sample_liveness_result_t;

typedef struct {
    bool detected;
    bool quality_ok;
    int track_id;
    faceCap_face_info face;
    fr_core_feature_t feature;
} sample_rgb_result_t;

static int ensure_face_lib_capacity(face_lib_t* face_lib, int required_count)
{
    if (!face_lib || required_count <= 0) {
        return -1;
    }

    if (required_count <= face_lib->capacity) {
        return 0;
    }

    int new_capacity = face_lib->capacity > 0 ? face_lib->capacity : 128;
    while (new_capacity < required_count) {
        if (new_capacity > INT_MAX / 2) {
            new_capacity = required_count;
            break;
        }
        new_capacity *= 2;
    }

    face_lib_item_t* new_items =
        realloc(face_lib->items, sizeof(face_lib_item_t) * new_capacity);
    if (!new_items) {
        printf("Failed to expand face library capacity from %d to %d\n",
               face_lib->capacity, new_capacity);
        return -1;
    }

    face_lib->items = new_items;
    face_lib->capacity = new_capacity;
    printf("Face library expanded to capacity = %d\n", face_lib->capacity);
    return 0;
}

static int append_face_lib_item(face_lib_t* face_lib, const char* id,
                                const fr_core_feature_t* feature)
{
    if (!face_lib || !id || !feature) {
        return -1;
    }

    if (ensure_face_lib_capacity(face_lib, face_lib->count + 1) != 0) {
        return -1;
    }

    strncpy(face_lib->items[face_lib->count].id, id, MAX_ID_LEN - 1);
    face_lib->items[face_lib->count].id[MAX_ID_LEN - 1] = '\0';
    memcpy(&face_lib->items[face_lib->count].feature, feature, sizeof(*feature));
    face_lib->count++;
    return 0;
}

/* 按 FaceLib.txt 读取特征库 */
static int read_face_lib(const char* lib_path, face_lib_t* face_lib)
{
    int fd = open(lib_path, O_RDONLY);
    if (fd < 0) {
        printf("Failed to open face library file: %s (%s)\n",
               lib_path, strerror(errno));
        face_lib->count = 0;
        return -1;
    }

    int  len;
    char id_buf[MAX_ID_LEN];
    fr_core_feature_t feature;

    face_lib->count = 0;

    while (1) {
        /* 读 ID 长度 */
        if (read(fd, &len, sizeof(len)) != sizeof(len))
            break;          /* EOF 或其它错误 */

        /* 读 ID 字符串（不含扩展名，不带 '\0'） */
        if (len >= MAX_ID_LEN) {
            printf("ID too long: %d\n", len);
            close(fd);
            return -1;
        }
        if (read(fd, id_buf, len) != len) {
            printf("Failed to read ID\n");
            close(fd);
            return -1;
        }
        id_buf[len] = '\0';  // 手动添加字符串终止符

        /* 读特征值：只接受当前 SDK 可用的特征对象 */
        if (read(fd, &feature, sizeof(feature)) != sizeof(feature)) {
            printf("Failed to read feature\n");
            close(fd);
            return -1;
        }

        if (!jz_ivs_facerec_FaceRec_FeatureIsValid(&feature)) {
            printf("Unsupported face feature object: version=%u flags=0x%02x expected_version=%u read_flag=0x%02x\n",
                   jz_ivs_facerec_FaceRec_FeatureGetVersion(&feature),
                   jz_ivs_facerec_FaceRec_FeatureGetFlags(&feature),
                   FR_CORE_FEATURE_ARRAY_VERSION,
                   FR_CORE_FEATURE_FLAG_READ_ENABLE);
            close(fd);
            return -1;
        }

        if (append_face_lib_item(face_lib, id_buf, &feature) != 0) {
            close(fd);
            return -1;
        }
    }
    printf("face_lib->count: %d\n", face_lib->count);
    close(fd);
    return 0;
}

static int compare_file_paths_(const void *lhs, const void *rhs)
{
    const char *const *left = (const char *const *)lhs;
    const char *const *right = (const char *const *)rhs;
    return strcmp(*left, *right);
}

// 读取文件夹中所有文件的函数
int read_files_in_dir(const char *folder, char ***file_list, int *file_count)
{
    DIR *dir;
    struct dirent *entry;
    struct stat file_stat;
    char **files = NULL;
    int count = 0;
    int capacity = 100;

    if (folder == NULL || file_list == NULL || file_count == NULL) {
        return -1;
    }
    *file_list = NULL;
    *file_count = 0;

    // 检查文件夹是否存在
    if (stat(folder, &file_stat) != 0) {
        printf("Directory %s does not exist\n", folder);
        return -1;
    }

    if (!S_ISDIR(file_stat.st_mode)) {
        printf("%s is not a directory\n", folder);
        return -1;
    }

    // 打开目录
    dir = opendir(folder);
    if (dir == NULL) {
        printf("Failed to open directory %s\n", folder);
        return -1;
    }

    // 分配初始内存
    files = (char**)malloc(capacity * sizeof(char*));
    if (files == NULL) {
        printf("Failed to allocate memory for file list\n");
        closedir(dir);
        return -1;
    }

    // 读取目录中的所有文件
    while ((entry = readdir(dir)) != NULL) {
        // 跳过.和..
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }

        // 构建完整路径
        char full_path[MAX_FILEPATH_LEN];
        int path_len = snprintf(full_path, sizeof(full_path), "%s/%s",
                                folder, entry->d_name);
        if (path_len < 0 || path_len >= (int)sizeof(full_path)) {
            printf("Path too long, skip %s/%s\n", folder, entry->d_name);
            continue;
        }

        // 检查是否是普通文件
        if (stat(full_path, &file_stat) == 0 && S_ISREG(file_stat.st_mode)) {
            // 检查是否需要扩容
            if (count >= capacity) {
                capacity *= 2;
                char **new_files = (char**)realloc(files, capacity * sizeof(char*));
                if (new_files == NULL) {
                    printf("Failed to reallocate memory for file list\n");
                    // 释放已分配的内存
                    for (int i = 0; i < count; i++) {
                        free(files[i]);
                    }
                    free(files);
                    closedir(dir);
                    return -1;
                }
                files = new_files;
            }

            // 复制文件路径
            files[count] = strdup(full_path);
            if (files[count] == NULL) {
                printf("Failed to duplicate file path\n");
                // 释放已分配的内存
                for (int i = 0; i < count; i++) {
                    free(files[i]);
                }
                free(files);
                closedir(dir);
                return -1;
            }

            count++;
        }
    }

    closedir(dir);

    // 如果没有找到文件
    if (count == 0) {
        free(files);
        *file_list = NULL;
        *file_count = 0;
        printf("No files found in directory %s\n", folder);
        return 0;
    }

    // 调整数组大小到实际文件数量
    if (count < capacity) {
        char **new_files = (char**)realloc(files, count * sizeof(char*));
        if (new_files != NULL) {
            files = new_files;
        }
    }

    // 按文件名排序
    qsort(files, (size_t)count, sizeof(*files), compare_file_paths_);

    *file_list = files;
    *file_count = count;
    printf("Total files found: %d\n", count);
    return 0;
}

// 释放文件列表内存
void free_file_list(char** files, int count) {
    if (files == NULL) return;

    for (int i = 0; i < count; i++) {
        if (files[i] != NULL) {
            free(files[i]);
        }
    }
    free(files);
}


int read_from_file_(char *file_name, char *ptr, int size)
{
    int fd;
    int read_size = 0;

    if (file_name == NULL || ptr == NULL || size <= 0) {
        printf("read file: invalid argument\n");
        return -1;
    }

    fd = open(file_name, O_RDONLY, 0);
    if (fd < 0) {
        printf("Failed to open: %s file\n", file_name);
        return -1;
    }

    while (read_size < size) {
        ssize_t chunk = read(fd, ptr + read_size, (size_t)(size - read_size));
        if (chunk < 0 && errno == EINTR) {
            continue;
        }
        if (chunk <= 0) {
            close(fd);
            printf("read file: %s failed!\n", file_name);
            return -1;
        }
        read_size += (int)chunk;
    }

    close(fd);
    printf("read file: %s success!\n", file_name);
    return 0;
}

int get_file_size_(char *file_name)
{
    int fd;
    off_t file_size;

    if (file_name == NULL) {
        return -1;
    }

    fd = open(file_name, O_RDONLY, 0);
    if (fd < 0) {
        printf("Failed to open file:%s\n", file_name);
        return -1;
    }

    file_size = lseek(fd, 0, SEEK_END);
    close(fd);
    if (file_size < 0 || file_size > INT_MAX) {
        printf("Failed to get file size:%s\n", file_name);
        return -1;
    }
    return (int)file_size;
}

void *malloc_aligned_(size_t size, size_t alignment) {
    // 分配额外的内存以确保可以对齐
    void *original_ptr = malloc(size + alignment - 1 + sizeof(void *));
    if (original_ptr == NULL) {
        printf("内存分配失败！\n");
        return NULL;
    }
    memset(original_ptr, 0, size + alignment - 1 + sizeof(void *));

    // 计算对齐后的地址
    void *aligned_ptr = (void *)(((size_t)original_ptr + alignment - 1 + sizeof(void *)) & ~(alignment - 1));

    // 存储原始指针以便后续释放
    ((void **)aligned_ptr)[-1] = original_ptr;

    return aligned_ptr;
}

void free_aligned_(void *aligned_ptr) {
    if (aligned_ptr != NULL) {
        // 获取原始指针
        void *original_ptr = ((void **)aligned_ptr)[-1];
        // 释放原始指针
        free(original_ptr);
    }
}

#ifdef MODEL_BUFF
static int load_model_buffer_(char **dst,
                              const unsigned char *src,
                              size_t size,
                              const char *name)
{
    if (dst == NULL || src == NULL || size == 0U) {
        return -1;
    }

    *dst = (char *)malloc_aligned_(size, 64);
    if (*dst == NULL) {
        printf("%s model buffer allocation failed: %u\n",
               name != NULL ? name : "unknown", (unsigned int)size);
        return -1;
    }
    memcpy(*dst, src, size);
    printf("%s model: %p %u\n", name != NULL ? name : "unknown",
           (void *)*dst, (unsigned int)size);
    return 0;
}
#endif

static void free_model_buffer_(char **buffer)
{
    if (buffer != NULL && *buffer != NULL) {
        free_aligned_(*buffer);
        *buffer = NULL;
    }
}

static void free_face_model_buffers_(void)
{
    free_model_buffer_(&six_model_data);
}

static float calc_face_box_area(const IVSRect *box)
{
    float width = box->br.x - box->ul.x + 1.0f;
    float height = box->br.y - box->ul.y + 1.0f;
    if (width <= 0.0f || height <= 0.0f) {
        return -1.0f;
    }
    return width * height;
}

static int facecap_result_count_(const facecap_param_output_t *result)
{
    if (result == NULL || result->count <= 0) {
        return 0;
    }
    return result->count < FACECAP_NUM_OF_FACES
               ? result->count
               : FACECAP_NUM_OF_FACES;
}

static int select_largest_face(const facecap_param_output_t *result)
{
    int best_index = -1;
    float best_area = -1.0f;

    if (result == NULL) {
        return -1;
    }

    for (int i = 0; i < facecap_result_count_(result); ++i) {
        if (result->face[i].class_id != SAMPLE_FACE_CLASS_ID) {
            continue;
        }

        const IVSRect *box = &result->face[i].show_box;
        float area = calc_face_box_area(box);

        printf("face candidate track_id[%d]: face_index=%d area=%.1f conf=%.3f blur=%.3f yaw=%.3f pitch=%.3f roll=%.3f attr=%.3f box=[%d,%d,%d,%d]\n",
               result->face[i].track_id, i, area,
               result->face[i].confidence, result->face[i].blur_score,
               result->face[i].face_pose_res.yaw, result->face[i].face_pose_res.pitch,
               result->face[i].face_pose_res.roll, result->face[i].face_quality_score,
               (int)box->ul.x, (int)box->ul.y, (int)box->br.x, (int)box->br.y);

        if (area > best_area) {
            best_index = i;
            best_area = area;
        }
    }

    return best_index;
}

int sample_ivs_facecap_start(int grp_num,
                             int chn_num,
                             IMPIVSInterface **interface)
{
    int ret = 0;
    facecap_param_input_t param;
    uint32_t facecap_ver = facecap_get_version_info();

    printf("facecap version check: head file version: %08x, lib version: %08x\n",
           FACECAP_VERSION_NUM, facecap_ver);
    if (facecap_ver != FACECAP_VERSION_NUM) {
        printf("The version numbers of head file and lib do not match, head file version: %08x, lib version: %08x\n",
               FACECAP_VERSION_NUM, facecap_ver);
        return -1;
    }

    memset(&param, 0, sizeof(facecap_param_input_t));

    param.use_six_model = true;
#ifdef MODEL_BUFF
    param.six_model_size = FaceSixModelSize;
    if (load_model_buffer_(&six_model_data, FaceSixModelData,
                           param.six_model_size, "six_model_ir") != 0) {
        return -1;
    }
    param.six_model_path = six_model_data;
#else
    param.six_model_path = FACE_SAMPLE_MODEL_DIR "/face_six_models_ir.mgk";
#endif
    param.max_face_box = 10;
    param.sense = 3;
    printf("param.sense:%d\n", param.sense);
    param.detdist = 320;
    printf("param.detdist:%d\n", param.detdist);
    /* FaceCap 输入 ROI：左上角坐标 (roi_x, roi_y)，以及 ROI 的宽高。 */
    param.roi_x = 0;       /* ROI 左上角 x，单位：像素。 */
    param.roi_y = 0;       /* ROI 左上角 y，单位：像素。 */
    param.roi_w = 480;     /* ROI 宽度，覆盖当前 480 像素宽输入帧。 */
    param.roi_h = 640;     /* ROI 高度，覆盖当前 640 像素高输入帧。 */
    printf("param.roi(x,y,w,h): %d,%d,%d,%d\n",
           param.roi_x, param.roi_y, param.roi_w, param.roi_h);
    param.rot90 = false;

#ifdef ONLY_DET
    param.switch_face_pose = false;
    param.switch_face_blur = false;
    param.switch_landmark = false;
#else
    param.switch_face_pose = true;
    param.switch_face_blur = true;
    param.switch_landmark = true;
#endif
    param.ptime = 0;
    param.threshold = 0.2;
    param.blur_threshold = 0.1;
    param.pose_threshold[0] = 45.f;
    param.pose_threshold[1] = 45.f;
    param.pose_threshold[2] = 45.f;
    param.quality_cycle = 1;
    param.fast_update_param = false;
    param.sensor_size = FACE_SENSOR_SIZE;

    printf("--------------------------------------\n");
    *interface = FaceCapInterfaceInit(&param);
    if (*interface == NULL) {
        printf("%s: IMP_IVS_CreateGroup(%d) failed\n", TAG, grp_num);
        free_face_model_buffers_();
        return -1;
    }

    ret = (*interface)->init(*interface);
    if (ret < 0) {
        printf("interface_init error\n");
        (*interface)->exit(*interface);
        FaceCapInterfaceExit(*interface);
        *interface = NULL;
        free_face_model_buffers_();
        return -1;
    }

#ifndef ONLY_DET
    uint32_t facerec_ver = facerec_get_version_info();

    printf("facerec version check: head file version: %08x, lib version: %08x\n",
           FACEREC_VERSION_NUM, facerec_ver);
    if (facerec_ver != FACEREC_VERSION_NUM) {
        printf("The version numbers of head file and lib do not match, head file version: %08x, lib version: %08x\n",
               FACEREC_VERSION_NUM, facerec_ver);
        (*interface)->exit(*interface);
        FaceCapInterfaceExit(*interface);
        *interface = NULL;
        free_face_model_buffers_();
        return -1;
    }
    uint32_t liveness_ver = faceliveness_get_version_info();
    printf("faceliveness version check: head file version: %08x, lib version: %08x\n",
           FACELIVENESS_VERSION_NUM, liveness_ver);
    if (liveness_ver != FACELIVENESS_VERSION_NUM) {
        printf("The version numbers of liveness head file and lib do not match\n");
        (*interface)->exit(*interface);
        FaceCapInterfaceExit(*interface);
        *interface = NULL;
        free_face_model_buffers_();
        return -1;
    }

    uintptr_t rec_net = 0;
    uintptr_t liveness_net = 0;
    if (FaceCapInterfaceGetModelHandle(*interface, FACECAP_MODEL_IDX_REC,
                                       &rec_net) != 0 ||
        FaceCapInterfaceGetModelHandle(*interface, FACECAP_MODEL_IDX_LIVENESS,
                                       &liveness_net) != 0) {
        printf("Failed to get shared face model handles\n");
        (*interface)->exit(*interface);
        FaceCapInterfaceExit(*interface);
        *interface = NULL;
        free_face_model_buffers_();
        return -1;
    }

    memset(&rec_handle, 0, sizeof(rec_handle));
    rec_handle.use_shared_rec_net = true;
    rec_handle.shared_rec_net = rec_net;
    ret = jz_ivs_facerec_FaceRec_Init(&rec_handle);
    if (ret < 0) {
        printf("jz_ivs_facerec_FaceRec_Init failed, ret=%d\n", ret);
        (*interface)->exit(*interface);
        FaceCapInterfaceExit(*interface);
        *interface = NULL;
        free_face_model_buffers_();
        return ret;
    }

    memset(&liveness_handle, 0, sizeof(liveness_handle));
    /* 滑窗长度为 2，窗口内至少 2 帧判活才输出通过。 */
    liveness_handle.liveness_window_size = 2;
    liveness_handle.liveness_live_count_threshold = 2;
    liveness_handle.model_type = FACELIVENESS_MODEL_TYPE_IR;
    liveness_handle.use_shared_liveness_net = true;
    liveness_handle.shared_liveness_net = liveness_net;

    ret = jz_faceliveness_init(&liveness_handle);
    if (ret != 0) {
        printf("jz_faceliveness_init failed, ret=%d\n", ret);
        memset(&liveness_handle, 0, sizeof(liveness_handle));
        jz_ivs_facerec_FaceRec_DeInit(&rec_handle);
        (*interface)->exit(*interface);
        FaceCapInterfaceExit(*interface);
        *interface = NULL;
        free_face_model_buffers_();
        return ret;
    }
#endif
    return 0;
}

int sample_ivs_facecap_stop(int chn_num,
                            IMPIVSInterface *interface,
                            rec_handle_t *handle)
{
    int ret = 0;

#ifndef ONLY_DET
    if (liveness_handle.handle) {
        int liveness_ret = jz_faceliveness_destroy(&liveness_handle);
        if (liveness_ret != 0) {
            printf("jz_faceliveness_destroy failed, ret=%d\n", liveness_ret);
            ret = liveness_ret;
        }
        memset(&liveness_handle, 0, sizeof(liveness_handle));
    }
    if (handle) {
        ret = jz_ivs_facerec_FaceRec_DeInit(handle);
    }
#endif
    if (interface) {
        interface->exit(interface);
        FaceCapInterfaceExit(interface);
    }
#ifdef MODEL_BUFF
    free_face_model_buffers_();
#endif
    return ret;
}

static sample_config_t sample_default_config_(void)
{
    sample_config_t config;

    memset(&config, 0, sizeof(config));
    /* Board mount point for samples/input/{rgb,ir}; RGB and IR are independent streams. */
    config.input_dir = FACE_SAMPLE_INPUT_DIR;
    config.face_lib_path = FACE_SAMPLE_FACE_LIB_PATH;
    config.frame_width = 480;
    config.frame_height = 640;
    config.ir_sensor_index = SAMPLE_IR_SENSOR_INDEX;
    config.rgb_sensor_index = SAMPLE_RGB_SENSOR_INDEX;
    config.register_mode = false;
    config.liveness_threshold = SAMPLE_LIVENESS_THRESHOLD;
    config.compare_threshold = SAMPLE_COMPARE_THRESHOLD;
    return config;
}

static void sample_log_(sample_context_t *ctx, const char *format, ...)
{
    va_list args;

    (void)ctx;
    if (!format) {
        return;
    }

    va_start(args, format);
    vprintf(format, args);
    va_end(args);
}

static int sample_min_int_(int lhs, int rhs)
{
    return lhs < rhs ? lhs : rhs;
}

static void sample_context_zero_(sample_context_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
}

static void sample_context_deinit_(sample_context_t *ctx)
{
    if (!ctx) {
        return;
    }

    free_file_list(ctx->rgb_files, ctx->rgb_file_count);
    free_file_list(ctx->ir_files, ctx->ir_file_count);
    ctx->rgb_files = NULL;
    ctx->rgb_file_count = 0;
    ctx->ir_files = NULL;
    ctx->ir_file_count = 0;
    free_aligned_(ctx->rgb_buffer);
    free_aligned_(ctx->ir_buffer);
    ctx->rgb_buffer = NULL;
    ctx->ir_buffer = NULL;
    if (ctx->facecap) {
        sample_ivs_facecap_stop(0, ctx->facecap, &rec_handle);
        ctx->facecap = NULL;
    }
    if (ctx->face_lib.items) {
        free(ctx->face_lib.items);
        ctx->face_lib.items = NULL;
    }
    ctx->face_lib.count = 0;
    ctx->face_lib.capacity = 0;
}

static int sample_context_init_(sample_context_t *ctx, const sample_config_t *config)
{
    char rgb_dir[MAX_FILEPATH_LEN];
    char ir_dir[MAX_FILEPATH_LEN];
    int ret;

    if (!ctx || !config) {
        return -1;
    }
    sample_context_zero_(ctx);
    ctx->config = *config;
    ctx->face_lib.capacity = 1200;
    ctx->face_lib.items = malloc(sizeof(face_lib_item_t) * ctx->face_lib.capacity);
    if (!ctx->face_lib.items) {
        return -1;
    }

    ret = read_face_lib(ctx->config.face_lib_path, &ctx->face_lib);
    if (ret != 0 && !ctx->config.register_mode) {
        printf("Failed to load face library: %s\n", ctx->config.face_lib_path);
        sample_context_deinit_(ctx);
        return ret;
    }

    ret = sample_ivs_facecap_start(0, 0, &ctx->facecap);
    if (ret < 0) {
        sample_context_deinit_(ctx);
        return ret;
    }

    ctx->frame_size = ctx->config.frame_width * ctx->config.frame_height * 3 / 2;
    ctx->rgb_buffer = malloc_aligned_((size_t)ctx->frame_size, 64);
    ctx->ir_buffer = malloc_aligned_((size_t)ctx->frame_size, 64);
    if (!ctx->rgb_buffer || !ctx->ir_buffer) {
        printf("Failed to allocate image buffers\n");
        sample_context_deinit_(ctx);
        return -1;
    }

    ret = snprintf(rgb_dir, sizeof(rgb_dir), "%s/rgb", ctx->config.input_dir);
    if (ret < 0 || ret >= (int)sizeof(rgb_dir)) {
        printf("RGB input directory path is too long\n");
        sample_context_deinit_(ctx);
        return -1;
    }
    ret = snprintf(ir_dir, sizeof(ir_dir), "%s/ir", ctx->config.input_dir);
    if (ret < 0 || ret >= (int)sizeof(ir_dir)) {
        printf("IR input directory path is too long\n");
        sample_context_deinit_(ctx);
        return -1;
    }

    ret = read_files_in_dir(rgb_dir, &ctx->rgb_files, &ctx->rgb_file_count);
    if (ret != 0 || ctx->rgb_file_count == 0) {
        printf("No RGB input files found in %s\n", rgb_dir);
        sample_context_deinit_(ctx);
        return -1;
    }
    if (!ctx->config.register_mode) {
        ret = read_files_in_dir(ir_dir, &ctx->ir_files, &ctx->ir_file_count);
        if (ret != 0 || ctx->ir_file_count == 0) {
            printf("No IR input files found in %s\n", ir_dir);
            sample_context_deinit_(ctx);
            return -1;
        }
    }

    return 0;
}

static int sample_run_facecap_(sample_context_t *ctx, const unsigned char *data,
                               int sensor_index, int frame_index, facecap_param_output_t **result)
{
    IVSFrame frame;
    int ret;

    if (!ctx || !ctx->facecap || !data || !result) {
        return -1;
    }
    *result = NULL;
    memset(&frame, 0, sizeof(frame));
    frame.index = frame_index;
    frame.sensor_index = sensor_index;
    frame.width = ctx->config.frame_width;
    frame.height = ctx->config.frame_height;
    frame.data = (unsigned char *)data;

    ret = ctx->facecap->preProcessSync(ctx->facecap, &frame);
    if (ret < 0) {
        return ret;
    }
    ret = ctx->facecap->processAsync(ctx->facecap, &frame);
    if (ret < 0) {
        return ret;
    }
    ret = ctx->facecap->getResult(ctx->facecap, (void **)result);
    if (ret < 0 || !*result) {
        return ret < 0 ? ret : -1;
    }
    return 0;
}

static void sample_release_facecap_result_(sample_context_t *ctx, facecap_param_output_t **result)
{
    if (ctx && ctx->facecap && result && *result) {
        ctx->facecap->releaseResult(ctx->facecap, (void **)result);
        *result = NULL;
    }
}

static bool sample_quality_gate_(const faceCap_face_info *face, bool register_mode)
{
    if (!face) {
        return false;
    }
    if (register_mode) {
        return face->confidence > 0.4f && face->blur_score > 0.4f &&
               fabsf(face->face_pose_res.yaw) < 20.0f &&
               fabsf(face->face_pose_res.pitch) < 20.0f &&
               fabsf(face->face_pose_res.roll) < 20.0f &&
               face->face_quality_score > 0.85f;
    }
    return face->confidence >= 0.45f && face->blur_score >= 0.1f &&
           fabsf(face->face_pose_res.yaw) <= 20.0f &&
           fabsf(face->face_pose_res.pitch) <= 20.0f &&
           fabsf(face->face_pose_res.roll) <= 20.0f &&
           face->face_quality_score > 0.2f;
}

static int sample_process_ir_(sample_context_t *ctx, const char *path, int frame_index,
                              sample_liveness_result_t *live)
{
    facecap_param_output_t *result = NULL;
    faceCap_face_info *face;
    faceliveness_input_t input;
    int face_index;
    int ret;

    if (!ctx || !live || !path) {
        return -1;
    }
    memset(live, 0, sizeof(*live));
    live->track_id = -1;
    if (get_file_size_((char *)path) != ctx->frame_size ||
        read_from_file_((char *)path, (char *)ctx->ir_buffer, ctx->frame_size) != 0) {
        sample_log_(ctx, "IR input unavailable: %s\n", path);
        return -1;
    }

    ret = sample_run_facecap_(ctx, ctx->ir_buffer, ctx->config.ir_sensor_index,
                              frame_index, &result);
    if (ret < 0) {
        sample_log_(ctx, "IR FaceCap failed: ret=%d\n", ret);
        return ret;
    }
    face_index = select_largest_face(result);
    if (face_index < 0) {
        sample_log_(ctx, "IR FaceCap found no face: %s\n", path);
        sample_release_facecap_result_(ctx, &result);
        return 0;
    }

    face = &result->face[face_index];
    live->track_id = face->track_id;
    memset(&input, 0, sizeof(input));
    input.buf = ctx->ir_buffer;
    input.track_id = face->track_id;
    input.ori_width = ctx->config.frame_width;
    input.ori_height = ctx->config.frame_height;
    input.x0 = face->show_box.ul.x;
    input.y0 = face->show_box.ul.y;
    input.x1 = face->show_box.br.x;
    input.y1 = face->show_box.br.y;
    for (int i = 0; i < NUM_OF_LANDMARK; ++i) {
        input.landmark[i] = (int)face->landmark72[i];
    }

    ret = jz_faceliveness_process(&liveness_handle, &input,
                                  &live->output, &ctx->config.liveness_threshold);
    live->score = live->output.liveness_score;
    live->passed = ret == 0 && live->output.classification == 1;
    sample_log_(ctx, "IR liveness: path=%s track_id=%d class=%d score=%.4f pass=%d\n",
                path, live->track_id, live->output.classification,
                live->score, live->passed ? 1 : 0);
    sample_release_facecap_result_(ctx, &result);
    return ret;
}

static int sample_process_rgb_(sample_context_t *ctx, const char *path, int frame_index,
                               sample_rgb_result_t *rgb)
{
    facecap_param_output_t *result = NULL;
    faceCap_face_info *face;
    int face_index;
    int ret;

    if (!ctx || !rgb || !path) {
        return -1;
    }
    memset(rgb, 0, sizeof(*rgb));
    if (get_file_size_((char *)path) != ctx->frame_size ||
        read_from_file_((char *)path, (char *)ctx->rgb_buffer, ctx->frame_size) != 0) {
        sample_log_(ctx, "RGB input unavailable: %s\n", path);
        return -1;
    }

    ret = sample_run_facecap_(ctx, ctx->rgb_buffer, ctx->config.rgb_sensor_index,
                              frame_index, &result);
    if (ret < 0) {
        sample_log_(ctx, "RGB FaceCap failed: ret=%d path=%s\n", ret, path);
        return ret;
    }
    face_index = select_largest_face(result);
    if (face_index < 0) {
        sample_log_(ctx, "RGB FaceCap found no face: %s\n", path);
        sample_release_facecap_result_(ctx, &result);
        return 0;
    }

    face = &result->face[face_index];
    rgb->detected = true;
    rgb->track_id = face->track_id;
    rgb->face = *face;
    rgb->quality_ok = sample_quality_gate_(face, ctx->config.register_mode);
    sample_log_(ctx, "RGB face: path=%s track_id=%d quality=%d conf=%.3f blur=%.3f ypr=%.1f/%.1f/%.1f score=%.3f\n",
                path, rgb->track_id, rgb->quality_ok ? 1 : 0,
                face->confidence, face->blur_score,
                face->face_pose_res.yaw, face->face_pose_res.pitch,
                face->face_pose_res.roll, face->face_quality_score);
    if (!rgb->quality_ok) {
        sample_release_facecap_result_(ctx, &result);
        return 0;
    }

    sample_release_facecap_result_(ctx, &result);
    return 0;
}

static int sample_extract_rgb_feature_(sample_context_t *ctx, const char *path,
                                       sample_rgb_result_t *rgb)
{
    face_core_image_t image;
    fr_core_input_t input;
    int ret;

    if (!ctx || !path || !rgb || !rgb->quality_ok) {
        return -1;
    }

    memset(&image, 0, sizeof(image));
    image.buf = ctx->rgb_buffer;
    image.ori_width = ctx->config.frame_width;
    image.ori_height = ctx->config.frame_height;
    image.rectangle.x = rgb->face.show_box.ul.x;
    image.rectangle.y = rgb->face.show_box.ul.y;
    image.rectangle.width = sample_min_int_(ctx->config.frame_width - 1,
                                            rgb->face.show_box.br.x - rgb->face.show_box.ul.x + 1);
    image.rectangle.height = sample_min_int_(ctx->config.frame_height - 1,
                                             rgb->face.show_box.br.y - rgb->face.show_box.ul.y + 1);
    image.face_quality_score = rgb->face.face_quality_score;
    for (int i = 0; i < NUM_OF_LANDMARK; ++i) {
        image.landmark[i] = (int)rgb->face.landmark72[i];
    }
    memset(&input, 0, sizeof(input));
    input.image = &image;
    input.select_flag = false;
    input.select_thresh = 0.7f;
    input.select_step = 1;
    ret = jz_ivs_facerec_FaceRec_FeatureCalc(&rec_handle, &input, &rgb->feature);
    if (ret != 0) {
        sample_log_(ctx, "FaceRec feature calculation failed: ret=%d path=%s\n",
                    ret, path);
        return ret;
    }
    return 0;
}

static int sample_recognize_(sample_context_t *ctx, sample_rgb_result_t *rgb)
{
    uint16_t **base_features;
    facerec_output_t result;
    int ret;

    memset(&result, 0, sizeof(result));
    if (!ctx || !rgb || !rgb->quality_ok) {
        return -1;
    }
    if (ctx->face_lib.count <= 0) {
        sample_log_(ctx, "recognition skipped: face library is empty\n");
        ctx->recognition_failed++;
        return -1;
    }

    base_features = malloc(sizeof(*base_features) * (size_t)ctx->face_lib.count);
    if (!base_features) {
        ctx->recognition_failed++;
        return -1;
    }
    for (int i = 0; i < ctx->face_lib.count; ++i) {
        base_features[i] = ctx->face_lib.items[i].feature.emb;
    }
    ret = jz_ivs_facerec_FaceRec_ScoreCalc(
        rgb->feature.emb, base_features, ctx->face_lib.count,
        &result.score, &result.match_index, &result.min_dist,
        1, 0.117f, ctx->config.compare_threshold, 10, 1.0f);
    free(base_features);
    sample_log_(ctx, "FaceRec compare: score=%.4f min_dist=%.4f index=%d ret=%d\n",
                result.score, result.min_dist, result.match_index, ret);
    if (ret >= 0 && result.match_index >= 0 &&
        result.match_index < ctx->face_lib.count &&
        result.min_dist < ctx->config.compare_threshold) {
        sample_log_(ctx, "Recognition success: %s track_id=%d\n",
                    ctx->face_lib.items[result.match_index].id, rgb->track_id);
        ctx->recognition_success++;
        return 0;
    }
    sample_log_(ctx, "Recognition failed: track_id=%d\n", rgb->track_id);
    ctx->recognition_failed++;
    return -1;
}

static int sample_register_(sample_context_t *ctx, const char *path, const sample_rgb_result_t *rgb)
{
    const char *base_name;
    const char *dot;
    char id[MAX_ID_LEN];
    uint16_t **base_features = NULL;
    facerec_output_t compare;
    int ret;
    int id_len;
    int fd;

    memset(&compare, 0, sizeof(compare));
    if (!ctx || !path || !rgb || !rgb->quality_ok) {
        return -1;
    }
    base_name = strrchr(path, '/');
    base_name = base_name ? base_name + 1 : path;
    dot = strrchr(base_name, '.');
    id_len = dot ? (int)(dot - base_name) : (int)strlen(base_name);
    if (id_len <= 0) {
        return -1;
    }
    if (id_len >= MAX_ID_LEN) {
        id_len = MAX_ID_LEN - 1;
    }
    memcpy(id, base_name, (size_t)id_len);
    id[id_len] = '\0';

    /* Use the same ScoreCalc result container as recognition, with flag=0 for registration. */
    if (ctx->face_lib.count > 0) {
        base_features = malloc(sizeof(*base_features) * (size_t)ctx->face_lib.count);
        if (!base_features) {
            sample_log_(ctx, "Failed to allocate registration base features\n");
            ctx->registration_failed++;
            return -1;
        }
        for (int i = 0; i < ctx->face_lib.count; ++i) {
            base_features[i] = ctx->face_lib.items[i].feature.emb;
        }
        ret = jz_ivs_facerec_FaceRec_ScoreCalc(
            (uint16_t *)rgb->feature.emb, base_features, ctx->face_lib.count,
            &compare.score, &compare.match_index, &compare.min_dist,
            0, 0.12f, 1.2f, 10, 1.0f);
        free(base_features);
        base_features = NULL;
        sample_log_(ctx, "Registration compare: score=%.4f index=%d min_dist=%.4f ret=%d\n",
                    compare.score, compare.match_index, compare.min_dist, ret);
        if (compare.match_index >= 0 &&
            compare.match_index < ctx->face_lib.count && compare.min_dist < 1.2f) {
            sample_log_(ctx, "Registration rejected: similar to %s (distance=%.4f)\n",
                        ctx->face_lib.items[compare.match_index].id, compare.min_dist);
            ctx->registration_failed++;
            return -1;
        }
    }

    fd = open(ctx->config.face_lib_path, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd < 0) {
        sample_log_(ctx, "Failed to open face library for registration: %s (%s)\n",
                    ctx->config.face_lib_path, strerror(errno));
        ctx->registration_failed++;
        return -1;
    }
    if (write(fd, &id_len, sizeof(id_len)) != (ssize_t)sizeof(id_len) ||
        write(fd, id, (size_t)id_len) != (ssize_t)id_len ||
        write(fd, &rgb->feature, sizeof(rgb->feature)) != (ssize_t)sizeof(rgb->feature)) {
        close(fd);
        sample_log_(ctx, "Failed to append registered feature: %s\n", id);
        ctx->registration_failed++;
        return -1;
    }
    close(fd);
    if (append_face_lib_item(&ctx->face_lib, id, &rgb->feature) != 0) {
        ctx->registration_failed++;
        return -1;
    }
    ctx->registration_success++;
    sample_log_(ctx, "Registration success: %s\n", id);
    return 0;
}

static int sample_run_(sample_context_t *ctx)
{
    if (!ctx || !ctx->rgb_files || ctx->rgb_file_count <= 0) {
        return -1;
    }

    if (!ctx->config.register_mode && (!ctx->ir_files || ctx->ir_file_count <= 0)) {
        return -1;
    }

    if (ctx->config.register_mode) {
        for (int i = 0; i < ctx->rgb_file_count; ++i) {
            sample_rgb_result_t rgb;

            sample_log_(ctx, "sample RGB frame %d/%d: %s\n",
                        i + 1, ctx->rgb_file_count, ctx->rgb_files[i]);
            if (sample_process_rgb_(ctx, ctx->rgb_files[i], i, &rgb) != 0 ||
                !rgb.quality_ok) {
                continue;
            }
            if (sample_extract_rgb_feature_(ctx, ctx->rgb_files[i], &rgb) != 0) {
                continue;
            }
            (void)sample_register_(ctx, ctx->rgb_files[i], &rgb);
        }
        return 0;
    }

    /* Read one IR file and one RGB file per iteration; filenames are independent. */
    for (int i = 0; i < ctx->rgb_file_count && i < ctx->ir_file_count; ++i) {
        const char *ir_path = ctx->ir_files[i];
        const char *rgb_path = ctx->rgb_files[i];
        sample_liveness_result_t live = {0};
        sample_rgb_result_t rgb = {0};

        sample_log_(ctx, "sample frame %d: IR=%s RGB=%s\n",
                    i + 1, ir_path, rgb_path);
        if (sample_process_ir_(ctx, ir_path, i, &live) != 0) {
            sample_log_(ctx, "IR file read or processing failed, pause sample\n");
            break;
        }
        if (sample_process_rgb_(ctx, rgb_path, i, &rgb) != 0) {
            sample_log_(ctx, "RGB file read or processing failed, pause sample\n");
            break;
        }
        if (!rgb.quality_ok) {
            continue;
        }
        if (!live.passed) {
            sample_log_(ctx, "RGB recognition skipped: IR liveness did not pass\n");
            continue;
        }
        if (sample_extract_rgb_feature_(ctx, rgb_path, &rgb) != 0) {
            continue;
        }
        (void)sample_recognize_(ctx, &rgb);
    }
    return 0;
}

static void sample_print_summary_(const sample_context_t *ctx)
{
    if (!ctx) {
        return;
    }
    printf("\n================ Face Sample Summary ================\n");
    printf("recognition_success=%d recognition_failed=%d\n",
           ctx->recognition_success, ctx->recognition_failed);
    printf("registration_success=%d registration_failed=%d\n",
           ctx->registration_success, ctx->registration_failed);
    printf("rgb_input_files=%d ir_input_files=%d\n",
           ctx->rgb_file_count, ctx->ir_file_count);
    printf("======================================================\n");
}

void ivs_facerec(void)
{
    sample_config_t config = sample_default_config_();
    sample_context_t context;
    int ret;

    sample_context_zero_(&context);
    printf("vendor init...\n");
    ret = sample_context_init_(&context, &config);
    if (ret == 0) {
        ret = sample_run_(&context);
    }
    sample_print_summary_(&context);
    sample_context_deinit_(&context);
    printf("sample end ret=%d\n", ret);
}
