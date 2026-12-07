#ifndef FACE_FEAT_STORE_SYNC_H
#define FACE_FEAT_STORE_SYNC_H

#include "face_feat_store_types.h"

bool im_feature_boot_init(const char *feature_file_path,
                          im_feature_file_handle *file_handle,
                          im_feature_memory_manager *mem_manager);

uint32_t im_feature_generate_id(im_feature_file_handle *handle,
                                im_feature_memory_manager *manager);
uint32_t im_feature_count_invalid(im_feature_memory_manager *manager);
bool im_feature_cleanup_invalid(im_feature_file_handle *handle,
                                im_feature_memory_manager *manager,
                                uint32_t threshold);

bool im_feature_sync_add(im_feature_file_handle *handle,
                         im_feature_memory_manager *manager,
                         const im_feature_data *feature);
bool im_feature_sync_update(im_feature_file_handle *handle,
                            im_feature_memory_manager *manager,
                            const im_feature_data *feature);
bool im_feature_sync_delete(im_feature_file_handle *handle,
                            im_feature_memory_manager *manager,
                            uint32_t target_id);

bool im_feature_store_reset(im_feature_file_handle *handle,
                            im_feature_memory_manager *manager);

#endif
