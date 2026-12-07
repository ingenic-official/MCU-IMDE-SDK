#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "face_feat_store_sync.h"
#include "face_feat_store_file.h"
#include "face_feat_store_memory.h"
#include "face_feat_store_internal.h"
#include "im_log.h"
#include <stdio.h>

// -------------------------- Sync operations --------------------------
bool im_feature_sync_add(im_feature_file_handle* handle,
                        im_feature_memory_manager* manager,
                        const im_feature_data* feature) {
    if (handle == NULL || manager == NULL || feature == NULL) {
        IM_LOGE("param error! \n");
        return false;
    }

    // Record the file state before the operation
    bool was_open = (handle->fd >= 0);

    // Make sure the file is open
    if (!im_feature_file_auto_open(handle)) {
        IM_LOGE("open error! \n");
        return false;
    }

    // 1. Add to memory
    if (!im_feature_memory_add(manager, feature)) {
        if (!was_open) im_feature_file_close(handle);
        IM_LOGE("add feat error! \n");
        return false;
    }

    // 2. Write to the file
    if (!im_feature_file_add(handle, feature)) {
        im_feature_memory_remove(manager, feature->header.id);
        if (!was_open) im_feature_file_close(handle);
        IM_LOGE("add error! \n");
        return false;
    }

    // 3. Rebuild the algorithm feature array
    im_feature_memory_rebuild_base_features(manager);

    // Files opened automatically must be closed
    if (!was_open) {
        im_feature_file_close(handle);
    }

    return true;
}

bool im_feature_sync_update(im_feature_file_handle* handle,
                           im_feature_memory_manager* manager,
                           const im_feature_data* feature) {
    if (handle == NULL || manager == NULL || feature == NULL) {
        IM_LOGE("param error! \n");
        return false;
    }

    bool was_open = (handle->fd >= 0);
    if (!im_feature_file_auto_open(handle)) {
        IM_LOGE("open error! \n");
        return false;
    }

    // 1. Update memory
    im_feature_data old_feat;
    bool has_old = im_feature_memory_find_by_id(manager, feature->header.id) != NULL;
    if (has_old) {
        old_feat = *im_feature_memory_find_by_id(manager, feature->header.id);
    }

    if (!im_feature_memory_update(manager, feature)) {
        if (!was_open) im_feature_file_close(handle);
        IM_LOGE("uupdate error! \n");
        return false;
    }

    // 2. Update the file
    if (!im_feature_file_update(handle, feature)) {
        if (has_old) {
            im_feature_memory_update(manager, &old_feat);
        }
        if (!was_open) im_feature_file_close(handle);
        return false;
    }

    // Files opened automatically must be closed
    if (!was_open) {
        im_feature_file_close(handle);
    }

    return true;
}

bool im_feature_sync_delete(im_feature_file_handle* handle,
                           im_feature_memory_manager* manager,
                           uint32_t target_id) {
    if (handle == NULL || manager == NULL) {
        IM_LOGE("param error! \n");
        return false;
    }

    bool was_open = (handle->fd >= 0);
    if (!im_feature_file_auto_open(handle)) {
        IM_LOGE("open error! \n");
        return false;
    }

    // 1. Save the old feature (for rollback)
    im_feature_data old_feat;
    bool has_old = im_feature_file_find_by_id(handle, target_id, &old_feat);

    // 2. Remove from memory
    if (!im_feature_memory_remove(manager, target_id)) {
        if (!was_open) im_feature_file_close(handle);
        IM_LOGE("remove error! \n");
        return false;
    }

    // 3. Remove from the file
    if (!im_feature_file_delete_by_id(handle, target_id)) {
        if (has_old) {
            im_feature_memory_add(manager, &old_feat);
        }
        if (!was_open) im_feature_file_close(handle);
        IM_LOGE("delete id:%d error! \n", target_id);
        return false;
    }

    // Files opened automatically must be closed
    if (!was_open) {
        im_feature_file_close(handle);
    }

    return true;
}

