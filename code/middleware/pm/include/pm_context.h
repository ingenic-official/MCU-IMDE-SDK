/**
 * @file pm_context.h
 * @brief PM V1 CPU context save/restore interface.
 */
#ifndef PM_CONTEXT_H
#define PM_CONTEXT_H

#ifdef __cplusplus
extern "C" {
#endif

/** Save the current V1 CPU context into retained SRAM. */
void pm_v1_ctx_save(void);

/** Restore the saved V1 CPU context and return to the save call site. */
void pm_v1_ctx_restore(void);

#ifdef __cplusplus
}
#endif

#endif /* PM_CONTEXT_H */
