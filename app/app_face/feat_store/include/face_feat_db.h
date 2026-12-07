#ifndef FACE_FEAT_DB_H
#define FACE_FEAT_DB_H

#include <stdint.h>
#include "face_types.h"

int im_face_feat_db_find_by_id(uint32_t id, im_feature_data *out);
int im_face_feat_db_find_by_name(const char *name, im_feature_data *out);
int im_face_feat_db_update_header(uint32_t id, const char *name, uint32_t group_id);
int im_face_feat_db_delete(uint32_t id);
int im_face_feat_db_clear_all(void);
int im_face_feat_db_get_count(void);

#endif
