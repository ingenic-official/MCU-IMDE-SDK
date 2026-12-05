#ifndef _UI_AUDIO_H
#define _UI_AUDIO_H

/** @brief Background image path. */
#ifdef CONFIG_DEVICE_LCD_TFT050_V30A05T
#define AUDIO_BG_IMAGE "home/pic/desktop_480x854.bin"
#else
#define AUDIO_BG_IMAGE "home/pic/desktop_320x480.png"
#endif

/** @brief Audio UI icon paths. */
#define AUDIO_SETTING_ICON "audio/pic/audio_setting_40x40.png"
#define AUDIO_RECORD_ICON "audio/pic/record_40x40.png"
#define AUDIO_BACK_BTN_ICON "audio/pic/back_30x30.png"
#define AUDIO_PLAY_ICON "audio/pic/play_60x60.png"
#define AUDIO_PAUSE_ICON "audio/pic/pause_60x60.png"

/** @brief Waveform display dimensions and scaling. */
#define AUDIO_WAVE_WIDTH 320  /**< Waveform width in pixels. */
#define AUDIO_WAVE_HEIGHT 120 /**< Waveform height in pixels. */
#define AUDIO_BAR_COUNT 32    /**< Number of waveform bars. */
#define AUDIO_BAR_SPACING 4   /**< Spacing between waveform bars. */
#define AUDIO_AMPLITUDE 50    /**< Waveform amplitude. */
#define UI_AUDIO_BG_COLOR  0xE0F0FF

int create_audio_page(int page_id);

#endif // _UI_AUDIO_H
