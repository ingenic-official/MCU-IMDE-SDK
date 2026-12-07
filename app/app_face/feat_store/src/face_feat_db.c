#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <stdio.h>
#include "ivs_common.h"
#include "face_feat_db.h"
#include "face_reg_core.h"
#include "face_internal.h"
#include "face_feat_store_memory.h"
#include "face_feat_store_sync.h"
#include "im_log.h"

int im_face_feat_db_find_by_id(uint32_t id, im_feature_data *out)
{
    im_feature_memory_manager *manager = im_face_app_get_feat_manager();
    im_feature_data *feature;

    if (!out || !manager) {
        return -EINVAL;
    }

    feature = im_feature_memory_find_by_id(manager, id);
    if (!feature || !feature->header.valid) {
        return -ENOENT;
    }

    memcpy(out, feature, sizeof(*out));
    return 0;
}

int im_face_feat_db_find_by_name(const char *name, im_feature_data *out)
{
    im_feature_memory_manager *manager = im_face_app_get_feat_manager();

    if (!name || !out || !manager) {
        return -EINVAL;
    }

    if (!im_feature_find_by_name(manager, name, out) || !out->header.valid) {
        return -ENOENT;
    }

    return 0;
}

int im_face_feat_db_update_header(uint32_t id, const char *name, uint32_t group_id)
{
    im_feature_file_handle *handle = im_face_app_get_feat_handle();
    im_feature_memory_manager *manager = im_face_app_get_feat_manager();
    im_feature_data feature;

    if (!handle || !manager || !name) {
        return -EINVAL;
    }

    if (im_face_feat_db_find_by_id(id, &feature) < 0) {
        return -ENOENT;
    }

    snprintf(feature.header.name, sizeof(feature.header.name), "%s", name);
    feature.header.group_id = group_id;

    return im_feature_sync_update(handle, manager, &feature) ? 0 : -EIO;
}

int im_face_feat_db_delete(uint32_t id)
{
    im_feature_file_handle *handle = im_face_app_get_feat_handle();
    im_feature_memory_manager *manager = im_face_app_get_feat_manager();

    if (!handle || !manager) {
        return -EINVAL;
    }

    return im_feature_sync_delete(handle, manager, id) ? 0 : -EIO;
}

int im_face_feat_db_clear_all(void)
{
    im_feature_file_handle *handle = im_face_app_get_feat_handle();
    im_feature_memory_manager *manager = im_face_app_get_feat_manager();

    if (!handle || !manager) {
        return -EINVAL;
    }

    if (im_face_reg_busy()) {
        IM_LOGW("clear database rejected, registration session busy\n");
        return -EBUSY;
    }

    if (!im_feature_store_reset(handle, manager)) {
        return -EIO;
    }

    im_face_app_update_reg_count();
    return 0;
}

int im_face_feat_db_get_count(void)
{
    im_feature_memory_manager *manager = im_face_app_get_feat_manager();

    if (!manager) {
        return -EINVAL;
    }

    return manager->valid_count;
}
