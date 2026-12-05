#ifndef IM_VF_DISPLAY_FB_H
#define IM_VF_DISPLAY_FB_H
#include <fb.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Borrow an already-open handle before Graph start. The owner must disable
 * its own pan/config activity until Graph stop succeeds. IMVF never closes
 * a borrowed handle. NULL detaches only when the backend is stopped. */
int im_vf_display_fb_attach(fb_handle_t *handle);

#ifdef __cplusplus
}
#endif

#endif
