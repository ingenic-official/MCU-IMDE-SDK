/**
 * @file board_audio.h
 * @brief G32S107 EVB board audio resource registration.
 *
 * Fixed device table order:
 *   - "pwma-playback": PWMA playback (no codec / DAI)
 *   - "icodec-playback": AIC TX, the TFIFO LOOP reference (no codec)
 *   - "icodec-capture": AIC RX + internal codec capture
 *   - "aic-loop": AIC TFIFO LOOP readback, borrows "icodec-playback"
 *
 * In this AIC configuration the TX owns the shared 4-wire clock
 * (playback clock master) and the internal ICOD capture follows it
 * (capture clock slave). ICOD is capture-only: its DAC is never configured,
 * so the AIC TX cannot take its clock from the internal codec.
 */
#ifndef BOARD_G32S107_EVB_AUDIO_H
#define BOARD_G32S107_EVB_AUDIO_H

#include "im_audio_device.h"
#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Register the board PWMA playback and internal codec capture resources.
 * @return IM_OK on success; otherwise the first registration error.
 * @note Idempotent. Called automatically by audio_init().
 * @note PC07 (SPK_EN) drives the CS8302M SD pin through R202. The analog
 *       microphone is biased from the SoC MICBIAS pin (R198 to R199), not from
 *       SPK_EN, so capture does not need it asserted and the codec enables
 *       MICBIAS when a capture stream starts. The amplifier is only
 *       enabled while a PWMA playback stream runs: the PWMA adapter drives
 *       SPK_EN low on init/stop and high on start through its
 *       speaker_enable_set callback. The amplifier's VCC5V supply comes from
 *       the board-level U8 boost, which board_pinmux_init() enables
 *       unconditionally; this registration therefore assumes
 *       CONFIG_BSP_PINMUX is active (the board Kconfig selects it whenever
 *       audio support is built).
 * @note Call from task context. The call is not safe for concurrent use.
 */
error_code_t board_audio_register(void);

/**
 * @brief Get the static board audio device table.
 * @return Pointer to the board-owned table; never NULL once the board support
 *         code is linked.
 * @note The table and its entries are static; callers must not modify them.
 */
const board_audio_config_t *board_audio_config_get(void);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_G32S107_EVB_AUDIO_H */
