#ifndef UAC_BRIDGE_H
#define UAC_BRIDGE_H

#include <usb/gadget_common.h>

struct uac_params;
const struct uac_params *uac_bridge_params(void);
int uac_bridge_init(const struct gadget_id *id);
void uac_bridge_stop(void);

#endif
