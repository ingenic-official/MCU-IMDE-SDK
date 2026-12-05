/*
 *         (C) COPYRIGHT Ingenic Limited
 *              ALL RIGHT RESERVED
 *
 * File        : tts.h
 * Create Time : 2026-08-05 16:34:36 (CST)
 * Description :  本文件声明引擎句柄的生命周期管理、文本合成、
 * 参数控制和状态查询接口，类型定义见 tts_type.h。
 */

/**
 * @file tts.h
 * @brief TTS 引擎公共 API。
 */

#ifndef __KIRA_ENGINE_INCLUDE_TTS_H__
#define __KIRA_ENGINE_INCLUDE_TTS_H__

#include "tts_type.h"
#include "version.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 创建 TTS 引擎句柄。
 *
 * @param[in] config 引擎创建配置，必填。
 * @return 成功时返回新句柄，失败时返回 NULL。
 */
TTS_API tts_handle_t *tts_handle_create(const tts_config_t *config);

/**
 * @brief 销毁 TTS 引擎句柄并释放其资源。
 *
 * @note 正在合成时拒绝销毁，句柄不会被释放。
 * @param[in] handle 待销毁的引擎句柄。
 */
TTS_API void tts_handle_destory(tts_handle_t *handle);

/**
 * @brief 查询引擎所需的工作内存大小。
 *
 * @note 不含 tts_handle、内部线程栈及 Uranus 自身运行开销。
 * @param[in] handle TTS 引擎句柄。
 * @param[out] mem_size 用于接收所需内存大小，单位为字节。
 * @return 0 表示正常返回，非 0 表示调用异常。
 */
TTS_API int tts_get_memory_size(const tts_handle_t *handle, size_t *mem_size);

/**
 * @brief 使用指定工作内存初始化 TTS 引擎。
 *
 * @param[in,out] handle 待初始化的引擎句柄。
 * @param[in] mem_info 工作内存地址及大小。
 * @param[in] param 初始合成参数。
 * @return 0 表示正常返回，非 0 表示调用异常。
 */
TTS_API int tts_init(tts_handle_t *handle, const tts_meminfo_t *mem_info,
                     const tts_params_t *param);

/**
 * @brief 反初始化 TTS 引擎。
 *
 * @note 正在合成时返回非 0。
 * @param[in,out] handle 已初始化的引擎句柄。
 * @return 0 表示正常返回，非 0 表示调用异常。
 */
TTS_API int tts_deinit(tts_handle_t *handle);

/**
 * @brief 提交 UTF-8 文本进行语音合成。
 *
 * 合成期间产生的音频帧通过 tts_config_t::audio_format_out 回调输出。
 *
 * @note 正常返回前会等待所有已交付帧被消费，回调持续保持 is_busy 时本接口阻塞；
 *       等待期间可从其他线程调用 tts_cancel()。
 * @param[in,out] handle 已初始化的引擎句柄。
 * @param[in] txt_utf8 UTF-8 编码的待合成文本。
 * @param[in] txt_utf8_bytes 文本字节数，不包含结尾的 '\0'。
 * @return 0 表示正常返回，非 0 表示调用异常。
 */
TTS_API int tts_process(tts_handle_t *handle, const char *txt_utf8,
                        size_t txt_utf8_bytes);

/**
 * @brief 获取当前语音合成参数。
 *
 * @note 可与 tts_process()/tts_set_param() 并发调用。
 * @param[in] handle TTS 引擎句柄。
 * @param[out] param 用于接收当前参数的结构体。
 * @return 0 表示正常返回，非 0 表示调用异常。
 */
TTS_API int tts_get_param(tts_handle_t *handle, tts_params_t *param);

/**
 * @brief 设置语音合成参数。
 *
 * @note 可与 tts_process() 并发调用，正在合成时阻塞至本次合成结束后生效；
 *       回调内禁止调用本接口。
 * @param[in,out] handle TTS 引擎句柄。
 * @param[in] param 待设置的参数。
 * @return 0 表示正常返回，非 0 表示调用异常。
 */
TTS_API int tts_set_param(tts_handle_t *handle, tts_params_t *param);

/**
 * @brief 取消当前正在进行的语音合成。
 *
 * @note 可从 callback 外的其他线程调用，等待中的 tts_process() 会尽快返回；
 *       内部 callback 线程不退出，句柄可继续用于下一次合成。
 * @param[in,out] handle TTS 引擎句柄。
 * @return 0 表示正常返回，非 0 表示调用异常。
 */
TTS_API int tts_cancel(tts_handle_t *handle);

/**
 * @brief 查询 TTS 引擎当前状态。
 *
 * @param[in] handle TTS 引擎句柄。
 * @return 当前引擎状态。
 */
TTS_API tts_state_t tts_get_state(const tts_handle_t *handle);

#ifdef __cplusplus
}
#endif

#endif /* __KIRA_ENGINE_INCLUDE_TTS_H__ */
