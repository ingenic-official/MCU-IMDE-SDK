#include "im_sfc_nand_table.h"
#include "im_utils.h"

/*
 * Dosilicon SPI NAND table. Geometry comes from the legacy driver tables;
 * QE/ECC bit positions come from the DS35X1GAXXX datasheet (QE=B0[0],
 * ECC_EN=B0[4], ECCS=C0[5:4]) and are reused as placeholders for the older
 * parts until each is verified on board.
 */
static const im_sfc_nand_flash_info_t s_ds_table[] = {
    { .name = "DS35X1GAXXX", .id = 0xE571, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 128U, .pages_per_block = 64U,
      .block_count = 1024U, .need_quad = true, .plane_select = true,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 100U, .t_shsl_write = 100U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0x30U, 4U }, .count = { 0U, 0U, 0U } } },
    { .name = "DS35M1GAXXX-1V8", .id = 0xE521, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 128U, .pages_per_block = 64U,
      .block_count = 1024U, .need_quad = true, .plane_select = true,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 100U, .t_shsl_write = 100U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0x30U, 4U }, .count = { 0U, 0U, 0U } } },
    { .name = "DS35Q2GAXXX", .id = 0xE572, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 64U, .pages_per_block = 64U,
      .block_count = 2048U, .need_quad = true, .plane_select = true,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 100U, .t_shsl_write = 100U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0x30U, 4U }, .count = { 0U, 0U, 0U } } },
    { .name = "DS35Q2GAXXX-1V8", .id = 0xE522, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 64U, .pages_per_block = 64U,
      .block_count = 2048U, .need_quad = true, .plane_select = true,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 100U, .t_shsl_write = 100U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0x30U, 4U }, .count = { 0U, 0U, 0U } } },
    { .name = "DS35Q2GBXXX", .id = 0xE5F2, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 128U, .pages_per_block = 64U,
      .block_count = 2048U, .need_quad = true, .plane_select = true,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 100U, .t_shsl_write = 100U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0x70U, 4U }, .count = { 0U, 0U, 0U } } },
    { .name = "DS35X1GBXXX", .id = 0xE5F1, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 128U, .pages_per_block = 64U,
      .block_count = 1024U, .need_quad = true, .plane_select = true,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 100U, .t_shsl_write = 100U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0x70U, 4U }, .count = { 0U, 0U, 0U } } },
};

/**
 * @brief Match a Dosilicon SPI NAND chip by JEDEC ID.
 * @param mid Manufacturer ID byte.
 * @param did Device ID byte.
 * @param did_extra Third ID byte; an entry with id_extra 0xFF matches any.
 * @return Pointer to the matching chip descriptor, or NULL.
 */
const im_sfc_nand_flash_info_t *im_sfc_nand_table_dosilicon_match(uint8_t mid, uint8_t did, uint8_t did_extra) {
    uint32_t index;
    uint16_t key;

    if (mid != 0xE5U) {
        return NULL;
    }
    key = (uint16_t)((uint16_t)mid << 8) | (uint16_t)did;
    for (index = 0U; index < IM_ARRAY_SIZE(s_ds_table); index++) {
        if ((s_ds_table[index].id == key) &&
            ((s_ds_table[index].id_extra == 0xFFU) ||
             (s_ds_table[index].id_extra == did_extra))) {
            return &s_ds_table[index];
        }
    }

    return NULL;
}
