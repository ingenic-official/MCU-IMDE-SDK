#ifndef FACE_FEAT_STORE_TYPES_H
#define FACE_FEAT_STORE_TYPES_H

#include <stdbool.h>
#include <stdint.h>
#include "face_types.h"

#define IM_MAX_GROUP_LENGTH       16
#define IM_FEATURE_DATA_SIZE      (IM_FEATURE_DIM * sizeof(uint16_t))
#define IM_HASH_TABLE_SIZE        2048
#define IM_MAX_FILE_PATH_LENGTH   128

typedef enum {
    IM_FACE_WIHTE_LIST = 0,
    IM_FACE_BLACK_LIST = 1
} IM_FACE_DB_TYPE;

typedef struct {
    uint8_t  protocol_version[4];
    uint8_t  feature_version[4];
    uint32_t total_feature_count;
    uint32_t valid_feature_count;
    uint32_t max_id;
#ifdef ENABLE_CRC_CHECK
    uint32_t file_header_crc32;
#endif
    uint8_t  reserved[32];
} im_feature_file_header;

typedef struct im_feature_node im_feature_node;

typedef struct im_hash_node {
    uint32_t id;
    im_feature_node *feature_node;
    struct im_hash_node *next;
} im_hash_node;

struct im_feature_node {
    im_feature_data feature;
    struct im_feature_node *next;
};

typedef struct {
    im_feature_node *feature_list;
    im_feature_node *feature_tail;
    im_hash_node *hash_table[IM_HASH_TABLE_SIZE];
    uint32_t total_count;
    uint32_t valid_count;
    uint32_t max_id;
    uint16_t **base_features;
    im_feature_data **feature_refs;
} im_feature_memory_manager;

typedef struct {
    int fd;
    char path[IM_MAX_FILE_PATH_LENGTH];
    im_feature_file_header file_header;
    bool is_writable;
    uint64_t create_timestamp;
    uint64_t update_timestamp;
} im_feature_file_handle;

#endif
