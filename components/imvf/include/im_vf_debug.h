#ifndef IM_VF_DEBUG_H
#define IM_VF_DEBUG_H

#include "im_vf_config.h"
#include "im_vf_frame.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifdef CONFIG_IMVF_ENABLE_DEBUG
int im_vf_debug_capture_once(uint8_t camera_id, im_vf_frame_type_t frame_type);
int im_vf_debug_set_path(const char *path);
#endif

#ifdef __cplusplus
}
#endif

#endif /* IM_VF_DEBUG_H */
