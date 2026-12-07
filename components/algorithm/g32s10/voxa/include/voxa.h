#ifndef __VOXA_INCLUDE_VOXA_H__
#define __VOXA_INCLUDE_VOXA_H__

#include "voxa_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 创建全局 context。
 * @param[in] config 音频格式配置，必须非空且 sample_rate/frame_size/num_channels 合法。
 * @return 成功返回 context 指针，失败返回 NULL。
 */
VOXA_API voxa_context_t* voxa_context_create(const voxa_config_t* config);
/**
 * @brief 读取 context 实际生效的音频格式配置。
 * @param[in] context 目标 context。
 * @param[out] config 输出配置结构体。
 * @return 0 成功，非 0 失败。
 */
VOXA_API int voxa_context_get_config(const voxa_context_t* context,
                                     voxa_config_t* config);
/**
 * @brief 销毁 context。调用前需先销毁依赖它的所有 pipeline。
 * @param[in] context 待销毁的 context。
 */
VOXA_API void voxa_context_destroy(voxa_context_t* context);

#ifdef __cplusplus
}  // extern "C"
#endif

#include "voxa_pipeline.h"

#endif  // __VOXA_INCLUDE_VOXA_H__
