#ifndef HCI_LOG_H
#define HCI_LOG_H

#ifdef __cplusplus
extern "C" {
#endif

/*
 * App-layer bring-up for driver console logging (swtbt_hci.h).
 * Call before Host start. File-capture paths belong in swtbt_drv_load cfg.
 */
void hci_log_init(void);

#ifdef __cplusplus
}
#endif

#endif /* HCI_LOG_H */
