/* Copyright (C) 2026 SeekwaveTech */
#ifndef BTSTACK_AUDIO_LINK_H
#define BTSTACK_AUDIO_LINK_H

#include "bluetooth.h"

/* Initialize once on Host after Classic, A2DP and AVRCP. Shell/API requests
 * copy arguments to demo_dispatch. Success means queued, not connected.
 * connect/pair ensure encrypted ACL + A2DP + AVRCP; neither starts playback. */
void swtbt_stack_audio_init(void);
void cmd_swtbt_stack_audio_init(void);
int swtbt_stack_audio_connect(const bd_addr_t address);
int swtbt_stack_audio_pair(const bd_addr_t address);
int swtbt_stack_audio_disconnect(void);
int swtbt_stack_audio_status(void);

#endif
