#ifndef __VOXA_INCLUDE_VOXA_CONFIG_H__
#define __VOXA_INCLUDE_VOXA_CONFIG_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#if defined(__GNUC__) && __GNUC__ >= 4
#define VOXA_API __attribute__((visibility("default")))
#else
#define VOXA_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define VOXA_PIPELINE_MAX_MODULES 16

typedef struct voxa_context voxa_context_t;
typedef struct voxa_pipeline voxa_pipeline_t;

typedef enum VOXA_API {
  VOXA_OK = 0,                    /**< 调用成功 */
  VOXA_ERR_INVALID_ARG = -1,      /**< 无效参数 */
  VOXA_ERR_NO_MEMORY = -2,        /**< 内存申请失败 */
  VOXA_ERR_BAD_STATE = -3,        /**< 调用时序或对象状态错误 */
  VOXA_ERR_UNSUPPORTED = -4,      /**< 当前配置不支持 */
  VOXA_ERR_PIPELINE_INVALID = -5, /**< pipeline 拓扑或模块关系非法 */
  VOXA_ERR_MODULE_INIT_FAIL = -6, /**< 模块初始化或重配置失败 */
  VOXA_ERR_MODULE_RUN_FAIL = -7   /**< 模块处理失败 */
} voxa_status_t;

typedef enum VOXA_API {
  VOXA_PIPELINE_DUPLEX = 1,  /**< 全双工（通话/会议/语音交互） */
  VOXA_PIPELINE_RECORD = 2,  /**< 录音/语音采集 */
  VOXA_PIPELINE_PLAYBACK = 3 /**< 播放侧处理 */
} voxa_pipeline_type_t;

typedef enum VOXA_API {
  VOXA_MODULE_HPF = 1,         /**< 高通滤波 */
  VOXA_MODULE_HDR = 2,         /**< 高动态范围 */
  VOXA_MODULE_FPN = 3,         /**< 固定模式噪声 */
  VOXA_MODULE_AEC = 4,         /**< 回声消除 */
  VOXA_MODULE_ANR = 5,         /**< 自适应降噪 */
  VOXA_MODULE_AGC = 6,         /**< 自动增益控制 */
  VOXA_MODULE_PNR = 7,         /**< 后置噪声抑制 */
  VOXA_MODULE_VAD = 8,         /**< 语音活动检测 */
  VOXA_MODULE_DRC = 9,         /**< 动态范围控制 */
  VOXA_MODULE_EQ = 10,         /**< 均衡器 */
  VOXA_MODULE_HS = 11,         /**< 啸叫抑制 */
  VOXA_MODULE_USER_BASE = 1000 /**< 用户自定义模块起始 ID */
} voxa_module_id_t;

typedef enum VOXA_API {
  VOXA_VAD_SENSITIVITY_VERY_LOW = 0, /**< 最低灵敏度 */
  VOXA_VAD_SENSITIVITY_LOW = 1,      /**< 低灵敏度 */
  VOXA_VAD_SENSITIVITY_MODERATE = 2, /**< 中等灵敏度 */
  VOXA_VAD_SENSITIVITY_HIGH = 3      /**< 高灵敏度 */
} voxa_vad_sensitivity_t;

typedef enum VOXA_API {
  VOXA_AEC_DELAY_MODE_AUTO = 0,    /**< 自动估计延时 */
  VOXA_AEC_DELAY_MODE_FIXED = 1,   /**< 固定延时，不自动估计 */
  VOXA_AEC_DELAY_MODE_EXTERNAL = 2 /**< 外部传入延时，不自动估计 */
} voxa_aec_delay_mode_t;

typedef enum VOXA_API {
  VOXA_EQ_TYPE_LINEAR = 0, /**< 线性频率分布 */
  VOXA_EQ_TYPE_MEL_HTK = 1 /**< Mel 频率分布 */
} voxa_eq_type_t;

