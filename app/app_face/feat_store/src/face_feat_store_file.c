#include "face_feat_store_file.h"
#include <stddef.h>
#include <string.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include "face_feat_store_internal.h"
#include "im_log.h"
#include <stdio.h>


#define IM_FACE_FEAT_VERSION 0x04

// -------------------------- Internal helper functions --------------------------
// Open the file automatically (use the handle path if not open yet)
bool im_feature_file_auto_open(im_feature_file_handle* handle) {
    if (handle == NULL || handle->path[0] == '\0') {
        IM_LOGE("param error!\n");
        return false;
    }

    // Return directly if already open
    if (handle->fd >= 0) {
        return true;
    }

    // Try opening in read-write mode if not open
    return im_feature_file_open(handle->path, false, handle);
}

// Update max_id in the file header and write it to disk
bool im_feature_update_max_id(im_feature_file_handle* handle, uint32_t new_max_id) {
    if (handle == NULL || !handle->is_writable || handle->fd < 0) {
        IM_LOGE("param error!\n");
        return false;
    }

    // Save the current file pointer position
    off_t current_pos = lseek(handle->fd, 0, SEEK_CUR);
    if (current_pos < 0) {
        return false;
    }

    // Update max_id in memory
    handle->file_header.max_id = new_max_id;

#ifdef ENABLE_CRC_CHECK
    // Recalculate the file header CRC32
    handle->file_header.file_header_crc32 = im_crc32_calculate(
        &handle->file_header,
        offsetof(im_feature_file_header, file_header_crc32)
    );
#endif

    // Write the updated file header
    if (lseek(handle->fd, 0, SEEK_SET) < 0) {
        return false;
    }

    ssize_t write_len = write(handle->fd, &handle->file_header, sizeof(im_feature_file_header));
    if (write_len != sizeof(im_feature_file_header)) {
        return false;
    }

    // Restore the file pointer position
    lseek(handle->fd, current_pos, SEEK_SET);
    return true;
}

// -------------------------- CRC check implementation --------------------------
#ifdef ENABLE_CRC_CHECK
uint32_t im_crc32_calculate(const void* data, size_t length) {
    if (data == NULL || length == 0) return 0;

    static uint32_t crc_table[256] = {0};
    if (crc_table[1] == 0) { // Initialize the CRC table (first call only)
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t crc = i;
            for (int j = 0; j < 8; j++) {
                crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320 : 0);
            }
            crc_table[i] = crc;
        }
    }

    uint32_t crc = 0xFFFFFFFF;
    const uint8_t* bytes = (const uint8_t*)data;
    for (size_t i = 0; i < length; i++) {
        crc = (crc >> 8) ^ crc_table[(crc & 0xFF) ^ bytes[i]];
    }
    return ~crc;
}
#endif

// -------------------------- Image path operations --------------------------
#if IM_ENABLE_IMAGE_PATH
bool im_feature_set_image_path(im_feature_data* feature, const char* image_path) {
    if (feature == NULL || image_path == NULL) return false;
    strncpy(feature->header.image_path, image_path, IM_MAX_IMAGE_PATH_LENGTH - 1);
    feature->header.image_path[IM_MAX_IMAGE_PATH_LENGTH - 1] = '\0';
    return true;
}

const char* im_feature_get_image_path(const im_feature_data* feature) {
    if (feature == NULL || feature->header.image_path[0] == '\0') return NULL;
    return feature->header.image_path;
}
#endif

// -------------------------- File operations --------------------------
bool im_feature_file_create(const char* path, im_feature_file_handle* handle) {
    if (path == NULL || handle == NULL || strlen(path) >= IM_MAX_FILE_PATH_LENGTH) {
        IM_LOGE("param error!\n");
        return false;
    }

    // Check whether the file already exists
    struct stat file_stat;
    if (stat(path, &file_stat) == 0) {
        return false; // The file already exists
    }

    // Create the file (O_EXCL guarantees the file does not exist)
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, S_IRUSR | S_IWUSR | S_IRGRP);
    if (fd < 0) {
        IM_LOGE("open file! path:%s \n", path);
        return false;
    }

    // Initialize the file header (max_id initialized to 0)
    memset(&handle->file_header, 0, sizeof(im_feature_file_header));
    handle->file_header.protocol_version[0] = 0x01; // v1.0.0
    handle->file_header.feature_version[0] = IM_FACE_FEAT_VERSION;  // v3.0
    handle->file_header.total_feature_count = 0;
    handle->file_header.valid_feature_count = 0;
    handle->file_header.max_id = 0; // Initial max_id is 0

#ifdef ENABLE_CRC_CHECK
    handle->file_header.file_header_crc32 = im_crc32_calculate(
        &handle->file_header,
        offsetof(im_feature_file_header, file_header_crc32)
    );
