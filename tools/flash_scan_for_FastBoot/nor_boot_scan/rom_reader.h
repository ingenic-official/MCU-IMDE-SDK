#ifndef NOR_ROM_READER_H
#define NOR_ROM_READER_H
#include <stdint.h>

enum rom_io_result { ROM_IO_OK, ROM_IO_ARGUMENT, ROM_IO_TIMEOUT, ROM_IO_FIFO };
typedef struct {
    uint32_t sr;
    uint32_t moved_words;
    uint32_t read_us;
} rom_io_trace_t;

/* The caller must select SCLK_A sourced by APLL. Stable SFCCDR selects SCLK_A;
 * the device clock is additionally divided by two, so pin SCLK=APLL/(2*divider).
 * This changes controller registers, never the NOR array. */
int rom_reader_configure_ce(uint32_t divider, uint32_t smp, uint32_t ce_bits);
/* Match BootROM's initial 6-byte 03h probe against the SPL signature. */
int rom_reader_detect_address_bytes(uint32_t *address_bytes, rom_io_trace_t *trace);
/* ROM-style continuous 03h, 3/4-byte address, no dummy, FIFO batches <=31.
 * Both address and destination must be word aligned; 1..8192 words. */
int rom_reader_read(uint32_t address, uint32_t *dst, uint32_t words,
                    uint32_t address_bytes, rom_io_trace_t *trace);
/* Three JEDEC bytes via 9Fh, no address/dummy; returns canonical EF4018. */
int rom_reader_id(uint32_t *jedec_id, rom_io_trace_t *trace);
uint32_t rom_reader_sfccdr(void);
uint32_t rom_reader_dev_conf(void);
uint64_t rom_reader_ticks(void);
#endif
