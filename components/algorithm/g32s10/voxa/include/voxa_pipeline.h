#ifndef __VOXA_INCLUDE_VOXA_PIPELINE_H__
#define __VOXA_INCLUDE_VOXA_PIPELINE_H__

#include "voxa_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 创建指定类型 pipeline，并填充默认拓扑和默认参数。
 *
 * @param[in] context 已创建 context。
 * @param[in] type pipeline 类型（duplex/record/playback）。
 * @return 成功返回 pipeline 指针，失败返回 NULL。
 */
VOXA_API voxa_pipeline_t* voxa_pipeline_create(voxa_context_t* context,
                                               voxa_pipeline_type_t type);
/**
 * @brief 获取指定 pipeline 类型的默认拓扑。
 *
 * @param[in] type pipeline 类型。
 * @param[in] pipeline 输出拓扑配置。
 * @return 0 成功，非 0 失败。
 */
VOXA_API int voxa_get_default_pipeline(voxa_pipeline_type_t type,
                                       voxa_pipeline_config_t* pipeline);
/**
 * @brief 设置 pipeline 拓扑、模块顺序和 with_vad（须在 init 前调用）。
 *
 * @param[in] pipeline 目标 pipeline。
 * @param[in] config 输入拓扑配置。
 * @return 0 成功，非 0 失败。
 */
VOXA_API int voxa_pipeline_set_config(voxa_pipeline_t* pipeline,
                                      const voxa_pipeline_config_t* config);
/**
 * @brief 读取 pipeline 当前拓扑配置。
 *
 * @param[in] pipeline 目标 pipeline。
 * @param[in] config 输出拓扑配置。
 * @return 0 成功，非 0 失败。
 */
VOXA_API int voxa_pipeline_get_config(const voxa_pipeline_t* pipeline,
                                      voxa_pipeline_config_t* config);
/**
 * @brief 检查 pipeline 拓扑配置是否合法。
 *
 * @param[in] pipeline 待检查配置。
 * @return 0 合法，非 0 非法。
 */
VOXA_API int voxa_validate_pipeline(const voxa_pipeline_config_t* pipeline);

/**
 * @brief 按当前 config 创建模块实例、分配运行资源并初始化状态。
 *
 * @param[in] pipeline 目标 pipeline。
 * @return 0 成功，非 0 失败。
 */
VOXA_API int voxa_pipeline_init(voxa_pipeline_t* pipeline);
/**
 * @brief 设置模块参数或 enable 开关（须在 init 后调用）。
 *
 * @param[in] pipeline 目标 pipeline。
 * @param[in] module 模块 ID。
 * @param[in] param 参数结构体。
 * @param[in] param_size 参数结构体大小。
 * @return 0 成功，非 0 失败；参数 mode 非 0 时返回 VOXA_ERR_UNSUPPORTED。
 */
VOXA_API int voxa_pipeline_set_module_param(voxa_pipeline_t* pipeline,
                                            voxa_module_id_t module,
                                            const void* param,
                                            size_t param_size);
/**
 * @brief 读取模块当前参数。
 *
 * @param[in] pipeline 目标 pipeline。
 * @param[in] module 模块 ID。
 * @param[in] param 输出参数结构体。
 * @param[in] param_size 参数结构体大小。
 * @return 0 成功，非 0 失败。
 */
VOXA_API int voxa_pipeline_get_module_param(const voxa_pipeline_t* pipeline,
                                            voxa_module_id_t module,
                                            void* param,
                                            size_t param_size);