#endif

    // Write the file header
    ssize_t write_len = write(fd, &handle->file_header, sizeof(im_feature_file_header));
    if (write_len != sizeof(im_feature_file_header)) {
        close(fd);
        unlink(path);
        return false;
    }

    // Initialize the handle
    handle->fd = fd;
    strncpy(handle->path, path, IM_MAX_FILE_PATH_LENGTH - 1);
    handle->path[IM_MAX_FILE_PATH_LENGTH - 1] = '\0';
    handle->is_writable = true;
    handle->create_timestamp = (uint64_t)time(NULL) * 1000;
    handle->update_timestamp = handle->create_timestamp;

    return true;
}

bool im_feature_file_open(const char* path, bool read_only, im_feature_file_handle* handle) {
    if (path == NULL || handle == NULL || strlen(path) >= IM_MAX_FILE_PATH_LENGTH) {
        IM_LOGE("param error! \n");
        return false;
    }

    // Check whether the file exists
    struct stat file_stat;
    if (stat(path, &file_stat) != 0) {
        IM_LOGE("file not find!, path:%s \n", path);
        return false;
    }

    // Open the file
    int open_flags = O_RDONLY;
    if (!read_only) {
        open_flags = O_RDWR;
    }

    int fd = open(path, open_flags);
    if (fd < 0) {
        IM_LOGE("open file fail!  file:%s \n", path);
        return false;
    }

    // Read the file header
    ssize_t read_len = read(fd, &handle->file_header, sizeof(im_feature_file_header));
    if (read_len != sizeof(im_feature_file_header)) {
        IM_LOGE("header read_len:%ld expected:%lu", (long)read_len,
                (unsigned long)sizeof(im_feature_file_header));
        close(fd);
        return false;
    }

    // Verify the feature version
    if (handle->file_header.feature_version[0] != IM_FACE_FEAT_VERSION) {
        close(fd);
        IM_LOGE("unsupported feature version! \n");
        return false;
    }

#ifdef ENABLE_CRC_CHECK
    // Verify the file header CRC
    uint32_t calc_crc = im_crc32_calculate(
        &handle->file_header,
        offsetof(im_feature_file_header, file_header_crc32)
    );
    if (calc_crc != handle->file_header.file_header_crc32) {
        close(fd);
        return false;
    }
#endif

    // Initialize the handle
    handle->fd = fd;
    strncpy(handle->path, path, IM_MAX_FILE_PATH_LENGTH - 1);
    handle->path[IM_MAX_FILE_PATH_LENGTH - 1] = '\0';
    handle->is_writable = !read_only;
    handle->create_timestamp = (uint64_t)file_stat.st_ctime * 1000;
    handle->update_timestamp = (uint64_t)file_stat.st_mtime * 1000;

    return true;
}

bool im_feature_file_close(im_feature_file_handle* handle) {
    if (handle == NULL || handle->fd < 0) {
        IM_LOGE("param error! \n");
        return false;
    }

    close(handle->fd);
    handle->fd = -1;
    handle->is_writable = false;
    return true;
}

bool im_feature_file_add(im_feature_file_handle* handle, const im_feature_data* feature) {
    if (handle == NULL || feature == NULL || !handle->is_writable || handle->fd < 0) {
        IM_LOGE("param error! \n");
        return false;
    }

    // Move to the end of the file
    off_t file_size = lseek(handle->fd, 0, SEEK_END);
    if (file_size < (off_t)sizeof(im_feature_file_header)) {
        IM_LOGE("lseek error! \n");
        return false;
    }

#ifdef ENABLE_CRC_CHECK
    // Calculate the feature CRC
    im_feature_data temp_feat = *feature;
    temp_feat.header.feature_crc32 = im_crc32_calculate(&temp_feat, sizeof(im_feature_data));
    if (write(handle->fd, &temp_feat, sizeof(im_feature_data)) != sizeof(im_feature_data)) {
        IM_LOGE("write error! \n");
        return false;
    }
#else
    if (write(handle->fd, feature, sizeof(im_feature_data)) != sizeof(im_feature_data)) {
        IM_LOGE("write error! \n");
        return false;
    }
#endif

    // Update the file header counters
    handle->file_header.total_feature_count++;
    if (feature->header.valid) {
        handle->file_header.valid_feature_count++;
    }

#ifdef ENABLE_CRC_CHECK
    handle->file_header.file_header_crc32 = im_crc32_calculate(
        &handle->file_header,
        offsetof(im_feature_file_header, file_header_crc32)
    );
#endif

    // Write back the file header
    lseek(handle->fd, 0, SEEK_SET);
    if (write(handle->fd, &handle->file_header, sizeof(im_feature_file_header)) != sizeof(im_feature_file_header)) {
        IM_LOGE("write error! \n");
        return false;
    }

    // Restore the file pointer
    lseek(handle->fd, file_size + sizeof(im_feature_data), SEEK_SET);
    handle->update_timestamp = (uint64_t)time(NULL) * 1000;

    return true;
}

