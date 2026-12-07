/**
 * @file efuse_types.h
 * @brief Public EFUSE logical segment type definitions.
 */
#ifndef EFUSE_TYPES_H
#define EFUSE_TYPES_H

#ifdef __cplusplus
extern "C" {
#endif

enum segment_id {
    CHIP_ID = 0,
    PROT,
    SPECIAL,
    PROT_BK,
    RETENT,
    SCBOOT,
    OS_KEY,
    USER_KEY,
    SCBOOT_BK,
    SEGMENT_ID_COUNT,
};

#ifdef __cplusplus
}
#endif

#endif /* EFUSE_TYPES_H */
