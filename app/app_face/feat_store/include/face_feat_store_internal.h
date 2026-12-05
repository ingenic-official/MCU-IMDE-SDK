#ifndef FACE_FEAT_STORE_INTERNAL_H
#define FACE_FEAT_STORE_INTERNAL_H

#include <stddef.h>
#include "face_feat_store_types.h"

bool im_feature_file_auto_open(im_feature_file_handle *handle);
bool im_feature_update_max_id(im_feature_file_handle *handle, uint32_t new_max_id);
#ifdef ENABLE_CRC_CHECK
uint32_t im_crc32_calculate(const void *data, size_t length);
#endif

#endif
