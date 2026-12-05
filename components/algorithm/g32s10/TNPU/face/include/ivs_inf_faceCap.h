#ifndef __IVS_INF_FACECAP_H__
#define __IVS_INF_FACECAP_H__

#ifdef __cplusplus
#if __cplusplus
extern "C"
{
#endif
#endif /* __cplusplus */

#include "ivs_common.h"
#include <stddef.h>
#define FACECAP_VERSION_NUM 0x00000010
#define FACECAP_NUM_OF_FACES 10

typedef enum {
    FACECAP_MODEL_IDX_DET = 0,
    FACECAP_MODEL_IDX_ATT,
    FACECAP_MODEL_IDX_BLUR,
    FACECAP_MODEL_IDX_POSE,
    FACECAP_MODEL_IDX_LIVENESS,
    FACECAP_MODEL_IDX_REC,
} facecap_model_idx_e;

uint32_t facecap_get_version_info(void);

/*
 * @fn int FaceCap_CropResizeNV12(uint8_t* input, int input_height, int input_width,
                                  uint8_t* output, int output_height, int output_width,
                                  bool cvtbgra, int x1, int y1, int x2, int y2);
 *
 * 在给定的NV12图像中扣取ROI图像。
 *
 * @param[in] input         输入NV12图像首地址
 * @param[in] input_height  输入NV12图像的高
 * @param[in] input_width   输入NV12图像的宽
 * @param[out] output       输出ROI图像的首地址
 * @param[in] output_height 输出ROI图像的高
 * @param[in] output_width  输出ROI图像的宽
 * @param[in] cvtbgra       输入ROI图像的格式，true: BGRA，false: NV12
 * @param[in] x1            输入ROI在NV12图像里左上角x坐标
 * @param[in] y1            输入ROI在NV12图像里左上角y坐标
 * @param[in] x2            输入ROI在NV12图像里右下角x坐标
 * @param[in] y2            输入ROI在NV12图像里右下角y坐标
 *
 * @retval -1 失败,输入参数配置不正确
 * @retval 0 成功,
 *
 * @remark 无
 *
 * @attention output 需提预先开辟内存空间
 */
int FaceCap_CropResizeNV12(uint8_t* input, int input_height, int input_width,
                           uint8_t* output, int output_height, int output_width,
                           bool cvtbgra, int x1, int y1, int x2, int y2);

struct IMPIVSInterface;
int FaceCapInterfaceGetModelHandle(struct IMPIVSInterface *inf, int model_index,
                                   uintptr_t *handle);

/*
 * 人脸信息角度结构体
 */
typedef struct {
    float yaw;    /**< 偏航角：头部左右转动，正值表示向左转，负值表示向右转  范围:[-90°, 90°] >*/
    float pitch;  /**< 俯仰角：头部上下点头，正值表示抬头，负值表示低头 范围:[-45°, 45°] >*/
    float roll;   /**< 滚转角：头部侧向倾斜，正值表示向左倾斜，负值表示向右倾斜 范围:[-45°, 45°] >*/
}faceCap_face_pose;

/*
 * 人脸信息结构体
 */
typedef struct {
    IVSRect box; /**< 人脸完成扩充后的坐标，基于该坐标可以完成抠图操作用于人脸识别流程 */
    IVSRect show_box; /**< 人脸区域真实坐标 */
    int class_id; /**< reserved 预留接口>*/
    int track_id; /**< 人脸跟踪id>*/
    float face_quality_score; /**< 人脸质量得分>*/
    bool face_state_quality;  /**< 人脸质量状态 0：质量不满足 1：质量满足（可用于抠图、识别）>*/
    faceCap_face_pose face_pose_res; /**< reserved 预留接口**/
    float confidence; /**< 人脸检测结果的置信度 */
    float blur_score; /**< reserved 预留接口 */
    float landmark72[144]; /**< 人脸72个关键点,参考坐标原点为输入图像的(0，0)点>*/
    float relative_landmark72[144]; /**< 人脸72个关键点，参考坐标原点为(box.x,box.y),配合box用于人脸识别流程>*/
    int mask; /**口罩检测结果，0:没有戴口罩，1:戴口罩，-1:初始值没有含义.*/
    int left_eye_status; /**< reserved 预留接口*/
    int right_eye_status; /**< reserved 预留接口*/
    float faceLivenessScore; /**< reserved 预留接口 */
}faceCap_face_info;

/*
 * 人脸检测输入结构体
 */
typedef struct facecap_param_input_t {
    int ptime; /**< 1: 打印算法处理时间信息，用于debug; 0 :不打印处理时间.*/
    const char* detect_model_path;
    const char* attr_model_path;
    const char* blur_model_path;
    const char* pose_model_path;
    size_t det_model_size;
    size_t attr_model_size;
    size_t blur_model_size;
    size_t pose_model_size;
    unsigned int max_face_box; /**< 人脸检测处理过程中保留的框数量 */
    int sense; /**< 灵敏度等级，分4个等级 0～3，等级越高检测越灵敏 */
    int detdist; /**< 检测距离等级，分3个等级 0～2,等级越高检测距离越远 */
    int skip_num; /**< 跳帧数目 */
    unsigned int delay; /**< 预留接口 */
    IVSFrameInfo frameInfo; /**< 帧信息 */
    bool rot90; /**< reserved 预留接口 图像是否顺时针旋转90度*/
    /*注意 进行人脸选优抓拍时要同时打开 switch_face_pose/switch_face_blur/switch_landmark 这几个开关，否则无法进行结果选优.*/
    bool switch_face_pose; /**< 人脸角度开关，true: 打开，face_quality_score，face_state_quality会输出正常结果，false: 关闭 face_quality_score=-1.0 face_state_quality=0 处于无效状态.*/
    bool switch_face_blur; /**< 人脸模糊开关，true: 打开，blur_score 会输出正常结果，false: 关闭 blur_score=-1.0 结果无效. 注意，模糊开关打开的同时要打开人脸角度开关否则无法运行.*/
    bool switch_landmark;    /* < 人脸关键点开关，true: 打开 landmark72 会输出正常结果，false:关闭，landmark72 结果无效 预留接口> */
    float threshold; /**< 人脸质量阈值，0-1.8，默认值0.85（人脸质量达到要求，得分越高，质量越高）>*/
    float pose_threshold[3]; /*人脸角度阈值 0:yaw 1:pitch 2:roll 默认值 0:20 1:15 2:15 fabsf(yaw)<20 fabsf(pitch)<15 fabsf(roll)<15*/
    float blur_threshold; /**< 人脸模糊阈值，0-1，默认值0.4（人脸模糊达到要求，得分越高，质量越高）>*/
    

    int quality_cycle; /**< 人脸质量检测周期，以帧为单位，默认值为24>*/
    int track_lifecycle; /**< 跟踪生命周期，已跟踪目标(已存在的track_id)在lifecycle内没有检测到则不再继续跟踪，以帧为单位，默认值为20>*/
    int sensor_size; /**< sensor count, default 1 */
    bool fast_update_param;/**< 快速更新参数，true: 快速更新，false: 重新加载模型 */

    /* 人脸 det 输入 ROI，坐标基于原始输入帧；始终生效。 */
    int roi_x; //roi左上角坐标x
    int roi_y; //roi左上角坐标y
    int roi_w; //roi区域w
    int roi_h; //roi区域h

    const char *six_model_path;
    size_t six_model_size;
    bool use_six_model;
}facecap_param_input_t;

/*
 * 人脸检测输出结构体
 */
typedef struct {
    int count; /**< 识别出人脸的个数 */
    faceCap_face_info face[FACECAP_NUM_OF_FACES]; /**< 识别出的人脸信息 */
    int64_t timeStamp; /**< 时间戳 */
    int sensor_index; /**< sensor index */
}facecap_param_output_t;

/*
 * facecap 调试信息段（在 IVS 内实现，调用方只负责传值）。
 *
 * 把 facecap 输出结构体 facecap_param_output_t 的 faceCap_face_info
 * 汇总成一段字符串：检测框、track_id、口罩、质量、模糊、置信度、角度。
 * FACEREC 与 face_liveness 的调试段由各自工程提供的
 * jz_rec_debug_info / jz_liveness_debug_info 生成，
 * 应用侧保存 JPEG 时依次调用三段接口拼成完整字符串，再作为 TEXT TLV
 * 写入 JPEG APP15 段（jz_jpeg_info 协议）。
 */

/**
 * @param buf  输出缓冲区，本段不带头部 '|'
 * @param cap  输出缓冲区容量
 * @param out  IVS facecap 输出结构体，可为 NULL
 * @return 实际写入字节数（不含结尾 '\0'），失败返回 <0
 */
int jz_det_debug_info(char *buf, size_t cap,
                                 const facecap_param_output_t *out);

#ifdef __cplusplus
#if __cplusplus
}
#endif
#endif /* __cplusplus */
#endif /* __IVS_INF_FACECAP_H__ */
