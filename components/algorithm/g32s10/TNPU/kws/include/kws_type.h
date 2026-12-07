/*
 *         (C) COPYRIGHT Ingenic Limited
 *              ALL RIGHT RESERVED
 *
 * File        : kws_type.h
 * Create Time : 2026-11-06 14:30:00 (CST)
 * Description : 本文件定义 KWS 引擎公开类型：句柄、音频格式、识别参数、VAD 输出、
 * 识别结果、命中回调及创建配置。接口声明见 kws.h。
 */

/**
 * @file kws_type.h
 * @brief KWS API 的公共类型定义。
 */

#ifndef __KIRA_ENGINE_INCLUDE_KWS_TYPE_H__
#define __KIRA_ENGINE_INCLUDE_KWS_TYPE_H__

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#if defined(__GNUC__) && __GNUC__ >= 4
#define KWS_API __attribute__((visibility("default")))
#else
#define KWS_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief KWS 引擎句柄的不透明类型。
 *
 * 由 kws_create() 创建，由 kws_destroy() 释放；单线程使用，不可重入。
 */
typedef struct kws_handle kws_handle_t;

/**
 * @brief 输入音频格式，当前仅支持 16000 Hz / 16 bit / 单声道 / 640 采样点。
 *
 * 取值不符时 kws_create() 返回 NULL，不做静默替换。
 */
typedef struct KWS_API {
    uint32_t sample_rate_hz; /**< 采样率，必须为 16000。 */
    uint8_t  bit_depth;      /**< 位深，必须为 16。 */
    uint8_t  channels;       /**< 声道数，必须为 1。 */
    uint16_t frame_samples;  /**< 每帧采样数，必须为 640；kws_process 每次传入的采样点数须等于此值。 */
} kws_audio_format_t;

/**
 * @brief 引擎工作内存信息。
 *
 * 地址和大小由应用提供，并须在 kws_init() 到 kws_deinit() 期间保持有效。
 * size 应不小于 kws_get_memory_size() 返回的工作区需求。
 */
typedef struct KWS_API {
    void *addr;  /**< 工作内存起始地址；调用方需保证至少 64 字节对齐。 */
    size_t size; /**< 工作内存大小，单位为字节。 */
} kws_meminfo_t;

/**
 * @brief 识别参数：关键词检测与 VAD。
 *
 * kws_init() 和 kws_set_param() 均按值整体拷贝本结构体，调用方无需保留入参。
 */
typedef struct KWS_API {
    float kws_threshold;         /**< 关键词命中门限，取值 [0, 1]，需按模型与关键词标定。 */
    float vad_threshold;         /**< VAD 判决门限，取值 (0, 1]；vad_assit_enable 为 false 时不生效。 */
    float low_snr_threshold;     /**< 预留：低信噪比门限，单位 dB；当前版本不参与判决。 */
    float high_snr_threshold;    /**< 预留：高信噪比门限，单位 dB；当前版本不参与判决。 */
} kws_param_t;

/**
 * @brief VAD 输出。
 */
typedef struct KWS_API {
    float speech_prob; /**< 本帧为语音的概率，取值 [0, 1]；小于 0 表示本次未计算 VAD。 */
    float snr_est_db;  /**< 预留：当前帧信噪比估计，单位 dB；当前版本不参与判决。 */
} kws_vad_info_t;

/**
 * @brief 送入 kws_process() 的输入帧及其可选 VAD 信息。
 */
typedef struct KWS_API {
    int16_t *frame;           /**< 640 点 16 bit 单声道 PCM；不得为 NULL，缓冲区长度由调用方保证。 */
    kws_vad_info_t *vad_info; /**< 可选 VAD 信息；可为 NULL。VAD 辅助关闭时库不访问本字段。 */
} kws_frame_t;

/**
 * @brief 一次命中的识别结果，仅作为 kws_keyword_hit_callback_t 的参数出现。
 *
 * 回调只在命中时触发，因此结构体内各字段恒为有效命中值。
 */
typedef struct KWS_API {
    float score;                          /**< 命中分数。 */
    char keyword[128];                    /**< 命中关键词文本（UTF-8，NUL 结尾，最长 127 字节）。 */
} kws_result_t;

/**
 * @brief 命中回调，在 kws_process() 内同步调用。
 *
 * 在调用 kws_process() 的线程上下文同步执行；result 在回调返回后失效；
 * 回调内不得再调用本句柄接口。
 * 当前实现单次 kws_process() 最多触发一次回调；若同一输入帧内出现多个
 * 分析窗命中，仅上报最后一次命中的 score 和 keyword。
 *
 * user_data 原样来自 kws_config_t::hit_callback_user_data，由调用方自行管理生命周期。
 * 当前仅支持单实例、单线程，不可重入。
 *
 * @param[in] user_data 创建时传入的 kws_config_t::hit_callback_user_data；可为 NULL。
 * @param[in] result 本次命中结果。
 */
typedef void (*kws_keyword_hit_callback_t)(void *user_data, const kws_result_t *result);

/**
 * @brief 关键词配置块。
 *
 * data 指向以 NUL 结尾的 UTF-8 文本，关键词之间使用换行符分隔。
 * 当前版本最多解析 32 个关键词，整个配置块长度必须小于 4096 字节。
 */
typedef struct KWS_API {
    char *data;  /**< 换行分隔的关键词文本；不得为 NULL，且必须以 NUL 结尾。 */
    size_t count; /**< 声明关键词数量；为 0 时按实际解析数量处理，非 0 时必须与解析结果一致。 */
} kws_keyword_t;

/**
 * @brief 引擎创建配置。
 *
 * model_path、token_path 字符串和 keyword.data 会在 kws_create() 内拷贝，
 * 调用方可在 kws_create() 返回后释放或复用原缓冲区；MGK 文件内容在
 * kws_init() 中读入工作区。
 */
typedef struct KWS_API {
    const char *model_path;          /**< 模型文件路径（*.mgk）；创建时探测大小，初始化时读入工作区。不得为 NULL。 */
    const char *token_path;          /**< 关键词 token 表路径（文本文件，如 tokens.txt）；不得为 NULL。 */
    kws_keyword_t keyword;           /**< 关键词配置块。 */
    kws_audio_format_t audio_format; /**< 输入音频格式。 */
    kws_keyword_hit_callback_t keyword_hit; /**< 命中回调；可为 NULL，此时只识别不通知。 */
    void *hit_callback_user_data;       /**< 命中回调透传的用户上下文，可为 NULL。 */
    bool vad_assit_enable;                  /**< true 时启用外部 VAD 辅助并分配预滚环；false 时逐帧解码。 */
} kws_config_t;

#ifdef __cplusplus
}
#endif

#endif /* __KIRA_ENGINE_INCLUDE_KWS_TYPE_H__ */
