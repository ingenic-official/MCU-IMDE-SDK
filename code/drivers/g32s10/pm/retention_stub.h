/**
 * @file retention_stub.h
 * @brief Private G32S10 V1 PM context and retained wake-stub interface.
 */
#ifndef G32S10_PM_RETENTION_STUB_H
#define G32S10_PM_RETENTION_STUB_H

#include <stdbool.h>

void v1_retention_stub_entry(void);
void v1_light_pd_stub_entry(void);
void v1_retention_ctx_save(void);
bool v1_retention_psram_enter_half_sleep(void);
bool v1_retention_psram_exit_half_sleep(void);
void v1_pm_early_psram_set_access(bool enable);
void v1_light_pd_stub_main(void);

#endif /* G32S10_PM_RETENTION_STUB_H */