/** @brief 全局音频格式配置 */
typedef struct VOXA_API {
  int sample_rate_hz; /**< 采样率，支持 8000 或 16000 Hz */
  size_t frame_size;  /**< 每帧每通道采样数，8kHz 为 80，16kHz 为 160 */
  int num_channels;   /**< 通道数，当前仅支持 1 */
} voxa_config_t;

/** @brief pipeline 拓扑配置 */
typedef struct VOXA_API {
  voxa_pipeline_type_t type;                           /**< pipeline 类型 */
  bool with_vad;                                       /**< 是否启用 VAD 结果 */
  uint32_t num_modules;                                /**< 主链路模块数量 */
  voxa_module_id_t modules[VOXA_PIPELINE_MAX_MODULES]; /**< 主链路模块顺序数组 */
} voxa_pipeline_config_t;

/** @brief HPF 高通滤波参数 */
typedef struct VOXA_API {
  int enable;    /**< 是否启用（1 启用，0 旁路） */
  int cutoff_hz; /**< 高通截止频率（80/100/120/150/400） */
  int mode;     /**< mode：当前仅支持 0 */
  int reserved; /**< 保留字段：完整复制，不校验、不使用 */
} voxa_hpf_param_t;

/** @brief HDR 高动态范围参数 */
typedef struct VOXA_API {
  int enable;             /**< 是否启用（1 启用，0 旁路） */
  int min_level;          /**< 硬件增益等级最小值 */
  int max_level;          /**< 硬件增益等级最大值 */
  int start_level;        /**< 初始硬件增益等级 */
  int target_level_dbfs;  /**< 目标输入电平（dBFS） */
  int update_interval_ms; /**< 建议更新的最小间隔（ms） */
  int max_step_up;        /**< 单次最大上调步进 */
  int max_step_down;      /**< 单次最大下调步进 */
  int clipping_threshold; /**< 削顶判断阈值 */
  int mode;     /**< mode：当前仅支持 0 */
  int reserved; /**< 保留字段：完整复制，不校验、不使用 */
} voxa_hdr_param_t;

/** @brief AEC 回声消除参数 */
typedef struct VOXA_API {
  int enable;                              /**< 是否启用（1 启用，0 旁路） */
  voxa_aec_delay_mode_t delay_mode;        /**< 延时来源模式（auto/fixed/external） */
  int fixed_delay_ms;                      /**< fixed 模式固定 echo 对齐延时（ms，0..500） */
  int delay_headroom_ms;                   /**< 滤波器延时余量（ms） */
  int auto_initial_delay_ms;               /**< auto 模式初始延时提示（ms） */
  int stable_delay_estimation_interval_ms; /**< 延时稳定后的估计间隔（ms） */
  int warm_start_delay_enabled;            /**< 是否使用历史稳定延时作为提示 */
  int delay_search_min_ms;                 /**< auto 延时搜索下限（ms，0..100） */
  int delay_search_max_ms;                 /**< auto 延时搜索上限（ms，1..100） */
  int startup_echo_suppression_level;      /**< 启动阶段残余回声抑制强度（0..100） */
  int filter_length_blocks;                /**< 线性滤波器长度（AEC block 数，4..16） */
  int filter_convergence_speed;            /**< 滤波器收敛速度（0..100） */
  int echo_suppression_level;              /**< 常规残余回声抑制强度（0..100） */
  int double_talk_detection_sensitivity;   /**< 双讲检测敏感度（0..100） */
  int nearend_protection_level;            /**< 近端语音保护强度（0..100） */
  int nearend_hold_ms;                     /**< 近端保护保持时间（ms） */
  int band_suppression_level[4];           /**< 分频带残余抑制强度（4 个频带） */
  int mode;     /**< mode：0=常规模式，1=轻量模式 */
  int reserved; /**< 保留字段：完整复制，不校验、不使用 */
} voxa_aec_param_t;

