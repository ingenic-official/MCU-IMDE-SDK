#include "im_sfc_nand_table.h"
#include "im_utils.h"

/*
 * XTX SPI NAND table. The 0x0B parts follow the XT26G01C datasheet
 * (QE=B0[0], ECC_EN=B0[4], ECCS=C0[7:4]); geometry of the 0x0B parts comes
 * from the legacy tables. The 0xA1 legacy parts keep the legacy geometry and
 * ECC layout (C0[5:4]) as placeholders until re-verified.
 */
static const im_sfc_nand_flash_info_t s_xtx_table[] = {
    { .name = "XT26G01C", .id = 0x0B11, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 128U, .pages_per_block = 64U,
      .block_count = 1024U, .need_quad = true, .plane_select = false,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 20U, .t_shsl_write = 20U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0xF0U, 4U }, .count = { 0U, 0U, 0U } } },
    { .name = "XT26G02C", .id = 0x0B12, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 128U, .pages_per_block = 64U,
      .block_count = 2048U, .need_quad = true, .plane_select = false,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 20U, .t_shsl_write = 20U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0xF0U, 4U }, .count = { 0U, 0U, 0U } } },
    { .name = "XT26G01A", .id = 0x0BE1, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 64U, .pages_per_block = 64U,
      .block_count = 1024U, .need_quad = true, .plane_select = false,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 20U, .t_shsl_write = 20U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0xF0U, 4U }, .count = { 0U, 0U, 0U } } },
    { .name = "XT26G02B", .id = 0x0BF2, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 64U, .pages_per_block = 64U,
      .block_count = 2048U, .need_quad = true, .plane_select = false,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 20U, .t_shsl_write = 20U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0xF0U, 4U }, .count = { 0U, 0U, 0U } } },
    { .name = "PN26G01AW", .id = 0xA1E1, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 128U, .pages_per_block = 64U,
      .block_count = 1024U, .need_quad = true, .plane_select = false,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 20U, .t_shsl_write = 20U,
      .die_select = 0U,
      .quad_enable = { 0U, 0U, 0U },
      .ecc_enable = { 0U, 0U, 0U },
      .ecc_layout = { .status = { 0xC0U, 0x30U, 4U }, .count = { 0U, 0U, 0U } } },
    { .name = "PN26G02AW", .id = 0xA1E2, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 128U, .pages_per_block = 64U,
      .block_count = 2048U, .need_quad = true, .plane_select = false,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 20U, .t_shsl_write = 20U,
      .die_select = 0U,
      .quad_enable = { 0U, 0U, 0U },
      .ecc_enable = { 0U, 0U, 0U },
      .ecc_layout = { .status = { 0xC0U, 0x30U, 4U }, .count = { 0U, 0U, 0U } } },
    { .name = "PN26Q01AW", .id = 0xA1C1, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 128U, .pages_per_block = 64U,
      .block_count = 1024U, .need_quad = true, .plane_select = false,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 20U, .t_shsl_write = 20U,
      .die_select = 0U,
      .quad_enable = { 0U, 0U, 0U },
      .ecc_enable = { 0U, 0U, 0U },
      .ecc_layout = { .status = { 0xC0U, 0x30U, 4U }, .count = { 0U, 0U, 0U } } },
};

/**
 * @brief Match a XTX SPI NAND chip by JEDEC ID.
 * @param mid Manufacturer ID byte.
 * @param did Device ID byte.
 * @param did_extra Third ID byte; an entry with id_extra 0xFF matches any.
 * @return Pointer to the matching chip descriptor, or NULL.
 */
const im_sfc_nand_flash_info_t *im_sfc_nand_table_xtx_match(uint8_t mid, uint8_t did, uint8_t did_extra) {
    uint32_t index;
    uint16_t key;

    if ((mid != 0x0BU) && (mid != 0xA1U)) {
        return NULL;
    }
    key = (uint16_t)((uint16_t)mid << 8) | (uint16_t)did;
    for (index = 0U; index < IM_ARRAY_SIZE(s_xtx_table); index++) {
        if ((s_xtx_table[index].id == key) &&
            ((s_xtx_table[index].id_extra == 0xFFU) ||
             (s_xtx_table[index].id_extra == did_extra))) {
            return &s_xtx_table[index];
        }
    }

    return NULL;
}
