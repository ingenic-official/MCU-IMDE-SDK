/**
 * @file pm_context.h
 * @brief PM V1 CPU context save/restore interface.
 */
#ifndef PM_CONTEXT_H
#define PM_CONTEXT_H

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Suspend module state before entering RETENTION. */
error_code_t pm_suspend(void);

/** Resume module state after RETENTION context restore. */
error_code_t pm_resume(void);

/** Save the current V1 CPU context into retained SRAM. */
void pm_v1_ctx_save(void);

/** Restore the saved V1 CPU context and return to the save call site. */
void pm_v1_ctx_restore(void);

#ifdef __cplusplus
}
#endif

#endif /* PM_CONTEXT_H */
