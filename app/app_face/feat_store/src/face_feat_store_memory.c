#include "face_feat_store_memory.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "face_feat_store_internal.h"
#include "im_log.h"

// -------------------------- Memory management implementation --------------------------
void im_feature_memory_init(im_feature_memory_manager* manager) {
    if (manager == NULL) return;

    manager->feature_list = NULL;
    manager->feature_tail = NULL;
    memset(manager->hash_table, 0, sizeof(manager->hash_table));
    manager->total_count = 0;
    manager->valid_count = 0;
    manager->max_id = 0;  // initialized to 0, synced from the file header later
    manager->base_features = NULL;
    manager->feature_refs = NULL;
}

bool im_feature_memory_load(im_feature_file_handle* handle, im_feature_memory_manager* manager) {
    if (handle == NULL || manager == NULL || handle->fd < 0) {
        IM_LOGE(" im_feature_memory_load param error! \n");
        return false;
    }

    // Clear the existing memory
    im_feature_memory_clear(manager);

    // Sync max_id from the file header into memory
    manager->max_id = handle->file_header.max_id;

    // Read all features
    lseek(handle->fd, sizeof(im_feature_file_header), SEEK_SET);
    im_feature_data temp_feat;

    for (uint32_t i = 0; i < handle->file_header.total_feature_count; i++) {
        if (read(handle->fd, &temp_feat, sizeof(im_feature_data)) != sizeof(im_feature_data)) {
            IM_LOGE(" read frat fail! total_feature_count：%d \n", handle->file_header.total_feature_count);
            im_feature_memory_clear(manager);
            return false;
        }

#ifdef ENABLE_CRC_CHECK
        uint32_t calc_crc = im_crc32_calculate(&temp_feat, sizeof(im_feature_data));
        if (calc_crc != temp_feat.header.feature_crc32) {
            IM_LOGE(" im_crc32_calculate fail! \n");
            im_feature_memory_clear(manager);
            return false;
        }
#endif

        if (!im_feature_memory_add(manager, &temp_feat)) {
            im_feature_memory_clear(manager);
            IM_LOGE(" im_feature_memory_add fail! \n");
            return false;
        }
    }

    // Rebuild the feature arrays used by the algorithm
    im_feature_memory_rebuild_base_features(manager);
    return true;
}

bool im_feature_memory_add(im_feature_memory_manager* manager, const im_feature_data* feature) {
    if (manager == NULL || feature == NULL) {
        IM_LOGE("param error! \n");
        return false;
    }

    // Check whether the ID is duplicated
    if (im_feature_memory_find_by_id(manager, feature->header.id) != NULL) {
        return false;
    }

    // Create a linked list node
    im_feature_node* new_node = (im_feature_node*)malloc(sizeof(im_feature_node));
    if (new_node == NULL) {
        return false;
    }
    new_node->feature = *feature;
    new_node->next = NULL;

    // Add to the linked list
    if (manager->feature_tail == NULL) {
        manager->feature_list = new_node;
        manager->feature_tail = new_node;
    } else {
        manager->feature_tail->next = new_node;
        manager->feature_tail = new_node;
    }

    // Add to the hash table
    uint32_t hash_idx = feature->header.id & (IM_HASH_TABLE_SIZE - 1);
    im_hash_node* new_hash_node = (im_hash_node*)malloc(sizeof(im_hash_node));
    if (new_hash_node == NULL) {
        free(new_node);
        return false;
    }
    new_hash_node->id = feature->header.id;
    new_hash_node->feature_node = new_node;
    new_hash_node->next = manager->hash_table[hash_idx];
    manager->hash_table[hash_idx] = new_hash_node;

    // Update counters
    manager->total_count++;
    if (feature->header.valid) {
        manager->valid_count++;
    }

    // Update the in-memory max_id (if the new feature ID is larger)
    if (feature->header.id > manager->max_id) {
        manager->max_id = feature->header.id;
    }

    return true;
}

bool im_feature_memory_update(im_feature_memory_manager* manager, const im_feature_data* feature) {
    if (manager == NULL || feature == NULL) {
        IM_LOGE("write error! \n");
        return false;
    }

    // Find the target feature
    im_feature_data* old_feat = im_feature_memory_find_by_id(manager, feature->header.id);
    if (old_feat == NULL) {
        IM_LOGE("find error! \n");
        return false;
    }

    // Record the old valid flag
    uint8_t old_valid = old_feat->header.valid;

    // Update the feature data
    *old_feat = *feature;

    // Update counters
    if (old_valid != feature->header.valid) {
        manager->valid_count += (feature->header.valid ? 1 : -1);
    }

    // Update the in-memory max_id
    if (feature->header.id > manager->max_id) {
        manager->max_id = feature->header.id;
    }

    return true;
}

