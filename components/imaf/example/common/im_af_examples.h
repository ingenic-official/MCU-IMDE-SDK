#ifndef IM_AF_EXAMPLES_H
#define IM_AF_EXAMPLES_H

/**
 * @brief Run the local-file playback example.
 * @return 0 on success, or a negative IM_AF error code on failure.
 */
int im_af_example_play_file(void);
/**
 * @brief Interrupt a background file with independent prompt player tasks.
 * @return 0 on success, or a negative IM_AF error code on failure.
 */
int im_af_example_play_interrupt_resume(void);
/**
 * @brief Run the application-fed live stream playback example.
 * @return 0 on success, or a negative IM_AF error code on failure.
 */
int im_af_example_play_stream(void);
/**
 * @brief Read a selectable-rate mono S16LE raw PCM file and play it at its native rate.
 * @return 0 on success, or a negative IM_AF error code on failure.
 */
int im_af_example_play_file_rate(void);
/**
 * @brief Read an MP3 file as an encoded stream and play it through the Player decoder.
 * @return 0 on success, or a negative IM_AF error code on failure.
 */
int im_af_example_play_mp3_stream(void);
/**
 * @brief Open and play an MP3 file through the Player's internal decoder.
 * @return 0 on success, or a negative IM_AF error code on failure.
 */
int im_af_example_play_mp3_file(void);
/**
 * @brief Open and play a standard Ogg Opus file through the Player decoder.
 * @return 0 on success, or a negative IM_AF error code on failure.
 * @note Standalone blocking example; call from task context with no other
 *       active Player users. Initializes and deinitializes the Player.
 *       Requires Opus decoding and format conversion support.
 */
int im_af_example_play_opus_file(void);
/**
 * @brief Play an APE file through the Player's decoder with PCM conversion enabled.
 * @return 0 on success, or a negative IM_AF error code on failure.
 * @note Requires the MediaTek APE decoder, decoder capability, and format
 *       conversion. The example reads /mscblk1p0/music.ape and converts to
 *       16 kHz mono S16LE Player output.
 */
int im_af_example_play_ape_file(void);
/**
 * @brief Feed a standard Ogg Opus file through the Player stream API.
 * @return 0 on success, or a negative IM_AF error code on failure.
 * @note Standalone blocking example; call from task context with no other
 *       active Player users. Initializes and deinitializes the Player.
 *       Requires Opus decoding and format conversion support.
 */
int im_af_example_play_opus_stream(void);
/**
 * @brief Mix a background file with independent ducking prompt tasks.
 * @return 0 on success, or a negative IM_AF error code on failure.
 */
int im_af_example_play_mix(void);
/**
 * @brief Mix an MP3 background file with a WAV prompt file.
 * @return 0 on success, or a negative IM_AF error code on failure.
 */
int im_af_example_play_mp3_mix(void);
/**
 * @brief Play an Ogg Opus background file and let an MP3 prompt interrupt it,
 *        resuming the background once the prompt completes.
 * @return 0 on success, or a negative IM_AF error code on failure.
 * @note Requires Opus decoding, MP3 decoding, and format conversion support.
 */
int im_af_example_play_opus_mp3_interrupt(void);
/**
 * @brief Run the cap-only example without 3A processing.
 * @return 0 on success, or a negative IM_AF error code on failure.
 */
int im_af_example_cap_without_3a(void);
/**
 * @brief Run the cap example with 3A processing enabled for ten seconds.
 * @return 0 on success, or a negative IM_AF error code on failure.
 */
int im_af_example_cap_with_3a(void);
/**
 * @brief Run the cap example that writes PCM data to an SD-card file.
 * @return 0 on success, or a negative IM_AF error code on failure.
 */
int im_af_example_cap_record(void);
/**
 * @brief Capture 16 kHz PCM, encode it as Opus, and save an Ogg Opus file.
 * @return 0 on success, or a negative IM_AF error code on failure.
 * @note Uses the default 16 kHz mono S16LE, 320-frame cap configuration.
 */
int im_af_example_cap_encode_opus_file(void);
/**
 * @brief Run concurrent playback and cap.
 * @return 0 on success, or a negative IM_AF error code on failure.
 */
int im_af_example_play_and_cap(void);

/**
 * @brief Bridge UAC playback and capture to IMAF Player and Cap.
 * @return 0 on success, or a negative IM_AF error code on failure.
 * @note Uses 16 kHz mono S16LE PCM and runs until the firmware is reset.
 *       Requires CONFIG_USB_GADGET_UAC.
 */
int im_af_example_uac(void);

/**
 * @brief Bridge UAC playback and 3A-processed capture to IMAF.
 * @return 0 on success, or a negative IM_AF error code on failure.
 * @note Uses 16 kHz mono S16LE PCM and runs until the firmware is reset.
 *       Requires CONFIG_IMAF_CAP_3A and CONFIG_USB_GADGET_UAC.
 */
int im_af_example_uac_with_3a(void);

/**
 * @brief Play a background file, process microphone audio through Voxa 3A,
 *        and save raw, loop, and processed PCM streams to the SD card.
 * @return 0 on success, or a negative IM_AF error code on failure.
 * @note Available when CONFIG_IMAF_CAP_3A is enabled.
 */
int im_af_example_play_cap_3a_record(void);

#endif /* IM_AF_EXAMPLES_H */
