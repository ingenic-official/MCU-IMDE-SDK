#ifndef __FACE_LIVENESS_H__
#define __FACE_LIVENESS_H__
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
// #define clip(x, y) (x < 0 ? 0 : (x > y ? y : x))
// #define NMS_BLENDING 2
// #define IS_ALIGN_64(x) (((size_t)x) & 0x3F)
#define FACELIVENESS_VERSION_NUM 0x00000014
#define NUM_OF_LANDMARK 144
#define FACELIVENESS_MIN_FACE_SIZE 112
#define FACELIVENESS_DEFAULT_WINDOW_SIZE 1
#define FACELIVENESS_DEFAULT_LIVE_COUNT_THRESHOLD 1
#define FACELIVENESS_MAX_WINDOW_SIZE 32

typedef enum faceliveness_model_type_t {
    FACELIVENESS_MODEL_TYPE_RGB = 0,
    FACELIVENESS_MODEL_TYPE_IR = 1,
} faceliveness_model_type_t;


/* 句柄 */
typedef struct faceliveness_handle_t {
    void*       handle;   // 实际指向 faceliveness_var_t
    const char* model_path;   // 可能是“文件路径”也可能是“模型内存地址”
    size_t      model_size;   // 内存模式下的大小；文件模式下可为 0
    int         liveness_window_size;          // 多帧滑窗大小，<=0 时回退为单帧
    int         liveness_live_count_threshold; // 窗口内判活数量阈值
    int         model_type;                    // FACELIVENESS_MODEL_TYPE_RGB / FACELIVENESS_MODEL_TYPE_IR，默认0为RGB
    uintptr_t   shared_liveness_net;           // 六合一模型中的活体网络句柄
    bool        use_shared_liveness_net;
    // float threshold;
}faceliveness_handle_t;


typedef struct faceliveness_input_t{
    uint8_t  *buf;                                       /* image hand */
    // char  imagename[20];                            /* image name */
    int track_id;                                      /* face track id */
    int x0;
    int y0;
    int x1;
    int y1;
    int ori_width;
    int ori_height;
    int landmark[NUM_OF_LANDMARK];
}faceliveness_input_t;


typedef struct faceliveness_output_t{
    int classification;
    float liveness_score;
    float brightness; /* 人脸区域光照亮度（Y 均值 0~255） */
}faceliveness_output_t;

/*<-------------------------------单帧------------------------------->*/
/**
 * @brief 获取库版本号
 * @return 版本号，需与 FACELIVENESS_VERSION_NUM 一致
 */
uint32_t faceliveness_get_version_info(void);

/**
 * 生成 face_liveness 调试信息段（在 liveness 库内实现，调用方只负责传值）。
 * 段首带 '|'，可与 facecap/facerec 调试段直接拼接。
 *
 * @param buf  输出缓冲区
 * @param cap  输出缓冲区容量
 * @param out  faceliveness_output_t 输出结构体，可为 NULL
 * @return 实际写入字节数（不含结尾 '\0'），失败返回 <0
 */
int jz_liveness_debug_info(char *buf, size_t cap,
                                  const faceliveness_output_t *out);

/**
 * @brief 初始化活体模型
 * @param fl_handle 活体检查句柄，初始化前通过 model_type 选择 RGB 或 IR 模型
 * @return 0成功，其他失败
 */
int jz_faceliveness_init(faceliveness_handle_t *fl_handle);
/**
 * @brief 处理图像活体检查
 * @param fl_handle 活体检测句柄
 * @param input 输入图像数据（包含图像buffer、track_id、尺寸、landmark等）
 * @param output 输出活体数据（classification 为按 track_id 多帧滑窗融合后的结果）
 * @param threshold 活体检测阈值，建议0.5
 * @return 0成功，其他失败
 */
int jz_faceliveness_process(faceliveness_handle_t *fl_handle, faceliveness_input_t *input,faceliveness_output_t *output, float *threshold);
/**
 * @brief 销毁活体模型
 * @param fl_handle 活体检查句柄
 * @return 0成功，其他失败
 */
int jz_faceliveness_destroy(faceliveness_handle_t *fl_handle);
#endif
