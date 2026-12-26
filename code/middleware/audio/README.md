# Audio Middleware

[English](README.en.md) | 中文
音频中间件按职责拆分。外部应用的基础接口位于 `audio/audio.h`；需要直接消费 DMA
ring 的算法可额外包含 `audio/audio_ext.h`：

| 目录 | 职责 |
| --- | --- |
| `include/` | 公共 Audio Core API 及 adapter、transport 的类型声明 |
| `core/` | Audio Core 初始化、注册表、stream 生命周期和 read/write 接口 |
| `audio_adapter/` | controller 与 codec 的协同、AIC adapter |
| `audio_stream/` | 固定 period stream、AIC DMA transport、PDMA backend |
| `example/` | 可独立构建的最小 Audio Core 应用 |

`example/` 与 `code/middleware/spi/example/` 一样是中间件旁的 API 使用示例；
`test/g32s10/audio*` 则用于生命周期、异常路径和 DMA 压力验证，二者不应混用。

Audio Core 的增益接口区分模拟/数字域，并以 capability 描述可用单位。应用先通过
`audio_stream_gain_capability_get()` 查询能力，再调用
`audio_stream_gain_set()`：`IM_AUDIO_GAIN_UNIT_RAW` 使用 endpoint 的原始寄存器码值，
可在未完成 dB 标定时使用；`IM_AUDIO_GAIN_UNIT_CENTI_DB` 仅在 device 报告
`db_supported` 后可用。RAW 码值不是 dB 或音量百分比，应用应保存并使用对应
endpoint 的配置说明。一个 RAW 码可以包含方向、增益等多个硬件字段。

当前 ES8311 仅声明 RAW gain；ICODEC capture 同时声明 RAW 和已由 HAL
定义的 centi-dB gain。ICODEC 数字增益的 RAW code `0` 是静音，因而不属于
其连续 dB 范围。
