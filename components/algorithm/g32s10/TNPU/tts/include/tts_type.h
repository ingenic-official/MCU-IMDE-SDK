/*
 *         (C) COPYRIGHT Ingenic Limited
 *              ALL RIGHT RESERVED
 *
 * File        : tts_type.h
 * Create Time : 2026-08-05 16:35:27 (CST)
 * Description : 本文件定义音频格式、初始化配置、内存信息、音频帧、合成参数及
 * 引擎状态等类型。
 *
 */

/**
 * @file tts_type.h
 * @brief TTS API 的公共类型定义。
 */

#ifndef __KIRA_ENGINE_INCLUDE_TTS_TYPE_H__
#define __KIRA_ENGINE_INCLUDE_TTS_TYPE_H__
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>


#if defined(__GNUC__) && __GNUC__ >= 4
#define TTS_API __attribute__((visibility("default")))
#else
#define TTS_API
#endif

#ifdef __cplusplus
extern "C" {
#endif
/**
 * @brief TTS 引擎句柄的不透明类型。
 *
 * 句柄由 tts_handle_create() 创建，并由 tts_handle_destory() 释放。
 */
typedef struct tts_handle tts_handle_t;

/**
 * @brief 音频输出格式。
 */
typedef struct TTS_API {
    uint32_t sample_rate_hz;  /**< 采样率，当前必须为 16000 Hz。 */
    uint8_t  bit_depth;       /**< 位深，当前必须为 16 bit。 */
    uint8_t  channels;        /**< 声道数，当前必须为 1。 */
    uint16_t frame_samples;   /**< 每帧包含的采样数，当前必须为 512。 */
} tts_audio_format_t;

/**
 * @brief 引擎工作内存信息。
 */
typedef struct TTS_API {
    void *addr;  /**< 工作内存起始地址。 */
    size_t size; /**< 工作内存大小，单位为字节。 */
} tts_meminfo_t;

/**
 * @brief 一帧 PCM 音频数据。
 */
typedef struct TTS_API {
    int8_t *data;       /**< PCM 采样数据。 */
    size_t size;        /**< PCM 数据大小，单位为字节。 */
    uint32_t seq;       /**< 帧序号，从 0 开始递增。 */
    uint32_t timestamp_ms; /**< 相对当前句首的时间戳，单位为毫秒。 */
    volatile bool is_busy; /**< true 表示业务仍占用；false 表示可复用。 */
    bool is_last;       /**< 是否为当前句的最后一帧。 */
} tts_audio_frame_t;

/**
 * @brief 音频帧输出回调。
 *
 * 引擎在 tts_init() 创建、tts_deinit() 销毁的内部消费者线程中按 FIFO 顺序
 * 调用此回调。客户消费完当前帧后必须在返回前置 frame->is_busy = false；
 * 否则 SDK 约每 32 ms 重试同一帧，不越过该帧。
 *
 * @note 回调内禁止调用 tts_process()、tts_deinit()、tts_handle_destory()
 *       及 tts_set_param()/tts_get_param()，否则死锁。
 * @note frame 指针在回调返回后失效，不得保存留待异步使用。
 *
 * @param[in] user_data 创建配置中的 audio_format_out_user_data，原样传回，
 *                      可为 NULL；SDK 不复制、不释放，其内存须在回调执行
 *                      期间保持有效。
 * @param[in,out] frame 输出的音频帧；客户只应读取内容并复位 is_busy。
 */
typedef void (*tts_audio_frame_out_t)(void *user_data,
                                      tts_audio_frame_t *frame);

/**
 * @brief TTS 引擎创建配置。
 */
typedef struct TTS_API {
    const char *model_path;                 /**< 模型文件路径，字符串须存活至 handle destroy。 */
    const char *res_path;                   /**< 资源文件路径，字符串须存活至 handle destroy。 */
    tts_audio_format_t audio_format;        /**< 音频输出格式。 */
    tts_audio_frame_out_t audio_format_out; /**< 音频帧输出回调。 */
    int8_t cache_frame_count;               /**< 输出缓存的帧数，必须为 1..16。 */
    void *audio_format_out_user_data;       /**< 传给回调的客户上下文，可为 NULL。 */
} tts_config_t;

/**
 * @brief 语音合成参数。
 */
typedef struct TTS_API {
    float speed;       /**< 语速。 */
    float pitch;       /**< 音调。 */
    float volume_dbfs; /**< 音量，单位为 dBFS。 */
    uint16_t voice_id; /**< 音色编号。 */
} tts_params_t;

/**
 * @brief TTS 引擎运行状态。
 */
typedef enum TTS_API {
    TTS_STATE_IDLE         = 0, /**< 空闲，可开始新会话。 */
    TTS_STATE_SYNTHESIZING = 1, /**< 合成进行中。 */
    TTS_STATE_PAUSED       = 2, /**< 已暂停。 */
    TTS_STATE_CANCELLING   = 3, /**< 正在取消合成。 */
    TTS_STATE_ERROR        = 4  /**< 错误状态。 */
} tts_state_t;

#ifdef __cplusplus
}
#endif

#endif /* __KIRA_ENGINE_INCLUDE_TTS_TYPE_H__ */
