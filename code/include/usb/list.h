#ifndef USB_COMPAT_LIST_H
#define USB_COMPAT_LIST_H

#ifdef INC_FREERTOS_H
#include_next "list.h"
#else
#include "lib/im_list.h"
#endif

#endif /* USB_COMPAT_LIST_H */
