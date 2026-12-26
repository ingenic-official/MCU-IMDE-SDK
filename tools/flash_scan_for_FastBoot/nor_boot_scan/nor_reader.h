#ifndef NOR_SPL_SCAN_READER_H
#define NOR_SPL_SCAN_READER_H
#include <stdbool.h>
#include <stdint.h>

/* One freestanding reader is compiled into the SDK scan and real SPL probe.
 * It is experimental until integrated into the normal SPL NOR driver. */
#define NS_READER_CONTRACT "nor-spl-direct-v1"
#define NS_ADDRESS_WINDOW_BYTES 0x1000000U /* Three-byte protocol address range. */
#define NS_FIFO_WORDS 32U
#define NS_DMA_BURST_CODE 3U
#define NS_GLB_CPU ((NS_FIFO_WORDS << 7U) | NS_DMA_BURST_CODE | 4U | 8U)
#define NS_GLB_DMA (NS_GLB_CPU | (1U << 6U))
enum ns_result { NS_OK, NS_ARGUMENT, NS_TIMEOUT, NS_FIFO, NS_QE, NS_DRIVE };
enum ns_engine { NS_CPU, NS_DMA };
typedef struct {
    const char *name;
    /* Zero means unknown capacity: only the current 3/4-byte address window
     * limits reads; it is not a claim about physical Flash capacity. */
    uint32_t jedec_id, capacity_bytes, address_bytes;
    uint32_t command, dummy_cycles, transfer_mode;
    uint32_t hold_ns, setup_ns, deselect_ns;
    uint32_t qe_read_cmd, qe_write_cmd, qe_mask;
    /* Zero means the Quad-read limit has not been independently verified. */
    uint32_t max_sclk_hz;
    /* Original SPL table status-register transfer lengths and write value. */
    uint32_t qe_read_bytes, qe_write_bytes, qe_write_value;
} ns_profile_t;
typedef struct {
    uint32_t sr, moved_words, dma_transfers, dma_bytes, data_glb;
    uint32_t status, polls;
} ns_trace_t;
typedef struct { uint32_t before, after, writes, volatile_write, configuration; } ns_qe_trace_t;

uint64_t ns_ticks(void);
uint32_t ns_reg(uint32_t offset);
uint32_t ns_sfccdr(void);
uint32_t ns_crc32(const volatile void *data, uint32_t bytes);
int ns_ce_code(uint32_t ns, uint32_t parent_hz, uint32_t divider, uint32_t max_code);
/* Only SFC is reconfigured: CPU, PLLs and PSRAM remain unchanged. */
int ns_configure(uint32_t divider, uint32_t smp, uint32_t ce_bits);
int ns_stop(void);
int ns_read_id(uint32_t *jedec_id, ns_trace_t *trace);
/* QE preparation uses the matched SPL table's status commands/data/lengths.
 * Unknown-capacity profiles are rejected without issuing Flash commands.
 * An already-set QE needs no write.
 * EF4018 uses SPL's volatile 50h sequence and preserves the status byte;
 * other matched devices use 06h and the original table's write template.
 * PY drive strength is read with 15h; 50% is outside the retained 133MHz table.
 * Call at a low control frequency with conservative CE before scanning. */
int ns_prepare_quad(const ns_profile_t *profile, ns_qe_trace_t *trace);
/* Known four-byte SPL table profiles only; caller selects low control speed.
 * Match SPL's 06h + B7h/E9h sequence and wait until WIP clears. */
int ns_set_address_mode(const ns_profile_t *profile, bool four_byte);
/* Data reads require aligned destination and byte count divisible by four.
 * CPU FIFO tail can be shorter than 32 words. No partial-byte DMA is exposed.
 * Callers own cache maintenance; always stop/confirm idle before touching a
 * failed DMA buffer. NS_OK includes END plus all SFC bus activity idle. */
int ns_read(const ns_profile_t *profile, uint32_t offset, uint32_t bytes,
            uint32_t *destination, enum ns_engine engine, ns_trace_t *trace);
int ns_read_single(const ns_profile_t *profile, uint32_t offset, uint32_t bytes,
                   uint32_t *destination, ns_trace_t *trace);
#endif