bool im_feature_file_update(im_feature_file_handle* handle, const im_feature_data* feature) {
    if (handle == NULL || feature == NULL || !handle->is_writable || handle->fd < 0) {
        IM_LOGE("param error! \n");
        return false;
    }

    // Locate the target feature
    off_t feat_offset = sizeof(im_feature_file_header);
    lseek(handle->fd, feat_offset, SEEK_SET);

    im_feature_data temp_feat;
    bool found = false;
    uint32_t old_valid = 0;
    for (uint32_t i = 0; i < handle->file_header.total_feature_count; i++) {
        if (read(handle->fd, &temp_feat, sizeof(im_feature_data)) != sizeof(im_feature_data)) {
            return false;
        }

        if (temp_feat.header.id == feature->header.id) {
            old_valid = temp_feat.header.valid;
            found = true;
            break;
        }
        feat_offset += sizeof(im_feature_data);
    }

    if (!found) {
        IM_LOGE("not find! \n");
        return false;
    }

#ifdef ENABLE_CRC_CHECK
    // Update the feature CRC
    im_feature_data new_feat = *feature;
    new_feat.header.feature_crc32 = im_crc32_calculate(&new_feat, sizeof(im_feature_data));
    lseek(handle->fd, feat_offset, SEEK_SET);
    if (write(handle->fd, &new_feat, sizeof(im_feature_data)) != sizeof(im_feature_data)) {
        IM_LOGE("write error! \n");
        return false;
    }
#else
    lseek(handle->fd, feat_offset, SEEK_SET);
    if (write(handle->fd, feature, sizeof(im_feature_data)) != sizeof(im_feature_data)) {
        IM_LOGE("write error! \n");
        return false;
    }
#endif

    // Update the valid count (only when validity changes)
    if (old_valid != feature->header.valid) {
        handle->file_header.valid_feature_count += (feature->header.valid ? 1 : -1);
    }

#ifdef ENABLE_CRC_CHECK
    handle->file_header.file_header_crc32 = im_crc32_calculate(
        &handle->file_header,
        offsetof(im_feature_file_header, file_header_crc32)
    );
#endif

    // Write back the file header
    lseek(handle->fd, 0, SEEK_SET);
    if (write(handle->fd, &handle->file_header, sizeof(im_feature_file_header)) != sizeof(im_feature_file_header)) {
        IM_LOGE("write error! \n");
        return false;
    }

    handle->update_timestamp = (uint64_t)time(NULL) * 1000;
    return true;
}

bool im_feature_file_delete_by_id(im_feature_file_handle* handle, uint32_t target_id) {
    if (handle == NULL || !handle->is_writable || handle->fd < 0) {
        IM_LOGE("param error! \n");
        return false;
    }

    // Locate the target feature
    off_t feat_offset = sizeof(im_feature_file_header);
    lseek(handle->fd, feat_offset, SEEK_SET);

    im_feature_data temp_feat;
    bool found = false;
    for (uint32_t i = 0; i < handle->file_header.total_feature_count; i++) {
        if (read(handle->fd, &temp_feat, sizeof(im_feature_data)) != sizeof(im_feature_data)) {
            IM_LOGE("read error! \n");
            return false;
        }

        if (temp_feat.header.id == target_id) {
            found = true;
            break;
        }
        feat_offset += sizeof(im_feature_data);
    }

    if (!found) {
        IM_LOGE("not find! \n");
        return false;
    }

    // Logical delete (mark as invalid)
    if (temp_feat.header.valid) {
        temp_feat.header.valid = 0;

#ifdef ENABLE_CRC_CHECK
        temp_feat.header.feature_crc32 = im_crc32_calculate(&temp_feat, sizeof(im_feature_data));
#endif

        lseek(handle->fd, feat_offset, SEEK_SET);
        if (write(handle->fd, &temp_feat, sizeof(im_feature_data)) != sizeof(im_feature_data)) {
            IM_LOGE("write error! \n");
            return false;
        }

        // Update the file header
        handle->file_header.valid_feature_count--;
#ifdef ENABLE_CRC_CHECK
        handle->file_header.file_header_crc32 = im_crc32_calculate(
            &handle->file_header,
            offsetof(im_feature_file_header, file_header_crc32)
        );
#endif

        lseek(handle->fd, 0, SEEK_SET);
        if (write(handle->fd, &handle->file_header, sizeof(im_feature_file_header)) != sizeof(im_feature_file_header)) {
            IM_LOGE("write error! \n");
            return false;
        }

        handle->update_timestamp = (uint64_t)time(NULL) * 1000;
    }

    return true;
}

bool im_feature_file_find_by_id(im_feature_file_handle* handle, uint32_t target_id, im_feature_data* out_feature) {
    if (handle == NULL || out_feature == NULL || handle->fd < 0) {
        return false;
    }

    lseek(handle->fd, sizeof(im_feature_file_header), SEEK_SET);
    im_feature_data temp_feat;

    for (uint32_t i = 0; i < handle->file_header.total_feature_count; i++) {
        if (read(handle->fd, &temp_feat, sizeof(im_feature_data)) != sizeof(im_feature_data)) {
            return false;
        }

        if (temp_feat.header.id == target_id) {
#ifdef ENABLE_CRC_CHECK
            uint32_t calc_crc = im_crc32_calculate(&temp_feat, sizeof(im_feature_data));
            if (calc_crc != temp_feat.header.feature_crc32) {
                return false;
            }
#endif
            *out_feature = temp_feat;
            return true;
        }
    }

    return false;
}
