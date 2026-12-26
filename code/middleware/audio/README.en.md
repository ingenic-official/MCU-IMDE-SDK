# Audio Middleware

English | [中文](README.md)
The audio middleware is split by responsibility. The base interface for external applications is in `audio/audio.h`; algorithms that need to consume the DMA ring directly may also include `audio/audio_ext.h`:

| Directory | Responsibility |
| --- | --- |
| `include/` | Public Audio Core API and type declarations for adapters and transports |
| `core/` | Audio Core initialization, registry, stream lifecycle, and read/write interfaces |
| `audio_adapter/` | Controller/codec coordination and the AIC adapter |
| `audio_stream/` | Fixed-period streams, AIC DMA transport, and PDMA backend |
| `example/` | Minimal independently buildable Audio Core application |

`example/` is an API usage example next to the middleware, like `code/middleware/spi/example/`. `test/g32s10/audio*` is for lifecycle, error-path, and DMA stress verification; the two should not be confused.

The Audio Core gain interface distinguishes analog and digital domains and describes available units through capabilities. Applications first query capabilities with `audio_stream_gain_capability_get()` and then call `audio_stream_gain_set()`: `IM_AUDIO_GAIN_UNIT_RAW` uses the endpoint's raw register code and can be used before dB calibration is complete; `IM_AUDIO_GAIN_UNIT_CENTI_DB` is available only after the device reports `db_supported`. RAW codes are not dB values or volume percentages; applications should retain and use the corresponding endpoint configuration documentation. A RAW code can contain multiple hardware fields such as direction and gain.

The current ES8311 declares RAW gain only; ICODEC capture declares both RAW and the HAL-defined centi-dB gain. ICODEC digital gain RAW code `0` is mute, so it is not part of its continuous dB range.
