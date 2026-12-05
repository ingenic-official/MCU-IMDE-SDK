/* Copyright (C) 2026 SeekwaveTech */

/**
 * SBC Packet Loss Concealment
 *
 */

#ifndef BTSTACK_SBC_PLC_H
#define BTSTACK_SBC_PLC_H

#include <stdint.h>

#if defined __cplusplus
extern "C" {
#endif

#define SBC_FS 120          /* SBC Frame Size */
#define SBC_N 512           /* 32ms - Window Length for pattern matching */ 
#define SBC_M 64            /* 4ms - Template for matching */
#define SBC_LHIST (SBC_N+SBC_FS-1)  /* Length of history buffer required */ 
#define SBC_RT 36           /* SBC Reconvergence Time (samples) */
#define SBC_OLAL 16         /* OverLap-Add Length (samples) */

/* PLC State Information */
typedef struct sbc_plc_state {
    int16_t hist[SBC_LHIST+SBC_FS+SBC_RT+SBC_OLAL];
    int16_t bestlag;
    int     nbf;

    // summary of processed good and bad frames
    int good_frames_nr;
    int bad_frames_nr;
    int frame_count;
    int max_consecutive_bad_frames_nr;
} swtbt_stack_sbc_plc_state_t;

// All int16 audio samples are in host endiness
void swtbt_stack_sbc_plc_init(swtbt_stack_sbc_plc_state_t *plc_state);
void swtbt_stack_sbc_plc_bad_frame(swtbt_stack_sbc_plc_state_t *plc_state, int16_t *ZIRbuf, int16_t *out); 
void swtbt_stack_sbc_plc_good_frame(swtbt_stack_sbc_plc_state_t *plc_state, int16_t *in, int16_t *out);
uint8_t * swtbt_stack_sbc_plc_zero_signal_frame(void);
void swtbt_stack_sbc_dump_statistics(swtbt_stack_sbc_plc_state_t * state);

#ifdef OCTAVE_OUTPUT
void swtbt_stack_sbc_plc_octave_set_base_name(const char * name);
#endif

#if defined __cplusplus
}
#endif

#endif // BTSTACK_SBC_PLC_H
