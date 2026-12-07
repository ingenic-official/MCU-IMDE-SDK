#ifndef FACE_FEAT_STORE_FILE_H
#define FACE_FEAT_STORE_FILE_H

#include "face_feat_store_types.h"

bool im_feature_file_create(const char *path, im_feature_file_handle *handle);
bool im_feature_file_open(const char *path, bool read_only, im_feature_file_handle *handle);
bool im_feature_file_close(im_feature_file_handle *handle);
bool im_feature_file_add(im_feature_file_handle *handle, const im_feature_data *feature);
bool im_feature_file_update(im_feature_file_handle *handle, const im_feature_data *feature);
bool im_feature_file_delete_by_id(im_feature_file_handle *handle, uint32_t target_id);
bool im_feature_file_find_by_id(im_feature_file_handle *handle, uint32_t target_id, im_feature_data *out_feature);

#if IM_ENABLE_IMAGE_PATH
bool im_feature_set_image_path(im_feature_data *feature, const char *image_path);
const char *im_feature_get_image_path(const im_feature_data *feature);
#endif

#endif
