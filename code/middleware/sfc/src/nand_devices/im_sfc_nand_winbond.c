#include "im_sfc_nand_table.h"
#include "im_utils.h"

/*
 * Winbond SPI NAND table. Geometry comes from the legacy driver tables;
 * QE/ECC feature positions follow the common Winbond B0h layout and stay
 * placeholders until each part is verified on board.
 */
static const im_sfc_nand_flash_info_t s_winbond_table[] = {
    { .name = "W25N01GVZEIG", .id = 0xEFAA, .id_extra = 0x21U,
      .page_size = 2048U, .spare_size = 64U, .pages_per_block = 64U,
      .block_count = 1024U, .need_quad = true, .plane_select = false,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 10U, .t_shsl_write = 50U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0x30U, 4U }, .count = { 0U, 0U, 0U } } },
    { .name = "W25N02KVxxIR/U", .id = 0xEFAA, .id_extra = 0x22U,
      .page_size = 2048U, .spare_size = 128U, .pages_per_block = 64U,
      .block_count = 2048U, .need_quad = true, .plane_select = true,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 10U, .t_shsl_write = 50U,
      .die_select = 0U,
      .quad_enable = { 0xB0U, 0x01U, 0x01U },
      .ecc_enable = { 0xB0U, 0x10U, 0x10U },
      .ecc_layout = { .status = { 0xC0U, 0x30U, 4U }, .count = { 0U, 0U, 0U } } },
};

/**
 * @brief Match a Winbond SPI NAND chip by JEDEC ID.
 * @param mid Manufacturer ID byte.
 * @param did Device ID byte.
 * @param did_extra Third ID byte; an entry with id_extra 0xFF matches any.
 * @return Pointer to the matching chip descriptor, or NULL.
 */
const im_sfc_nand_flash_info_t *im_sfc_nand_table_winbond_match(uint8_t mid,
                                                                uint8_t did,
                                                                uint8_t did_extra) {
    uint32_t index;

    if (mid != 0xEFU) {
        return NULL;
    }
    for (index = 0U; index < IM_ARRAY_SIZE(s_winbond_table); index++) {
        if ((s_winbond_table[index].id == (((uint16_t)mid << 8) | (uint16_t)did)) &&
            ((s_winbond_table[index].id_extra == 0xFFU) ||
             (s_winbond_table[index].id_extra == did_extra))) {
            return &s_winbond_table[index];
        }
    }

    return NULL;
}
