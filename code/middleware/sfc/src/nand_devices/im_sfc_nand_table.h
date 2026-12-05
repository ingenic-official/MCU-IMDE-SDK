/**
 * @file im_sfc_nand_table.h
 * @brief Internal built-in NAND chip table registry.
 */
#ifndef IM_SFC_NAND_TABLE_H
#define IM_SFC_NAND_TABLE_H

#include "im_sfc_nand.h"

/** Vendor table lookup result: NULL when the vendor has no matching chip. */
typedef const im_sfc_nand_flash_info_t *(*im_sfc_nand_lookup_fn_t)(uint8_t mid,
                                                                   uint8_t did,
                                                                   uint8_t did_extra);

/** One vendor table registered into the unified lookup order. */
typedef struct {
    const char *vendor;           /**< Vendor name for debug output. */
    im_sfc_nand_lookup_fn_t match;  /**< Vendor lookup function. */
} im_sfc_nand_vendor_table_t;

const im_sfc_nand_flash_info_t *im_sfc_nand_table_ato_match(uint8_t mid, uint8_t did, uint8_t did_extra);
const im_sfc_nand_flash_info_t *im_sfc_nand_table_dosilicon_match(uint8_t mid, uint8_t did, uint8_t did_extra);
const im_sfc_nand_flash_info_t *im_sfc_nand_table_foresee_match(uint8_t mid, uint8_t did, uint8_t did_extra);
const im_sfc_nand_flash_info_t *im_sfc_nand_table_gd_match(uint8_t mid, uint8_t did, uint8_t did_extra);
const im_sfc_nand_flash_info_t *im_sfc_nand_table_winbond_match(uint8_t mid, uint8_t did, uint8_t did_extra);
const im_sfc_nand_flash_info_t *im_sfc_nand_table_xtx_match(uint8_t mid, uint8_t did, uint8_t did_extra);

#endif /* IM_SFC_NAND_TABLE_H */