/** @brief ANR 自适应降噪参数 */
typedef struct VOXA_API {
  int enable;                       /**< 是否启用（1 启用，0 旁路） */
  int max_suppression_db;           /**< 最大噪声抑制深度（dB） */
  int over_suppression_level;       /**< 过抑制强度（0..100） */
  int speech_protection_level;      /**< 语音保护强度（0..100） */
  int speech_trigger_threshold;     /**< 语音判定触发阈值（0..100） */
  int noise_trigger_threshold;      /**< 噪声判定触发阈值（0..100） */
  int noise_update_speed;           /**< 噪声估计更新速度（0..100） */
  int snr_smoothing;                /**< 信噪比平滑程度（0..100） */
  int speech_prob_smoothing;        /**< 语音概率平滑程度（0..100） */
  int low_freq_suppression_enabled; /**< 是否启用低频额外抑制 */
  int low_freq_suppression_db;      /**< 低频额外抑制量（dB） */
  int mode;     /**< mode：当前仅支持 0 */
  int reserved; /**< 保留字段：完整复制，不校验、不使用 */
} voxa_anr_param_t;

/** @brief FPN 固定模式噪声参数 */
typedef struct VOXA_API {
  int enable;                   /**< 是否启用（1 启用，0 旁路） */
  int policy_level;             /**< 处理策略等级 */
  int notch_enabled;            /**< 是否允许陷波处理 */
  float notch_min_freq_hz;      /**< 陷波生效的最低频率（Hz） */
  int notch_passes;             /**< 陷波处理次数 */
  int low_mid_preserve_enabled; /**< 是否保护低中频 */
  float low_mid_preserve_mix;   /**< 低中频保护混合比例（0.0..1.0） */
  char profile_bin_path[256];   /**< profile 文件路径 */
  int mode;     /**< mode：当前仅支持 0 */
  int reserved; /**< 保留字段：完整复制，不校验、不使用 */
} voxa_fpn_param_t;

/** @brief AGC 自动增益控制参数 */
typedef struct VOXA_API {
  int enable;              /**< 是否启用（1 启用，0 旁路） */
  int target_level_dbfs;   /**< 目标输入电平（dBFS） */
  int max_gain_db;         /**< 最大数字增益（dB） */
  int min_gain_db;         /**< 最小数字增益（dB） */
  int gain_up_speed;       /**< 增益上升速度（0..100） */
  int gain_down_speed;     /**< 增益下降速度（0..100） */
  int decay_ms;            /**< 增益释放/保持时间（ms） */
  int vad_control_enabled; /**< 是否使用 VAD 结果辅助控制 AGC */
  int vad_threshold;       /**< AGC 使用 VAD 时的语音概率阈值（0..100） */
  int noise_max_gain_db;   /**< 非语音状态最大允许增益（dB） */
  int mode;     /**< mode：当前仅支持 0 */
  int reserved; /**< 保留字段：完整复制，不校验、不使用 */
} voxa_agc_param_t;

/** @brief VAD 语音活动检测参数 */
typedef struct VOXA_API {
  int enable;                         /**< 是否启用（1 启用，0 旁路） */
  voxa_vad_sensitivity_t sensitivity; /**< 语音检测灵敏度 */
  int frame_size_ms;                  /**< VAD 统计帧长（10/20/30/40） */
  int mode;     /**< mode：当前仅支持 0 */
  int reserved; /**< 保留字段：完整复制，不校验、不使用 */
} voxa_vad_param_t;

/** @brief PNR 后置噪声抑制参数 */
typedef struct VOXA_API {
  int enable;                    /**< 是否启用（1 启用，0 旁路） */
  int suppression_level;         /**< 残留/周期性噪声抑制强度（0..100） */
  int vad_control_enabled;       /**< 是否使用 VAD 概率保护语音（1 启用，0 禁用） */
  int speech_protection_level;   /**< 语音保护强度（0..100） */
  int harmonic_protection_level; /**< 谐波保护强度（0..100，当前版本预留字段） */
  int artifact_smooth_level;     /**< 伪影平滑强度（0..100，当前版本预留字段） */
  int low_freq_protection_level; /**< 低频保护强度（0..100，当前版本预留字段） */
  int mode;     /**< mode：当前仅支持 0 */
  int reserved; /**< 保留字段：完整复制，不校验、不使用 */
} voxa_pnr_param_t;

