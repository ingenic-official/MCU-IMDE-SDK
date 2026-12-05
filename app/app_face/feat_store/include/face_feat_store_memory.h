#ifndef FACE_FEAT_STORE_MEMORY_H
#define FACE_FEAT_STORE_MEMORY_H

#include "face_feat_store_types.h"

void im_feature_memory_init(im_feature_memory_manager *manager);
bool im_feature_memory_load(im_feature_file_handle *handle, im_feature_memory_manager *manager);
bool im_feature_memory_add(im_feature_memory_manager *manager, const im_feature_data *feature);
bool im_feature_memory_update(im_feature_memory_manager *manager, const im_feature_data *feature);
bool im_feature_memory_remove(im_feature_memory_manager *manager, uint32_t target_id);
void im_feature_memory_clear(im_feature_memory_manager *manager);
im_feature_data *im_feature_memory_find_by_id(im_feature_memory_manager *manager, uint32_t target_id);
uint16_t **im_feature_memory_get_base_features(im_feature_memory_manager *manager);
im_feature_data *im_feature_memory_get_by_base_index(im_feature_memory_manager *manager, uint32_t idx);
void im_feature_memory_rebuild_base_features(im_feature_memory_manager *manager);
bool im_feature_find_by_name(im_feature_memory_manager *manager, const char *name, im_feature_data *out_feature);

#endif
