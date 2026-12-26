#include "nor_profile.h"
#include <stddef.h>
#include <string.h>

/* Compile the SPL table in its quad-read configuration. These private
 * definitions do not initialize hardware or replace the BootROM reader. */
#ifndef CONFIG_SFC_QUAD
#define CONFIG_SFC_QUAD 1
#endif
#include "spl_flash/sfc.h"
#include "spl_flash/sfc_nor.h"
#define COUNT (sizeof(jz_spi_support_table) / sizeof(jz_spi_support_table[0]))

/* Match SPL: later aliases never override the first entry for a JEDEC ID,
 * even when that first entry is outside the scanner's protocol subset. */
static const struct jz_spi_support *find_table_entry(uint32_t id)
{
    size_t i;
    for (i = 0U; i < COUNT; ++i) {
        if (jz_spi_support_table[i].id_manufactory == id) { return &jz_spi_support_table[i]; }
    }
    return NULL;
}

static int supported(const struct jz_spi_support *p)
{
    const struct spi_quad_mode *q = &p->quad_mode;
    return p->id_manufactory > 0U && p->id_manufactory < 0xffffffU &&
        memchr(p->name, 0, sizeof(p->name)) != NULL && p->name[0] != 0U &&
        /* Match the SPL read width. A four-byte profile may exceed the
         * three-byte window; actual reads are still bounded by its capacity. */
        p->size >= 0x220000U &&
        (p->addr_len == 4U ||
         (p->addr_len == 3U && p->size <= NS_ADDRESS_WINDOW_BYTES)) &&
        q->cmd_read == 0x6bU && q->dummy_byte == 8U && q->sfc_mode == 5U &&
        q->otp_ops_mode == 0U && q->RD_DATA_SIZE == 1U &&
        q->WD_DATA_SIZE >= 1U && q->WD_DATA_SIZE <= 4U &&
        ((q->RDSR_CMD == 0x35U && (q->RDSR_DATA == 2U || q->RDSR_DATA == 4U)) ||
         (q->RDSR_CMD == 5U && q->RDSR_DATA == 0x40U)) &&
        (q->WRSR_CMD == 1U || (q->WRSR_CMD == 0x31U && q->WD_DATA_SIZE == 1U));
}
int nor_scan_profiles_validate(void)
{
    const struct jz_spi_support *p;
    /* Auto mode validates the detected ID in nor_scan_profile_find(); an
     * unrelated duplicate must not prevent the scanner from starting. */
    if (NOR_PROFILE_JEDEC_ID == 0U) { return 0; }
    p = find_table_entry(NOR_PROFILE_JEDEC_ID);
    return p != NULL && supported(p) ? 0 : -1;
}
uint32_t nor_scan_profile_count(void)
{
    uint32_t count = 0U; size_t i;
    if (NOR_PROFILE_JEDEC_ID != 0U) { return nor_scan_profiles_validate() == 0 ? 1U : 0U; }
    for (i = 0U; i < COUNT; ++i) {
        const struct jz_spi_support *p = &jz_spi_support_table[i];
        if (find_table_entry(p->id_manufactory) == p && supported(p)) { ++count; }
    }
    return count;
}
bool nor_spl_table_has_id(uint32_t id)
{
    return find_table_entry(id) != NULL;
}
int nor_scan_profile_find(uint32_t id, ns_profile_t *profile,
                          uint32_t *rom_limit, const char **source)
{
    const struct jz_spi_support *p;
    const struct spi_quad_mode *q;
    int winbond, puya;
    if (profile == NULL || rom_limit == NULL || source == NULL) { return -1; }
    if (NOR_PROFILE_JEDEC_ID != 0U && id != NOR_PROFILE_JEDEC_ID) { return -1; }
    p = find_table_entry(id);
    if (p == NULL || !supported(p)) { return -1; }
    q = &p->quad_mode;
    winbond = id == 0xef4018U; puya = id == 0x852018U;
    (void)memset(profile, 0, sizeof(*profile));
    profile->name = (const char *)p->name; profile->jedec_id = id; profile->capacity_bytes = p->size;
    profile->address_bytes = p->addr_len; profile->command = q->cmd_read;
    profile->dummy_cycles = q->dummy_byte; profile->transfer_mode = q->sfc_mode;
    profile->qe_read_cmd = q->RDSR_CMD; profile->qe_mask = q->RDSR_DATA;
    profile->qe_write_cmd = q->WRSR_CMD;
    profile->qe_read_bytes = q->RD_DATA_SIZE;
    profile->qe_write_bytes = q->WD_DATA_SIZE;
    profile->qe_write_value = q->WRSR_DATA;
    profile->max_sclk_hz = winbond || puya ? 133000000U : 0U;
    *rom_limit = winbond ? 50000000U : puya ? 80000000U : 0U;
    *source = winbond ? "SPL_NOR_TABLE_AND_W25Q128JV_DATASHEET" :
              puya ? "SPL_NOR_TABLE_AND_PY25Q128HA_DATASHEET" : "SPL_NOR_TABLE_LIMITS_UNVERIFIED";
    return 0;
}