/** @brief DRC 动态范围控制参数 */
typedef struct VOXA_API {
  int enable;         /**< 是否启用（1 启用，0 旁路） */
  int threshold_low;  /**< 压缩/处理区间下限（0..5000000） */
  int threshold_high; /**< 压缩/处理区间上限（必须大于下限） */
  float ratio;        /**< 压缩比例（0.0..1.0） */
  int mode;     /**< mode：当前仅支持 0 */
  int reserved; /**< 保留字段：完整复制，不校验、不使用 */
} voxa_drc_param_t;

/** @brief EQ 均衡器参数 */
typedef struct VOXA_API {
  int enable;          /**< 是否启用（1 启用，0 旁路） */
  voxa_eq_type_t type; /**< EQ 频点分布方式（linear/mel_htk） */
  int freq_low_hz;     /**< EQ 作用频率下限（Hz，0..sample_rate/2-1） */
  int freq_high_hz;    /**< EQ 作用频率上限（Hz，1..sample_rate/2） */
  int gain_count;      /**< 增益点数（2..16） */
  float gain_db[16];   /**< 各频点增益（dB） */
  int mode;     /**< mode：当前仅支持 0 */
  int reserved; /**< 保留字段：完整复制，不校验、不使用 */
} voxa_eq_param_t;

/** @brief HS 啸叫抑制参数 */
typedef struct VOXA_API {
  int enable;                  /**< 是否启用（1 启用，0 旁路） */
  float notch_q;               /**< 陷波 Q 值（必须大于 0） */
  float papr_threshold_db;     /**< 峰均比检测阈值（dB，非负） */
  float ptpr_threshold_db;     /**< 峰-总功率比检测阈值（dB，非负） */
  float pnpr_threshold_db;     /**< 峰-邻域功率比检测阈值（dB，非负） */
  int suppression_hold_frames; /**< 触发后保持抑制的帧数（至少 1） */
  int mode;     /**< mode：当前仅支持 0 */
  int reserved; /**< 保留字段：完整复制，不校验、不使用 */
} voxa_hs_param_t;

/** @brief 音频帧 */
typedef struct VOXA_API {
  int16_t* data;   /**< PCM 采样数据指针 */
  int16_t channel; /**< 通道数 */
} voxa_frame_t;

/** @brief VAD 检测结果 */
typedef struct VOXA_API {
  int valid;         /**< VAD 结果是否有效 */
  float probability; /**< 语音概率（0.0..1.0） */
} voxa_vad_result_t;

/** @brief HDR 建议结果 */
typedef struct VOXA_API {
  int suggested_level; /**< HDR 建议的硬件增益等级 */
} voxa_hdr_result_t;

/** @brief pipeline 运行指标 */
typedef struct VOXA_API {
  int aec_metrics_valid;   /**< AEC 四个参数是否有效 */
  float erl_db;            /**< 回声回损（dB） */
  float erle_db;           /**< 回声回损增强（dB） */
  int delay_ms;            /**< 当前 AEC 延时（ms） */
  int delay_stable;        /**< 延时是否稳定 */
  float input_level_dbfs;  /**< 输入帧 RMS 电平（dBFS） */
  float output_level_dbfs; /**< 输出帧 RMS 电平（dBFS） */
  int input_clipped;       /**< 输入是否接近满幅削顶 */
  int output_clipped;      /**< 输出是否接近满幅削顶 */
  int agc_gain_valid;      /**< AGC 增益是否有效 */
  float agc_gain_db;       /**< 当前数字 AGC 增益（dB） */
  uint32_t frame_count;    /**< 成功处理帧数 */
} voxa_metrics_t;

#ifdef __cplusplus
}  // extern "C"
#endif

#endif  // __VOXA_INCLUDE_VOXA_CONFIG_H__
