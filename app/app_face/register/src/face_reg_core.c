#include <string.h>
#include <errno.h>
#include <stdio.h>
#include "os/mutex.h"
#include "ivs_common.h"
#include "face_reg_core.h"
#include "face_internal.h"
#include "face_feat_store_memory.h"
#include "face_feat_store_sync.h"
#include "im_face_cfg.h"
#include "im_log.h"

static bool g_face_reg_busy = false;
static bool g_face_reg_lock_inited = false;
static mutex_t g_face_reg_lock;

static void im_face_reg_lock_init_once(void)
{
    if (!g_face_reg_lock_inited) {
        os_mutex_init(&g_face_reg_lock);
        g_face_reg_lock_inited = true;
    }
}

int im_face_reg_begin(void)
{
    im_face_reg_lock_init_once();
    os_mutex_lock(&g_face_reg_lock);
    if (g_face_reg_busy) {
        os_mutex_unlock(&g_face_reg_lock);
        return -EBUSY;
    }

    g_face_reg_busy = true;
    os_mutex_unlock(&g_face_reg_lock);
    return 0;
}

int im_face_reg_end(void)
{
    im_face_reg_lock_init_once();
    os_mutex_lock(&g_face_reg_lock);
    if (!g_face_reg_busy) {
        os_mutex_unlock(&g_face_reg_lock);
        return -EINVAL;
    }

    g_face_reg_busy = false;
    os_mutex_unlock(&g_face_reg_lock);
    return 0;
}

bool im_face_reg_busy(void)
{
    bool busy;

    im_face_reg_lock_init_once();
    os_mutex_lock(&g_face_reg_lock);
    busy = g_face_reg_busy;
    os_mutex_unlock(&g_face_reg_lock);
    return busy;
}

bool im_face_reg_find_duplicate(const uint16_t *feature, im_feature_data *out_duplicate)
{
    im_feature_memory_manager *manager = im_face_app_get_feat_manager();
    float score = 0.0f;
    float min_dist = 0.0f;
    int index = -1;
    int ret = -1;

    if (!feature || !manager) {
        IM_LOGE("invalid parameters\n");
        return false;
    }

    if (manager->valid_count <= 0) {
        IM_LOGI("no valid features available, valid_count: %u\n",
                (unsigned int)manager->valid_count);
        return false;
    }

    if (manager->base_features == NULL) {
        IM_LOGI("no valid features available\n");
        return false;
    }

    ret = jz_ivs_facerec_FaceRec_ScoreCalc((uint16_t *)feature,
                                           manager->base_features,
                                           manager->valid_count,
                                           &score,
                                           &index,
                                           &min_dist,
                                           1,
                                           0.12,
                                           1.2,
                                           10,
                                           1.0);
    if (ret < 0 || index < 0 || min_dist > FACE_REG_COMPARE_TH) {
        IM_LOGI("duplicate check: score:%f, min_dist:%f, index:%d\n", score, min_dist, index);
        return false;
    }

    if (out_duplicate && index >= 0) {
        im_feature_data *feature_ptr = im_feature_memory_get_by_base_index(manager, index);
        if (!feature_ptr || !feature_ptr->header.valid) {
            IM_LOGI("invalid feature data\n");
            return false;
        }
        memcpy(out_duplicate, feature_ptr, sizeof(*out_duplicate));
    }

    return true;
}

int im_face_reg_commit_feature(const char *name,
                               uint32_t group_id,
                               const uint16_t *feature,
                               im_feature_data *out_saved,
                               im_feature_data *out_duplicate)
{
    im_feature_file_handle *handle = im_face_app_get_feat_handle();
    im_feature_memory_manager *manager = im_face_app_get_feat_manager();
    im_feature_data feat;

    if (!name || !name[0] || !feature || !handle || !manager) {
        return IM_FACE_REG_ERR_INVALID_PARAM;
    }

    if (im_face_reg_find_duplicate(feature, out_duplicate)) {
        return IM_FACE_REG_ERR_DUPLICATE;
    }

    memset(&feat, 0, sizeof(feat));
    feat.header.valid = 1;
    feat.header.group_id = group_id;
    feat.header.id = im_feature_generate_id(handle, manager);
    snprintf(feat.header.name, sizeof(feat.header.name), "%s", name);
    memcpy(feat.emb, feature, sizeof(feat.emb));

    if (!im_feature_sync_add(handle, manager, &feat)) {
        return IM_FACE_REG_ERR_SAVE_FAIL;
    }

    if (out_saved) {
        memcpy(out_saved, &feat, sizeof(feat));
    }

    return IM_FACE_REG_OK;
}
