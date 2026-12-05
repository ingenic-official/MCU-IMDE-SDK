#include "im_sfc_nand_table.h"
#include "im_utils.h"

/*
 * GigaDevice SPI NAND table. Geometry comes from the legacy driver tables;
 * QE/ECC feature bit positions come from the GD5F1GQ5xExxG datasheet
 * (QE=B0[0], ECC_EN=B0[4], ECCS=C0[5:4], ECCSE=F0[5:4]) and are reused as
 * placeholders for the older parts until each is verified on board.
 * TODO(verify): third ID bytes and feature bits of the Q4/M7 parts.
 */
static const im_sfc_nand_flash_info_t s_gd_table[] = {
    { .name = "GD5F1GQ4UB", .id = 0xC8D1, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 128U, .pages_per_block = 64U,
      .block_count = 1024U, .need_quad = true, .plane_select = false,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 20U, .t_shsl_write = 20U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0x30U, 4U },
                      .count = { 0xF0U, 0x30U, 4U } } },
    { .name = "GD5F2GQ4UB", .id = 0xC8D2, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 128U, .pages_per_block = 64U,
      .block_count = 2048U, .need_quad = true, .plane_select = false,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 20U, .t_shsl_write = 20U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0x30U, 4U },
                      .count = { 0xF0U, 0x30U, 4U } } },
    { .name = "GD5F4GQ4UB", .id = 0xC8D4, .id_extra = 0xFF,
      .page_size = 4096U, .spare_size = 256U, .pages_per_block = 64U,
      .block_count = 2048U, .need_quad = true, .plane_select = false,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 20U, .t_shsl_write = 20U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0x30U, 4U },
                      .count = { 0xF0U, 0x30U, 4U } } },
    { .name = "GD5F1GQ4UC", .id = 0xC8B1, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 128U, .pages_per_block = 64U,
      .block_count = 1024U, .need_quad = true, .plane_select = false,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 20U, .t_shsl_write = 20U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0x30U, 4U },
                      .count = { 0xF0U, 0x30U, 4U } } },
    { .name = "GD5F2GQ4UC", .id = 0xC8B2, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 128U, .pages_per_block = 64U,
      .block_count = 2048U, .need_quad = true, .plane_select = false,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 20U, .t_shsl_write = 20U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0x30U, 4U },
                      .count = { 0xF0U, 0x30U, 4U } } },
    { .name = "GD5F4GQ4UC", .id = 0xC8B4, .id_extra = 0xFF,
      .page_size = 4096U, .spare_size = 256U, .pages_per_block = 64U,
      .block_count = 2048U, .need_quad = true, .plane_select = false,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 20U, .t_shsl_write = 20U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0x30U, 4U },
                      .count = { 0xF0U, 0x30U, 4U } } },
    { .name = "GD5F1GQ4RF", .id = 0xC8A1, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 64U, .pages_per_block = 64U,
      .block_count = 1024U, .need_quad = true, .plane_select = false,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 20U, .t_shsl_write = 20U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0x30U, 4U },
                      .count = { 0xF0U, 0x30U, 4U } } },
    { .name = "GD5F1GQ5UE", .id = 0xC851, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 128U, .pages_per_block = 64U,
      .block_count = 1024U, .need_quad = true, .plane_select = false,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 20U, .t_shsl_write = 20U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0x30U, 4U },
                      .count = { 0xF0U, 0x30U, 4U } } },
    { .name = "GD5F1GQ5RE", .id = 0xC841, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 128U, .pages_per_block = 64U,
      .block_count = 1024U, .need_quad = true, .plane_select = false,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 20U, .t_shsl_write = 20U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0x30U, 4U },
                      .count = { 0xF0U, 0x30U, 4U } } },
    { .name = "GD5F2GQ5UE", .id = 0xC852, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 128U, .pages_per_block = 64U,
      .block_count = 2048U, .need_quad = true, .plane_select = false,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 20U, .t_shsl_write = 20U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0x30U, 4U },
                      .count = { 0xF0U, 0x30U, 4U } } },
    { .name = "GD5F4GQ6UE", .id = 0xC855, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 128U, .pages_per_block = 64U,
      .block_count = 4096U, .need_quad = true, .plane_select = false,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 20U, .t_shsl_write = 20U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0x30U, 4U },
                      .count = { 0xF0U, 0x30U, 4U } } },
    { .name = "GD5F2GQ5UF", .id = 0xC861, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 128U, .pages_per_block = 64U,
      .block_count = 2048U, .need_quad = true, .plane_select = false,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 20U, .t_shsl_write = 20U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0x30U, 4U },
                      .count = { 0xF0U, 0x30U, 4U } } },
    { .name = "GD5F2GM7UE", .id = 0xC892, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 128U, .pages_per_block = 64U,
      .block_count = 2048U, .need_quad = true, .plane_select = false,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 20U, .t_shsl_write = 20U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0x30U, 4U },
                      .count = { 0xF0U, 0x30U, 4U } } },
    { .name = "GD5F1GM7UE", .id = 0xC891, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 128U, .pages_per_block = 64U,
      .block_count = 1024U, .need_quad = true, .plane_select = false,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 20U, .t_shsl_write = 20U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0x30U, 4U },
                      .count = { 0xF0U, 0x30U, 4U } } },
};

/**
 * @brief Match a GigaDevice SPI NAND chip by JEDEC ID.
 * @param mid Manufacturer ID byte.
 * @param did Device ID byte.
 * @param did_extra Third ID byte; an entry with id_extra 0xFF matches any.
 * @return Pointer to the matching chip descriptor, or NULL.
 */
const im_sfc_nand_flash_info_t *im_sfc_nand_table_gd_match(uint8_t mid, uint8_t did, uint8_t did_extra) {
    uint32_t index;
    uint16_t key;

    if (mid != 0xC8U) {
        return NULL;
    }
    key = (uint16_t)((uint16_t)mid << 8) | (uint16_t)did;
    for (index = 0U; index < IM_ARRAY_SIZE(s_gd_table); index++) {
        if ((s_gd_table[index].id == key) &&
            ((s_gd_table[index].id_extra == 0xFFU) ||
             (s_gd_table[index].id_extra == did_extra))) {
            return &s_gd_table[index];
        }
    }

    return NULL;
}
