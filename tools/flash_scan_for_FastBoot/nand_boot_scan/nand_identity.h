#ifndef NAND_ROM_IDENTITY_H
#define NAND_ROM_IDENTITY_H
#include <stdbool.h>
#include <stdint.h>

/* Read three ID bytes into a full, aligned word: the SFC CPU receiver may
 * write an entire word even for a three-byte transfer. Return zero on success. */
typedef int (*nand_id_read_fn)(void *context, uint8_t address_width, uint32_t *word);
enum nand_id_result { NAND_ID_OK, NAND_ID_UNKNOWN, NAND_ID_IO, NAND_ID_ARGUMENT };
typedef struct {
    uint32_t raw[2];
    int errors[2];
    uint32_t attempts;
    uint32_t word;
    uint8_t address_width;
} nand_id_trace_t;

typedef struct {
    const char *name;
    uint16_t id;
    uint32_t page_size, pages_per_block;
    uint8_t addr_len, ecc_shift, ecc_width, ecc_error_mask;
} nand_spl_flash_t;
/* Same first matching ID and ECC descriptor as the bundled SPL table. The
 * 64-page/block layout is required by SPL fast boot; capacity is not inferred. */
const nand_spl_flash_t *nand_spl_flash_find(uint8_t mid, uint8_t did);
/* Raw table membership, including entries whose geometry/ECC this scanner
 * cannot use. Such entries must not fall back to an unknown-device profile. */
bool nand_spl_flash_contains(uint8_t mid, uint8_t did);
bool nand_id_known(uint8_t mid, uint8_t did);
/* Known table profiles take priority. UNKNOWN supplies a stable, nonzero ID
 * in trace->word/address_width; invalid, unstable or ambiguous IDs return IO. */
int nand_id_probe(nand_id_read_fn read, void *context, nand_id_trace_t *trace);
#endif
