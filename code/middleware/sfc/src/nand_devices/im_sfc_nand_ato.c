#include "im_sfc_nand_table.h"
#include "im_utils.h"

/*
 * ATO SPI NAND table. Geometry comes from the legacy driver table.
 * The ATO25D1GA datasheet has no QE/ECC_EN bit in B0h and no ECC status
 * field in C0h, so the feature and ECC descriptors stay zeroed until the
 * quad/ECC behavior is verified on board.
 */
static const im_sfc_nand_flash_info_t s_ato_table[] = {
    { .name = "ATO25D1GA", .id = 0x9B12, .id_extra = 0xFF,
      .page_size = 2048U, .spare_size = 64U, .pages_per_block = 64U,
      .block_count = 1024U, .need_quad = true, .plane_select = false,
      .t_hold = 5U, .t_setup = 5U, .t_shsl_read = 30U, .t_shsl_write = 30U,
      .die_select = 0U,
      .quad_enable = { 0U, 0U, 0U },
      .ecc_enable = { 0U, 0U, 0U },
      .ecc_layout = { .status = { 0U, 0U, 0U }, .count = { 0U, 0U, 0U } } },
};

/**
 * @brief Match an ATO SPI NAND chip by JEDEC ID.
 * @param mid Manufacturer ID byte.
 * @param did Device ID byte.
 * @param did_extra Third ID byte; an entry with id_extra 0xFF matches any.
 * @return Pointer to the matching chip descriptor, or NULL.
 */
const im_sfc_nand_flash_info_t *im_sfc_nand_table_ato_match(uint8_t mid,
                                                            uint8_t did,
                                                            uint8_t did_extra) {
    uint32_t index;

    if (mid != 0x9BU) {
        return NULL;
    }
    for (index = 0U; index < IM_ARRAY_SIZE(s_ato_table); index++) {
        if ((s_ato_table[index].id == (((uint16_t)mid << 8) | (uint16_t)did)) &&
            ((s_ato_table[index].id_extra == 0xFFU) ||
             (s_ato_table[index].id_extra == did_extra))) {
            return &s_ato_table[index];
        }
    }

    return NULL;
}
