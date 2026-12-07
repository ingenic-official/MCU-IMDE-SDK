/* Copyright (C) 2026 SeekwaveTech */

/*
 * swtbt_stack_log.h — BTstack / Host console log threshold (SDK public API).
 *
 * Independent from the HCI driver console API in driver/swtbt_hci.h
 * (swtbt_set_debug_level). Stack text logs and HCI hex dumps use this level;
 * driver [SWTBT_*] prints and file capture do not.
 *
 * Default: SWTBT_STACK_LOG_WARN. TRACE additionally allows HCI packet hex dumps
 * via hci_dump. Call from task context (not ISR); changes affect subsequent
 * messages only.
 */
#ifndef SWTBT_STACK_LOG_H
#define SWTBT_STACK_LOG_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    SWTBT_STACK_LOG_OFF = 0,
    SWTBT_STACK_LOG_ERROR,
    SWTBT_STACK_LOG_WARN,
    SWTBT_STACK_LOG_INFO,
    SWTBT_STACK_LOG_DEBUG,
    SWTBT_STACK_LOG_TRACE
} swtbt_stack_log_level_t;

/** 0 on success, -1 if level invalid (threshold unchanged). */
int swtbt_stack_log_set_level(swtbt_stack_log_level_t level);
swtbt_stack_log_level_t swtbt_stack_log_get_level(void);

#ifdef __cplusplus
}
#endif

#endif /* SWTBT_STACK_LOG_H */
