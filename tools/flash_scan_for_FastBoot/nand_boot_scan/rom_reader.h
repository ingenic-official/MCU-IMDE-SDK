#ifndef NAND_ROM_READER_H
#define NAND_ROM_READER_H
#include <stdint.h>

enum rom_io_result { ROM_IO_OK, ROM_IO_ARGUMENT, ROM_IO_TIMEOUT, ROM_IO_FIFO };
typedef struct {
    uint32_t sr;
    uint32_t moved_words;
    uint32_t status_polls;
    uint32_t status;
    uint32_t fallback;
    uint32_t read_us;
} rom_io_trace_t;

/* Single-line ROM protocol: 13/3-byte row, 0F C0 software polling,
 * unconditional 500us, 03/3-byte cache address, FIFO batches of 31 words.
 * Timeout and OVER/UNDER handling are scanner safeguards, not ROM behavior. */
int rom_reader_configure(uint32_t divider, uint32_t smp);
/* Explicit CE fields for SDK-table scanning; the wrapper above keeps the
 * conservative 1/1/7 timing used by reference/recovery reads. */
int rom_reader_configure_ce(uint32_t divider, uint32_t smp, uint32_t ce_bits);
void rom_reader_new_boot(void);
int rom_reader_page(uint32_t row, uint32_t *dst, uint32_t words, rom_io_trace_t *trace);
uint32_t rom_reader_sfccdr(void);
uint32_t rom_reader_dev_conf(void);
uint64_t rom_reader_ticks(void);
#endif
