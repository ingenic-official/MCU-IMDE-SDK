/*
 *         (C) COPYRIGHT Ingenic Limited
 *              ALL RIGHT RESERVED
 *
 * File        : kws.h
 * Create Time : 2026-11-06 14:30:00 (CST)
 * Description : 本文件声明 KWS 引擎句柄的生命周期管理、逐帧识别、参数控制与
 * 状态清除接口，类型定义见 kws_type.h。
 */

/**
 * @file kws.h
 * @brief KWS 引擎公共 API。
 */

#ifndef __KIRA_ENGINE_INCLUDE_KWS_H__
#define __KIRA_ENGINE_INCLUDE_KWS_H__

#include "kws_type.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 创建 KWS 引擎句柄并保存配置；创建时探测模型文件大小，模型与 token 表在 kws_init() 中加载。
 *
 * @param[in] config 引擎创建配置，不得为 NULL。
 * @return 成功时返回新句柄，失败时返回 NULL。
 */
KWS_API kws_handle_t *kws_create(const kws_config_t *config);

/**
 * @brief 销毁 KWS 引擎句柄并释放其资源。
 *
 * @param[in] handle 待销毁的句柄，可为 NULL。
 */
KWS_API void kws_destroy(kws_handle_t *handle);


/**
 * @brief 查询引擎所需的工作内存大小。
 *
 * 返回值包含初始化时读入工作区的 MGK 副本，不包含 UraNUS 内部
 * 张量、运行时缓冲、cache 或应用 PCM。
 *
 * @param[in] handle KWS 引擎句柄。
 * @param[out] mem_size 用于接收所需内存大小，单位为字节。
 * @return 0 表示正常返回，非 0 表示调用异常。
 */
KWS_API int kws_get_memory_size(const kws_handle_t *handle, size_t *mem_size);

/**
 * @brief 使用指定工作内存初始化 KWS 引擎，并将 MGK 读入工作区。
 *
 * @param[in,out] handle 待初始化的引擎句柄。
 * @param[in] mem_info 工作内存地址及大小。
 * @param[in] param 初始识别参数。
 * @return 0 表示正常返回，非 0 表示调用异常。
 */
KWS_API int kws_init(kws_handle_t *handle, const kws_meminfo_t *mem_info,
                     const kws_param_t *param);

/**
 * @brief 反初始化 KWS 引擎。
 *
 * @param[in,out] handle 已初始化的引擎句柄。
 * @return 0 表示正常返回，非 0 表示调用异常。
 */
KWS_API int kws_deinit(kws_handle_t *handle);

/**
 * @brief 送入一帧 PCM 并识别。
 *
 * @param[in,out] handle 已创建的句柄。
 * @param[in] frame 输入 PCM，16 bit 单声道小端；采样点数须等于
 *                 kws_config_t::audio_format.frame_samples（当前固定 640）。
 * @return 0 表示正常返回，非 0 表示调用异常。
 * @note 关键词命中只经 kws_config_t::keyword_hit 输出，不在本接口返回。
 */
KWS_API int kws_process(kws_handle_t *handle, const kws_frame_t *frame);

/**
 * @brief 设置识别参数（全量覆盖）。
 *
 * @param[in,out] handle 已创建的句柄。
 * @param[in] param 待设置的参数，不得为 NULL。
 * @return 0 表示正常返回，非 0 表示调用异常。
 */
KWS_API int kws_set_param(kws_handle_t *handle, const kws_param_t *param);

/**
 * @brief 获取当前识别参数。
 *
 * @param[in] handle 已创建的句柄。
 * @param[out] param 用于接收当前参数，不得为 NULL。
 * @return 0 表示正常返回，非 0 表示调用异常。
 * @note param 为值拷贝，调用方无需释放。
 */
KWS_API int kws_get_param(const kws_handle_t *handle, kws_param_t *param);


/**
 * @brief 清除命中状态：清已激活的关键词与待判定假设，不清参数与模型。
 *
 * @param[in,out] handle 已创建的句柄。
 * @return 0 表示正常返回，非 0 表示调用异常。
 * @note
 */
KWS_API int kws_status_clean(kws_handle_t *handle);

#ifdef __cplusplus
}
#endif

#endif /* __KIRA_ENGINE_INCLUDE_KWS_H__ */