bool im_feature_memory_remove(im_feature_memory_manager* manager, uint32_t target_id) {
    if (manager == NULL) {
        IM_LOGE("param error! \n");
        return false;
    }

    // Find the hash node
    uint32_t hash_idx = target_id & (IM_HASH_TABLE_SIZE - 1);
    im_hash_node* prev_hash = NULL;
    im_hash_node* curr_hash = manager->hash_table[hash_idx];

    while (curr_hash != NULL && curr_hash->id != target_id) {
        prev_hash = curr_hash;
        curr_hash = curr_hash->next;
    }

    if (curr_hash == NULL) {
        IM_LOGE("curr_hash error! \n");
        return false;
    }

    // Find the linked list node
    im_feature_node* target_node = curr_hash->feature_node;
    uint8_t old_valid = target_node->feature.header.valid;

    im_feature_node* prev_node = NULL;
    im_feature_node* curr_node = manager->feature_list;
    while (curr_node != NULL && curr_node->feature.header.id != target_id) {
        prev_node = curr_node;
        curr_node = curr_node->next;
    }

    if (curr_node == NULL) {
        free(curr_hash);
        return false;
    }

    // Remove from the hash table
    if (prev_hash == NULL) {
        manager->hash_table[hash_idx] = curr_hash->next;
    } else {
        prev_hash->next = curr_hash->next;
    }
    free(curr_hash);

    // Remove from the linked list
    if (prev_node == NULL) {
        manager->feature_list = curr_node->next;
        if (manager->feature_list == NULL) {
            manager->feature_tail = NULL;
        }
    } else {
        prev_node->next = curr_node->next;
        if (curr_node == manager->feature_tail) {
            manager->feature_tail = prev_node;
        }
    }
    free(curr_node);

    // Update counters
    manager->total_count--;
    if (old_valid) {
        manager->valid_count--;
    }

    // Rebuild the algorithm feature array
    im_feature_memory_rebuild_base_features(manager);
    return true;
}

void im_feature_memory_clear(im_feature_memory_manager* manager) {
    if (manager == NULL) return;

    // Free the feature linked list
    im_feature_node* curr_feat = manager->feature_list;
    while (curr_feat != NULL) {
        im_feature_node* temp = curr_feat;
        curr_feat = curr_feat->next;
        free(temp);
    }

    // Free the hash table
    for (uint32_t i = 0; i < IM_HASH_TABLE_SIZE; i++) {
        im_hash_node* curr_hash = manager->hash_table[i];
        while (curr_hash != NULL) {
            im_hash_node* temp = curr_hash;
            curr_hash = curr_hash->next;
            free(temp);
        }
        manager->hash_table[i] = NULL;
    }

    // Free the algorithm feature arrays
    if (manager->base_features != NULL) {
        free(manager->base_features);
        manager->base_features = NULL;
    }
    if (manager->feature_refs != NULL) {
        free(manager->feature_refs);
        manager->feature_refs = NULL;
    }

    // Reset counters
    manager->feature_list = NULL;
    manager->feature_tail = NULL;
    manager->total_count = 0;
    manager->valid_count = 0;
    manager->max_id = 0;
}

im_feature_data* im_feature_memory_find_by_id(im_feature_memory_manager* manager, uint32_t target_id) {
    if (manager == NULL) {
        IM_LOGE("param error! \n");
        return NULL;
    }

    // Hash table lookup
    uint32_t hash_idx = target_id & (IM_HASH_TABLE_SIZE - 1);
    im_hash_node* curr_hash = manager->hash_table[hash_idx];
    while (curr_hash != NULL) {
        if (curr_hash->id == target_id) {
            return &(curr_hash->feature_node->feature);
        }
        curr_hash = curr_hash->next;
    }

    return NULL;
}

bool im_feature_find_by_name(im_feature_memory_manager* manager,
                            const char* name,
                            im_feature_data* out_feature) {
    // Parameter validation
    if (manager == NULL || name == NULL || out_feature == NULL) {
        IM_LOGE("param error! \n");
        return false;
    }

    // Traverse the feature linked list to find the feature whose name matches exactly
    im_feature_node* curr = manager->feature_list;
    while (curr != NULL) {
        // Exact name match (case sensitive)
        if (strncmp(curr->feature.header.name, name, IM_MAX_NAME_LENGTH) == 0) {
            if(curr->feature.header.valid == 0){
                curr = curr->next;
                continue;
            }
            *out_feature = curr->feature;  // Copy the found feature info
            return true;
        }
        curr = curr->next;
    }

    // No matching feature found
    return false;
}

uint16_t** im_feature_memory_get_base_features(im_feature_memory_manager* manager) {
    return (manager != NULL) ? manager->base_features : NULL;
}

im_feature_data* im_feature_memory_get_by_base_index(im_feature_memory_manager* manager, uint32_t idx) {
    if (manager == NULL || idx >= manager->valid_count || manager->feature_refs == NULL) {
        return NULL;
    }
    return manager->feature_refs[idx];
}

void im_feature_memory_rebuild_base_features(im_feature_memory_manager* manager) {
    if (manager == NULL) return;

    // Free the old arrays
    if (manager->base_features != NULL) {
        free(manager->base_features);
        manager->base_features = NULL;
    }
    if (manager->feature_refs != NULL) {
        free(manager->feature_refs);
        manager->feature_refs = NULL;
    }

    // No valid features
    if (manager->valid_count == 0) {
        IM_LOGE("feat invalid! \n");
        return;
    }

    // Allocate new arrays
    manager->base_features = (uint16_t**)malloc(manager->valid_count * sizeof(uint16_t*));
    manager->feature_refs = (im_feature_data**)malloc(manager->valid_count * sizeof(im_feature_data*));
    if (manager->base_features == NULL || manager->feature_refs == NULL) {
        free(manager->base_features);
        free(manager->feature_refs);
        manager->base_features = NULL;
        manager->feature_refs = NULL;
        return;
    }

    // Fill in valid features
    im_feature_node* curr_node = manager->feature_list;
    uint32_t idx = 0;
    while (curr_node != NULL && idx < manager->valid_count) {
        if (curr_node->feature.header.valid) {
            manager->base_features[idx] = curr_node->feature.emb;
            manager->feature_refs[idx] = &(curr_node->feature);
            idx++;
        }
        curr_node = curr_node->next;
    }
}
