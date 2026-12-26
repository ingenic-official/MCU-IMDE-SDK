#ifndef NAND_SPL_SCAN_READER_H
#define NAND_SPL_SCAN_READER_H
#include <stdbool.h>
#include <stdint.h>

enum ss_result { SS_OK, SS_ARGUMENT, SS_TIMEOUT, SS_FIFO, SS_ECC, SS_BAD_BLOCK };
enum ss_engine { SS_CPU, SS_DMA };
/* Match the SDK FIFO policy and the documented DMA burst reset default.
 * BURST_MD=0 is reserved, including when GLB is written for CPU commands. */
#define SS_FIFO_WORDS 32U
#define SS_DMA_BURST_CODE 3U
#define SS_GLB_CPU ((SS_FIFO_WORDS<<7U)|SS_DMA_BURST_CODE|4U|(1U<<3U))
#define SS_GLB_DMA (SS_GLB_CPU|(1U<<6U))
typedef struct {
    uint32_t page_bytes, pages_per_block;
    uint8_t device_id, ecc_shift, ecc_width;
    /* Bit N marks decoded ECC status N as uncorrectable (not a C0 mask). */
    uint8_t ecc_error_mask;
    /* Generic reads use only a 2KiB page-addressing candidate. They do not
     * infer ECC, plane selection or physical block/OOB layout from the ID. */
    bool generic_read_only;
} ss_geometry_t;
typedef struct {
    uint32_t sr, row, status, polls, moved_words, dma_pages, dma_bytes, data_glb;
} ss_trace_t;

uint64_t ss_ticks(void);
uint32_t ss_reg(uint32_t offset);
uint32_t ss_sfccdr(void);
uint32_t ss_crc32(const volatile void *data, uint32_t bytes);
/* Actual pin clock, not the device-clock request. Fail instead of saturating. */
int ss_ce_code(uint32_t ns, uint32_t parent_hz, uint32_t divider, uint32_t max_code);
int ss_configure(uint32_t divider, uint32_t smp, uint32_t ce_bits);
int ss_stop(void);
/* Only reads and feature-register writes are exposed; no program/erase API. */
int ss_command(uint32_t cmd, uint32_t addr, uint32_t width, uint32_t dummy,
               uint32_t bytes, uint32_t *word, bool write, ss_trace_t *trace);
int ss_read(const ss_geometry_t *geometry, uint32_t offset, uint32_t bytes,
            uint32_t *destination, enum ss_engine engine, ss_trace_t *trace);
#endif
