#include "uvc_uac_app.h"
#include <im_config.h>
#include <usb/usb.h>
#include "im_log.h"

#include "uac_bridge.h"
#include "uvc_sink.h"

static const struct gadget_id s_id = {
    .vendor_id = 0x1d6b,
    .product_id = 0x0102,
};

int uvc_uac_app_init(void)
{
    int ret;

    ret = usb_core_init();
    if (ret != 0)
      return ret;

#if defined(CONFIG_APP_UAC_AUDIO)
    ret = uac_bridge_init(&s_id);
#else
    ret = uvc_sink_init(&s_id);
#endif

    if (ret != 0)
        IM_LOGE("USB application initialization failed %d", ret);

    return ret;
}