// -------------------------- Device boot initialization --------------------------
bool im_feature_boot_init(const char* feature_file_path,
                         im_feature_file_handle* file_handle,
                         im_feature_memory_manager* mem_manager) {
    if (feature_file_path == NULL || file_handle == NULL || mem_manager == NULL) {
        IM_LOGE("param error! \n");
        return false;
    }

    // Initialize the memory manager
    im_feature_memory_init(mem_manager);

    // Check whether the file exists
    struct stat file_stat;
    bool file_exists = (stat(feature_file_path, &file_stat) == 0);

    if (file_exists) {
        // Open and load the file
        if (!im_feature_file_open(feature_file_path, false, file_handle)) {
            IM_LOGE("open file fail! file:%s \n", feature_file_path);
            return false;
        }

        if (!im_feature_memory_load(file_handle, mem_manager)) {
            im_feature_file_close(file_handle);
            IM_LOGE("im_feature_memory_load fail!  \n");
            return false;
        }
    } else {
        // Create a new file
        if (!im_feature_file_create(feature_file_path, file_handle)) {
            return false;
        }

        // Initialize memory for the new file
        mem_manager->max_id = 0; // Consistent with the file header
    }

    // Close the file after boot init (later operations are auto-managed by the sync interfaces)
    im_feature_file_close(file_handle);
    return true;
}

// -------------------------- ID generation and invalid feature cleanup --------------------------
uint32_t im_feature_generate_id(im_feature_file_handle* handle, im_feature_memory_manager* manager) {
    if (handle == NULL || manager == NULL) {
        IM_LOGE("param error! \n");
        return 0;
    }

    // Make sure the file is open
    bool was_open = (handle->fd >= 0);
    if (!im_feature_file_auto_open(handle)) {
        IM_LOGE("open error! \n");
        return 0;
    }

    // Generate a new ID (in-memory max_id increments)
    manager->max_id++;
    uint32_t new_id = manager->max_id;

    // Update max_id in the file header in sync
    if (!im_feature_update_max_id(handle, new_id)) {
        manager->max_id--; // Roll back
        if (!was_open) im_feature_file_close(handle);
        return 0;
    }

    // Files opened automatically must be closed
    if (!was_open) {
        im_feature_file_close(handle);
    }

    return new_id;
}

uint32_t im_feature_count_invalid(im_feature_memory_manager* manager) {
    return (manager != NULL) ? (manager->total_count - manager->valid_count) : 0;
}

bool im_feature_cleanup_invalid(im_feature_file_handle* handle,
                               im_feature_memory_manager* manager,
                               uint32_t threshold) {
    if (handle == NULL || manager == NULL) {
        IM_LOGE("param error! \n");
        return false;
    }

    // Count the invalid features
    uint32_t invalid_count = im_feature_count_invalid(manager);
    if (invalid_count <= threshold) {
        return true; // Threshold not exceeded, no cleanup needed
    }

    // Collect the IDs of all invalid features
    uint32_t* invalid_ids = (uint32_t*)malloc(invalid_count * sizeof(uint32_t));
    if (invalid_ids == NULL) {
        IM_LOGE("malloc error! \n");
        return false;
    }

    im_feature_node* curr = manager->feature_list;
    uint32_t idx = 0;
    while (curr != NULL && idx < invalid_count) {
        if (!curr->feature.header.valid) {
            invalid_ids[idx++] = curr->feature.header.id;
        }
        curr = curr->next;
    }

    // Delete the invalid features one by one
    bool all_success = true;
    for (uint32_t i = 0; i < idx; i++) {
        if (!im_feature_sync_delete(handle, manager, invalid_ids[i])) {
            IM_LOGE("delete id:%d error! \n", invalid_ids[i]);
            all_success = false;
        }
    }

    free(invalid_ids);
    return all_success;
}

bool im_feature_store_reset(im_feature_file_handle *handle,
                            im_feature_memory_manager *manager)
{
    char path[IM_MAX_FILE_PATH_LENGTH];

    if (handle == NULL || manager == NULL || handle->path[0] == '\0') {
        IM_LOGE("param error!\n");
        return false;
    }

    strncpy(path, handle->path, sizeof(path) - 1);
    path[sizeof(path) - 1] = '\0';

    if (handle->fd >= 0) {
        im_feature_file_close(handle);
    }

    if (unlink(path) != 0 && errno != ENOENT) {
        IM_LOGE("unlink feature db failed! path:%s errno:%d\n", path, errno);
        return false;
    }

    im_feature_memory_clear(manager);

    if (!im_feature_file_create(path, handle)) {
        return false;
    }

    im_feature_memory_init(manager);
    im_feature_file_close(handle);
    return true;
}
