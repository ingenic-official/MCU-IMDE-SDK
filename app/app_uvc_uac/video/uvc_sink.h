#ifndef UVC_SINK_H
#define UVC_SINK_H

#include <usb/gadget_common.h>

/* Initialize the gadget and video, including audio in composite mode. */
int uvc_sink_init(const struct gadget_id *id);
/* Stop the worker and release Graph/JPEG/frame resources. If cleanup returns
 * an error, retain state and call again to retry before starting a new sink. */
int uvc_sink_stop(void);

#endif
