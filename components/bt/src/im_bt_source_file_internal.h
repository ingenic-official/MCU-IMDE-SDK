#ifndef IM_BT_SOURCE_FILE_INTERNAL_H
#define IM_BT_SOURCE_FILE_INTERNAL_H

#include "im_bt_source_file.h"

error_code_t im_bt_source_file_prepare(void);
/** Blocking cancellation for role/enable control, not called from the Host. */
error_code_t im_bt_source_file_stop_wait(void);
error_code_t im_bt_source_file_submit(const char *path, const im_bt_source_pcm_format_t *format);

#endif /* IM_BT_SOURCE_FILE_INTERNAL_H */
