#include "nand_identity.h"
#include <stddef.h>
#include <string.h>

#include "spl_flash/sfc_nand.h"

const nand_spl_flash_t *nand_spl_flash_find(uint8_t mid, uint8_t did)
{
    static nand_spl_flash_t selected;
    size_t i;
    for (i = 0U; i < sizeof(nand_support_table) / sizeof(nand_support_table[0]); ++i) {
        const struct jz_spi_nand_support *p = &nand_support_table[i];
        uint32_t j, errors = 0U;
        if (p->id_manufactory != mid || p->device_id != did) { continue; }
        /* Retain first-match semantics, including duplicate IDs in SPL. */
        if (p->page_size != 2048U || p->addr_len != 2U || p->bit_counts == 0U ||
            p->bit_counts > 3U || p->ecc_bit + p->bit_counts > 8U ||
            p->eccstat_count > sizeof(p->eccerrstatus)) { return NULL; }
        for (j = 0U; j < p->eccstat_count; ++j) {
            if (p->eccerrstatus[j] >= (1U << p->bit_counts)) { return NULL; }
            errors |= 1U << p->eccerrstatus[j];
        }
        selected = (nand_spl_flash_t){(const char *)p->name,
            (uint16_t)(((uint16_t)mid << 8U) | did), p->page_size, 64U,
            p->addr_len, p->ecc_bit, p->bit_counts, (uint8_t)errors};
        return &selected;
    }
    return NULL;
}
bool nand_id_known(uint8_t mid, uint8_t did)
{ return nand_spl_flash_find(mid, did) != NULL; }

bool nand_spl_flash_contains(uint8_t mid, uint8_t did)
{
    size_t i;
    for (i = 0U; i < sizeof(nand_support_table) / sizeof(nand_support_table[0]); ++i) {
        if (nand_support_table[i].id_manufactory == mid &&
            nand_support_table[i].device_id == did) { return true; }
    }
    return false;
}

static bool valid_unknown_id(uint32_t word)
{
    uint8_t mid = (uint8_t)word, did = (uint8_t)(word >> 8U);
    return mid != 0U && mid != 0xffU && did != 0U && did != 0xffU;
}

int nand_id_probe(nand_id_read_fn read, void *context, nand_id_trace_t *trace)
{
    uint32_t width, candidate = 0U;
    uint8_t candidate_width = 0U;
    bool have_candidate = false, unstable = false, ambiguous = false;
    if (read == NULL || trace == NULL) { return NAND_ID_ARGUMENT; }
    (void)memset(trace, 0, sizeof(*trace));
    for (width = 0U; width < 2U; ++width) {
        uint32_t word = 0U;
        trace->errors[width] = read(context, (uint8_t)width, &word);
        trace->raw[width] = word;
        ++trace->attempts;
        if (trace->errors[width] != 0) { continue; }
        if (nand_id_known((uint8_t)word, (uint8_t)(word >> 8U))) {
            trace->word = word;
            trace->address_width = (uint8_t)width;
            return NAND_ID_OK;
        }
    }
    /* Probe both original address formats before adding unknown-ID reads, so
     * successful known-device initialization retains its original sequence. */
    for (width = 0U; width < 2U; ++width) {
        uint32_t word = trace->raw[width];
        if (trace->errors[width] != 0) { continue; }
        /* An existing but unusable SPL entry is rejected by the caller; do
         * not disguise it as an unlisted device with generic parameters. */
        if (nand_spl_flash_contains((uint8_t)word, (uint8_t)(word >> 8U))) {
            trace->word = word;
            trace->address_width = (uint8_t)width;
            return NAND_ID_UNKNOWN;
        }
    }
    for (width = 0U; width < 2U; ++width) {
        uint32_t word = trace->raw[width];
        if (trace->errors[width] != 0) { continue; }
        if (valid_unknown_id(word)) {
            uint32_t repeat = 0U;
            int error = read(context, (uint8_t)width, &repeat);
            ++trace->attempts;
            if (error != 0 || (word & 0xffffffU) != (repeat & 0xffffffU)) {
                trace->errors[width] = error;
                unstable = true;
                continue;
            }
            if (have_candidate && candidate != (word & 0xffffffU)) { ambiguous = true; }
            if (!have_candidate) {
                candidate = word & 0xffffffU;
                candidate_width = (uint8_t)width;
                have_candidate = true;
            }
        }
    }
    if (!have_candidate || unstable || ambiguous) { return NAND_ID_IO; }
    trace->word = candidate;
    trace->address_width = candidate_width;
    return NAND_ID_UNKNOWN;
}