/**
 * @brief 处理一帧 duplex 音频。
 *
 * @param[in] pipeline 目标 pipeline。
 * @param[in] capture 近端输入。
 * @param[in] render 远端参考。
 * @param[in] output 主输出，可为 NULL（见下方组合表）。
 * @param[in] output_for_vi 可选辅助输出，可为 NULL。辅助分支从 AEC 线性回声
 *            消除结果起，依次做 HDR 数字增益、ANR、AGC 后输出；主 duplex 链路
 *            不受影响，该分支的模块实例在 voxa_pipeline_init() 时一并申请。
 *            两个输出帧支持以下四种组合：
 *              1. output 有效、output_for_vi = NULL
 *                 —— 只走正常 duplex 链路；
 *              2. output 有效、output_for_vi 有效且 data 与 output 不同
 *                 —— 正常 duplex 链路 + 辅助分支同时产出；
 *                 （output_for_vi 与 output 同缓冲时按第 1 种处理）
 *              3. output = NULL、output_for_vi 有效
 *                 —— 只产出辅助分支结果；duplex 链路仍会运行（分支以本帧的
 *                 AEC 线性结果为输入），但其结果被丢弃，不写回调用者缓冲区。
 *                 当前仅支持 16 kHz 输入；
 *              4. output = NULL、output_for_vi = NULL
 *                 —— 无输出目标，返回 VOXA_ERR_INVALID_ARG。
 * @param[in] ext_delay_ms 外部延时（ms），非 external 模式传 0。
 * @return 0 成功，非 0 失败。
 */
VOXA_API int voxa_duplex_pipeline_process(voxa_pipeline_t* pipeline,
                                          const voxa_frame_t* capture,
                                          const voxa_frame_t* render,
                                          voxa_frame_t* output,
                                          voxa_frame_t* output_for_vi,
                                          int ext_delay_ms);
/**
 * @brief 处理一帧 record 音频。
 *
 * @param[in] pipeline 目标 pipeline。
 * @param[in] input 采集输入。
 * @param[in] output 处理输出。
 * @return 0 成功，非 0 失败。
 */
VOXA_API int voxa_record_pipeline_process(voxa_pipeline_t* pipeline,
                                          const voxa_frame_t* input,
                                          voxa_frame_t* output);
/**
 * @brief 处理一帧 playback 音频。
 *
 * @param[in] pipeline 目标 pipeline。
 * @param[in] input 播放输入。
 * @param[in] output 处理输出。
 * @return 0 成功，非 0 失败。
 */
VOXA_API int voxa_playback_pipeline_process(voxa_pipeline_t* pipeline,
                                            const voxa_frame_t* input,
                                            voxa_frame_t* output);
/**
 * @brief 读取 pipeline 运行指标。
 *
 * @param[in] pipeline 目标 pipeline。
 * @param[in] metrics 输出指标结构体。
 * @return 0 成功，非 0 失败。
 */
VOXA_API int voxa_pipeline_get_metrics(const voxa_pipeline_t* pipeline,
                                       voxa_metrics_t* metrics);

/**
 * @brief 回填调用方实际应用的硬件模拟增益等级。
 *
 * @param[in] pipeline 目标 pipeline。
 * @param[in] applied_level 硬件实际等级。
 * @return 0 成功，非 0 失败。
 */
VOXA_API int voxa_ai_pipeline_hdr_set_applied_level(voxa_pipeline_t* pipeline,
                                                    int applied_level);
/**
 * @brief 读取 HDR 模拟增益建议。
 *
 * @param[in] pipeline 目标 pipeline。
 * @param[in] result 输出结果结构体。
 * @return 0 成功，非 0 失败。
 */
VOXA_API int voxa_ai_pipeline_hdr_get_result(const voxa_pipeline_t* pipeline,
                                             voxa_hdr_result_t* result);

/**
 * @brief 读取 VAD 结果。
 *
 * @param[in] pipeline 目标 pipeline。
 * @param[in] result 输出结果结构体。
 * @return 0 成功，非 0 失败。
 */
VOXA_API int voxa_pipeline_vad_get_result(const voxa_pipeline_t* pipeline,
                                          voxa_vad_result_t* result);

/**
 * @brief 释放 pipeline 内部运行资源，保留对象和参数。
 *
 * @param[in] pipeline 目标 pipeline。
 * @return 0 成功，非 0 失败。
 */
VOXA_API int voxa_pipeline_deinit(voxa_pipeline_t* pipeline);
/**
 * @brief 销毁 pipeline 对象。
 *
 * @param[in] pipeline 目标 pipeline。
 * @return 无返回值。
 */
VOXA_API void voxa_pipeline_destroy(voxa_pipeline_t* pipeline);

#ifdef __cplusplus
}  // extern "C"
#endif

#endif  // __VOXA_INCLUDE_VOXA_PIPELINE_H__
