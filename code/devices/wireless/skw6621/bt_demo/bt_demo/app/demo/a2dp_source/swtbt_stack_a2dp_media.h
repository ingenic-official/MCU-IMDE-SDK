#ifndef BTSTACK_A2DP_MEDIA_H
#define BTSTACK_A2DP_MEDIA_H

#include <stdbool.h>
#include <stdint.h>

/* Host thread only. Caller validates the actual event buffer is at least
 * 18 bytes before configure; the SBC event must describe this demo's stereo
 * or joint-stereo, 44.1/48 kHz, 16-block, 8-subband, loudness capability.
 */
bool swtbt_stack_a2dp_media_configure(const uint8_t *sbc_event);
bool swtbt_stack_a2dp_media_start(uint16_t cid, uint8_t seid);
void swtbt_stack_a2dp_media_stop(void);
void swtbt_stack_a2dp_media_can_send_now(uint16_t cid, uint8_t seid);
void swtbt_stack_a2dp_media_status(void);
/* Called once after an unrecoverable local media error, after the timer has
 * stopped. The owner may synchronously disconnect/reset from this callback. */
void swtbt_stack_a2dp_media_set_error_handler(void (*handler)(void));

/* Pause preserves buffered file PCM and the RTP timeline. Rewind discards
 * queued file PCM without making RTP timestamps run backwards. Full reset
 * also invalidates the codec configuration after profile release.
 */
void swtbt_stack_a2dp_media_rewind(void);
void swtbt_stack_a2dp_media_reset(void);

#endif /* BTSTACK_A2DP_MEDIA_H */
