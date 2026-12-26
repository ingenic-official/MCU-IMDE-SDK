/*
 * Joint NOR boot-read screening in SDK/PSRAM:
 *   1. BootROM-compatible 03h single-line CPU/FIFO reads.
 *   2. SPL-compatible 6Bh quad-line SFC DMA reads, only for SMP points that
 *      passed every configured single-line pass and round.
 *
 * Both readers use the same APLL divider, SMP and legacy NOR CE=0/0/0 values.
 * The scanner performs no array erase/program operation. Matched devices
 * enable QE using the original SPL table and fast-boot write sequence.
 * Unknown IDs use a fixed read-only protocol and never change Flash state.
 */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "hal_cpm.h"
#include "im_cache.h"
#include "im_log.h"
#include "im_sfc.h"
#include "ll_cpm.h"
#include "sfc_perform_common.h"
#include "v1_cpu.h"
#include "rom_reader.h"
#include "nor_reader.h"
#include "nor_profile.h"

#define SLOT_BYTES          32768U
#define MAX_RTOS_BYTES      (256U * 1024U)
#define PATTERN_BYTES       0x20000U
#define META_MAGIC          0x4e52534dU
#define META_WORDS          16U
#define CONTROL_DIV         40U
#define CONTROL_CE          0x00000000U
#define CE_BITS             0x00001fe0U
#define SFC_CDR_APLL_BASE   0x00000100U
#define TICKS_PER_US        24U

/* Packaging patches metadata only inside this reserved SDK RTOS block. */
const volatile uint32_t g_nor_rom_meta[META_WORDS] __attribute__((used, aligned(4))) = {
    META_MAGIC, 1U, 0U, 0U, 0U, 0U, 0U, NOR_PROFILE_JEDEC_ID,
    0x200000U, PATTERN_BYTES, 0U, 0U, 0x100000U, 0U, 0U, 0U
};

static ns_profile_t s_profile;
static bool s_generic_profile;
static bool s_spl_table_listed;
static uint32_t s_rom_address_bytes;
static uint32_t s_current_address_bytes;
static bool s_address_restore_needed;
static uint32_t s_rom_max_sclk_hz;
static const char *s_profile_source;
static const uint32_t s_dividers[] = { NOR_SCAN_DIVIDERS };
#define FREQUENCIES (sizeof(s_dividers) / sizeof(s_dividers[0]))

static im_sfc_t s_sfc;
static bool s_open;
static uint32_t s_apll_hz;
static uint32_t s_spl_bytes;
static uint32_t s_rtos_bytes;
static uint32_t s_results;
static uint32_t s_failed;
static uint32_t s_skipped;
static uint32_t s_recoveries;
static uint32_t s_controls;
static int s_log_error;
static uint32_t s_dropped_start;

static uint32_t s_spl_reference[SLOT_BYTES / 4U] __attribute__((aligned(128)));
static uint32_t s_spl_read[SLOT_BYTES / 4U] __attribute__((aligned(128)));
static uint32_t s_rtos_reference[MAX_RTOS_BYTES / 4U] __attribute__((aligned(128)));
static uint32_t s_rtos_read[MAX_RTOS_BYTES / 4U] __attribute__((aligned(128)));
static uint32_t s_pattern[PATTERN_BYTES / 4U] __attribute__((aligned(128)));
static uint32_t s_pattern_read[PATTERN_BYTES / 4U] __attribute__((aligned(128)));
static char s_rom_pass[2][FREQUENCIES][33];
static char s_quad_pass[2][FREQUENCIES][33];
static char s_rom_map[FREQUENCIES][33];
static char s_quad_map[FREQUENCIES][33];
static char s_qualified_map[FREQUENCIES][33];
static uint32_t s_eligible[FREQUENCIES];
/* Timings are retained only after a complete point/pass succeeds. The final
 * report averages rates across all SMP points qualified by both stages. */
typedef struct { uint32_t samples, sum_us; } summary_timing_t;
static summary_timing_t s_rom_timing[FREQUENCIES][32];
static summary_timing_t s_dma_timing[FREQUENCIES][32];

#define LOG(...) do { \
    IM_LOGI(__VA_ARGS__); \
    if (im_log_flush() != IM_OK) { s_log_error = 1; } \
} while (0)

typedef struct {
    const char *cause;
    uint32_t rounds;
    uint32_t bytes;
    uint32_t crc32;
    uint32_t pattern_crc32;
    uint32_t read_us;
    uint32_t load_sum_us;
    uint32_t physical_crc32;
    uint32_t dma_transfers;
    uint32_t dma_bytes;
    uint32_t mismatch_word;
    int error;
    rom_io_trace_t rom_trace;
    ns_trace_t dma_trace;
} trial_t;

static void summary_record(summary_timing_t timing[][32], uint32_t divider,
                           uint32_t smp, uint32_t samples, uint32_t elapsed_us)
{
    uint32_t f;
    for (f = 0U; f < FREQUENCIES; ++f) {
        if (s_dividers[f] == divider) {
            timing[f][smp].samples += samples;
            timing[f][smp].sum_us += elapsed_us;
            return;
        }
    }
}

static void summary_performance(const char *stage, const char *dataset,
                                uint32_t f, uint32_t bytes,
                                const summary_timing_t timing[][32])
{
    uint32_t smp, qualified = 0U, timed = 0U, samples = 0U;
    uint64_t sum_us = 0U, rate_sum = 0U;
    const char *unavailable = NULL;
    for (smp = 0U; smp < 32U; ++smp) {
        const summary_timing_t *t = &timing[f][smp];
        if (s_qualified_map[f][smp] != 'P') { continue; }
        ++qualified;
        if (t->samples != NOR_SCAN_PASSES * NOR_SCAN_ROUNDS) {
            unavailable = "INCOMPLETE_SAMPLES";
            continue;
        }
        if (t->sum_us == 0U) {
            unavailable = "ZERO_TIMING";
            continue;
        }
        ++timed;
        samples += t->samples;
        sum_us += t->sum_us;
        /* Every qualified SMP has equal weight in the reported rate average. */
        rate_sum += ((uint64_t)bytes * t->samples * 1000U) / t->sum_us;
    }
    if (qualified == 0U) { unavailable = "NO_QUALIFIED_SMP"; }
    if (unavailable != NULL) {
        LOG("PERFORMANCE stage=%s divider=%lu dataset=%s bytes_per_round=%lu qualified_smps=%lu timed_smps=%lu status=UNAVAILABLE reason=%s",
            stage, (unsigned long)s_dividers[f], dataset, (unsigned long)bytes,
            (unsigned long)qualified, (unsigned long)timed, unavailable);
        return;
    }
    LOG("PERFORMANCE stage=%s divider=%lu dataset=%s bytes_per_round=%lu qualified_smps=%lu timed_smps=%lu samples=%lu read_avg_us=%lu read_avg_KBps=%lu rate_average=ARITHMETIC_OVER_SMPS kb_bytes=1000 status=MEASURED",
        stage, (unsigned long)s_dividers[f], dataset, (unsigned long)bytes,
        (unsigned long)qualified, (unsigned long)timed, (unsigned long)samples,
        (unsigned long)(sum_us / samples), (unsigned long)(rate_sum / qualified));
}

static uint32_t crc32(const void *data, uint32_t bytes)
{
    const uint8_t *p = (const uint8_t *)data;
    uint32_t crc = 0xffffffffU;
    while (bytes-- != 0U) {
        uint32_t bit;
        crc ^= *p++;
        for (bit = 0U; bit < 8U; ++bit) {
            crc = (crc >> 1U) ^ (((crc & 1U) != 0U) ? 0xedb88320U : 0U);
        }
    }
    return ~crc;
}

static uint32_t pin_sclk_hz(uint32_t divider)
{
    return divider == 0U ? 0U : s_apll_hz / (2U * divider);
}

static bool within_rom_profile(uint32_t divider)
{
    return s_rom_max_sclk_hz != 0U && pin_sclk_hz(divider) <= s_rom_max_sclk_hz;
}

static const char *frequency_limit(uint32_t divider)
{
    return s_rom_max_sclk_hz == 0U ? "REFERENCE_LIMIT_NOT_VERIFIED" :
        within_rom_profile(divider) ? "WITHIN_SPEC" : "EXPERIMENT_ONLY";
}

static uint32_t ce_bits(uint32_t divider)
{
    /* The SPL NOR table has no CE recommendation; current ENV keeps 0/0/0. */
    (void)divider;
    return CONTROL_CE;
}

static int select_address_bytes(uint32_t address_bytes)
{
    int error;
    if (s_current_address_bytes == address_bytes) { return 0; }
    /* Only known 4-byte table entries authorize Flash mode changes. Generic
     * reads always retain the mode detected at entry. Keep mode commands out
     * of timed reads and issue them at the conservative control clock. */
    if (s_generic_profile || s_profile.address_bytes != 4U ||
        (address_bytes != 3U && address_bytes != 4U)) { return -1; }
    error = ns_configure(CONTROL_DIV, 0U, CONTROL_CE);
    if (error != NS_OK) { return -1; }
    s_address_restore_needed = true;
    s_current_address_bytes = 0U; /* A failed command may still change the Flash. */
    error = ns_set_address_mode(&s_profile, address_bytes == 4U);
    LOG("ADDRESS_MODE target_bytes=%lu result=%s error=%d",
        (unsigned long)address_bytes, error == NS_OK ? "PASS" : "FAIL", error);
    if (error != NS_OK) { return -1; }
    s_current_address_bytes = address_bytes;
    s_address_restore_needed = address_bytes != s_rom_address_bytes;
    return 0;
}

static int configure_control(void)
{
    if (s_rom_address_bytes != 0U && select_address_bytes(s_rom_address_bytes) != 0) { return -1; }
    return rom_reader_configure_ce(CONTROL_DIV, 0U, CONTROL_CE) == ROM_IO_OK ? 0 : -1;
}

static int read_rom(uint32_t address, uint32_t bytes, uint32_t *dst, uint32_t *elapsed_us)
{
    uint32_t offset;
    if ((bytes & 3U) != 0U || dst == NULL || elapsed_us == NULL) { return ROM_IO_ARGUMENT; }
    *elapsed_us = 0U;
    for (offset = 0U; offset < bytes; offset += SLOT_BYTES) {
        uint32_t chunk = bytes - offset;
        rom_io_trace_t trace = {0};
        int result;
        if (chunk > SLOT_BYTES) { chunk = SLOT_BYTES; }
        result = rom_reader_read(address + offset, dst + offset / 4U, chunk / 4U,
                                 s_rom_address_bytes, &trace);
        if (result != ROM_IO_OK) {
            *elapsed_us += trace.read_us;
            LOG("ROM_IO_FAIL offset=%08lx bytes=%lu moved_words=%lu error=%d read_us=%lu SR=%08lx SFCCDR=%08lx DEV_CONF=%08lx GLB=%08lx",
                (unsigned long)(address + offset), (unsigned long)chunk,
                (unsigned long)trace.moved_words, result, (unsigned long)trace.read_us,
                (unsigned long)trace.sr, (unsigned long)rom_reader_sfccdr(),
                (unsigned long)rom_reader_dev_conf(), (unsigned long)ns_reg(0U));
            return result;
        }
        *elapsed_us += trace.read_us;
    }
    return ROM_IO_OK;
}

static void pattern_init(void)
{
    static const uint32_t values[6] = {
        0U, 0x5a5a5a5aU, 0x55555555U, 0xa5a5a5a5U, 0xaaaaaaaaU, 0xffffffffU
    };
    uint32_t page, word;
    for (page = 0U; page < 64U; ++page) {
        uint32_t seed = 0x7f4a7c15U ^ (page * 0x9e3779b9U);
        for (word = 0U; word < 512U; ++word) {
            seed = seed * 1664525U + 1013904223U;
            s_pattern[page * 512U + word] = word < 12U ? values[(page + word) % 6U] : seed;
        }
    }
}

static bool valid_rtos_header(const uint32_t *image, uint32_t bytes)
{
    const uint32_t *h = image + 0x114U / 4U;
    return bytes >= 0x134U && h[0] == 0x534f5452U && h[1] == 1U &&
        h[7] == 0x80000000U && h[2] >= h[7] && h[2] < h[3] && (h[2] & 1U) == 0U &&
        h[3] - h[7] == bytes && h[3] <= h[4] && h[4] < h[5] && h[5] <= 0x81000000U;
}

static int reference_read(const char *set, uint32_t address, uint32_t bytes,
                          uint32_t *destination, uint32_t expected_crc)
{
    uint32_t elapsed, actual_crc;
    int error = read_rom(address, bytes, destination, &elapsed);
    if (error != ROM_IO_OK) {
        LOG("REFERENCE_ERROR set=%s cause=io offset=%08lx bytes=%lu error=%d",
            set, (unsigned long)address, (unsigned long)bytes, error);
        return -1;
    }
    actual_crc = crc32(destination, bytes);
    if (actual_crc != expected_crc) {
        LOG("REFERENCE_ERROR set=%s cause=crc offset=%08lx bytes=%lu actual_crc32=%08lx expected_crc32=%08lx",
            set, (unsigned long)address, (unsigned long)bytes,
            (unsigned long)actual_crc, (unsigned long)expected_crc);
        return -1;
    }
    return 0;
}

static int capture_reference(void)
{
    s_spl_bytes = g_nor_rom_meta[6];
    s_rtos_bytes = g_nor_rom_meta[13];
    /* ID/QE commands use the quad reader's FIFO32 setup. Restore ROM FIFO31,
     * CPU mode and single-line phases before collecting any reference data. */
    if (configure_control() != 0) {
        LOG("REFERENCE_ERROR set=controller cause=configure");
        return -1;
    }
    if (reference_read("spl", 0U, s_spl_bytes, s_spl_reference, g_nor_rom_meta[5]) != 0) { return -1; }
    if (s_spl_reference[0] != 0x03040506U || s_spl_reference[1] != 0x55aa5502U ||
        s_spl_reference[2] != 0xaaU || s_spl_reference[4] != s_spl_bytes ||
        s_spl_reference[5] != 0U) {
        LOG("REFERENCE_ERROR set=spl cause=header");
        return -1;
    }
    if (reference_read("rtos", g_nor_rom_meta[12], s_rtos_bytes, s_rtos_reference,
                       g_nor_rom_meta[14]) != 0) { return -1; }
    if (!valid_rtos_header(s_rtos_reference, s_rtos_bytes)) {
        LOG("REFERENCE_ERROR set=rtos cause=header");
        return -1;
    }
    pattern_init();
    if (crc32(s_pattern, PATTERN_BYTES) != g_nor_rom_meta[10]) {
        LOG("REFERENCE_ERROR set=pattern cause=generator_crc");
        return -1;
    }
    if (reference_read("pattern", g_nor_rom_meta[8], PATTERN_BYTES, s_pattern_read,
                       g_nor_rom_meta[10]) != 0) { return -1; }
    if (memcmp(s_pattern_read, s_pattern, PATTERN_BYTES) != 0) {
        LOG("REFERENCE_ERROR set=pattern cause=data");
        return -1;
    }
    LOG("DATASET spl_bytes=%lu spl_crc32=%08lx rtos_offset=%lu rtos_bytes=%lu rtos_crc32=%08lx pattern_offset=%lu pattern_bytes=%lu pattern_crc32=%08lx",
        (unsigned long)s_spl_bytes, (unsigned long)g_nor_rom_meta[5],
        (unsigned long)g_nor_rom_meta[12], (unsigned long)s_rtos_bytes,
        (unsigned long)g_nor_rom_meta[14], (unsigned long)g_nor_rom_meta[8],
        (unsigned long)PATTERN_BYTES, (unsigned long)g_nor_rom_meta[10]);
    return 0;
}

static int verify_one_rom(uint32_t address, uint32_t bytes, const uint32_t *reference,
                          uint32_t *readback, uint32_t expected_crc, uint32_t *actual_crc,
                          uint32_t *elapsed_us, const char **cause, uint32_t *mismatch,
                          int *io_error)
{
    uint32_t i;
    *io_error = ROM_IO_OK;
    *cause = "none";
    *mismatch = UINT32_MAX;
    for (i = 0U; i < bytes / 4U; ++i) { readback[i] = ~reference[i]; }
    *io_error = read_rom(address, bytes, readback, elapsed_us);
    if (*io_error != ROM_IO_OK) {
        *cause = "io";
        return -1;
    }
    for (i = 0U; i < bytes / 4U; ++i) {
        if (readback[i] != reference[i]) {
            *mismatch = i;
            *cause = "data";
            return -1;
        }
    }
    *actual_crc = crc32(readback, bytes);
    if (*actual_crc != expected_crc) {
        *cause = "crc";
        return -1;
    }
    return 0;
}

static int rom_round(trial_t *t)
{
    uint32_t elapsed = 0U, crc = 0U, mismatch;
    const char *cause;
    int io_error;
    if (verify_one_rom(0U, s_spl_bytes, s_spl_reference, s_spl_read, g_nor_rom_meta[5],
                       &crc, &elapsed, &cause, &mismatch, &io_error) != 0) {
        t->error = io_error;
        t->cause = cause;
        t->mismatch_word = mismatch;
        t->crc32 = crc;
        t->read_us += elapsed;
        return -1;
    }
    t->crc32 = crc;
    t->read_us += elapsed;
    elapsed = 0U;
    if (verify_one_rom(g_nor_rom_meta[8], PATTERN_BYTES, s_pattern, s_pattern_read,
                       g_nor_rom_meta[10], &t->pattern_crc32, &elapsed, &cause, &mismatch,
                       &io_error) != 0) {
        t->error = io_error;
        t->cause = cause;
        t->mismatch_word = mismatch;
        t->read_us += elapsed;
        return -1;
    }
    t->read_us += elapsed;
    return 0;
}

static void cache_dma_destination(uint32_t *address, uint32_t bytes)
{
    sys_cache_data_clean_invalidate_by_addr(address, bytes);
}

static void stop_or_halt(void)
{
    if (ns_stop() != NS_OK) {
        LOG("FATAL SFC_DMA_NOT_IDLE; destination_buffer_not_accessed");
        for (;;) { }
    }
}

static int dma_round(trial_t *t)
{
    uintptr_t irq;
    uint64_t begin;
    int result;
    uint32_t bytes = s_rtos_bytes;
    uint32_t i;
    for (i = 0U; i < bytes / 4U; ++i) { s_rtos_read[i] = ~s_rtos_reference[i]; }
    if (im_log_flush() != IM_OK) { t->cause = "log"; return -1; }
    irq = v1_cpu_irq_save();
    cache_dma_destination(s_rtos_read, bytes);
    begin = ns_ticks();
    result = ns_read(&s_profile, g_nor_rom_meta[12], bytes, s_rtos_read, NS_DMA, &t->dma_trace);
    t->load_sum_us += (uint32_t)((ns_ticks() - begin) / TICKS_PER_US);
    t->dma_transfers += t->dma_trace.dma_transfers;
    t->dma_bytes += t->dma_trace.dma_bytes;
    if (ns_stop() != NS_OK) {
        v1_cpu_irq_restore(irq);
        stop_or_halt();
    }
    sys_cache_data_invalidate_by_addr(s_rtos_read, bytes);
    v1_cpu_irq_restore(irq);
    t->error = result;
    if (result != NS_OK) { t->cause = result == NS_FIFO ? "fifo" : "io"; return -1; }
    t->crc32 = ns_crc32(s_rtos_read, bytes);
    t->physical_crc32 = ns_crc32((const volatile void *)((uintptr_t)s_rtos_read & 0x7fffffffU), bytes);
    t->mismatch_word = UINT32_MAX;
    if (t->crc32 != g_nor_rom_meta[14] || t->physical_crc32 != g_nor_rom_meta[14]) {
        t->cause = "crc";
        return -1;
    }
    for (i = 0U; i < bytes / 4U; ++i) {
        if (s_rtos_read[i] != s_rtos_reference[i]) {
            t->mismatch_word = i;
            t->cause = "data";
            return -1;
        }
    }
    if (t->dma_trace.dma_transfers != 1U || t->dma_trace.dma_bytes != bytes ||
        t->dma_trace.data_glb != NS_GLB_DMA) {
        t->cause = "dma_contract";
        return -1;
    }
    t->cause = "none";
    return 0;
}

static int check_all_at_control(void)
{
    uint32_t elapsed = 0U;
    if (configure_control() != 0 ||
        read_rom(0U, s_spl_bytes, s_spl_read, &elapsed) != ROM_IO_OK ||
        crc32(s_spl_read, s_spl_bytes) != g_nor_rom_meta[5] ||
        read_rom(g_nor_rom_meta[12], s_rtos_bytes, s_rtos_read, &elapsed) != ROM_IO_OK ||
        crc32(s_rtos_read, s_rtos_bytes) != g_nor_rom_meta[14] ||
        read_rom(g_nor_rom_meta[8], PATTERN_BYTES, s_pattern_read, &elapsed) != ROM_IO_OK ||
        crc32(s_pattern_read, PATTERN_BYTES) != g_nor_rom_meta[10]) { return -1; }
    LOG("CONTROL stage=%s pass=-1 divider=0 result=PASS spl_crc32=%08lx rtos_crc32=%08lx pattern_crc32=%08lx",
        s_controls++ == 0U ? "before_scan" : "after_scan",
        (unsigned long)g_nor_rom_meta[5], (unsigned long)g_nor_rom_meta[14],
        (unsigned long)g_nor_rom_meta[10]);
    return 0;
}

static int recover(const char *stage, uint32_t pass, uint32_t divider, uint32_t smp)
{
    uint32_t elapsed = 0U;
    if (configure_control() != 0 ||
        read_rom(0U, s_spl_bytes, s_spl_read, &elapsed) != ROM_IO_OK ||
        crc32(s_spl_read, s_spl_bytes) != g_nor_rom_meta[5] ||
        read_rom(g_nor_rom_meta[12], s_rtos_bytes, s_rtos_read, &elapsed) != ROM_IO_OK ||
        crc32(s_rtos_read, s_rtos_bytes) != g_nor_rom_meta[14] ||
        read_rom(g_nor_rom_meta[8], PATTERN_BYTES, s_pattern_read, &elapsed) != ROM_IO_OK ||
        crc32(s_pattern_read, PATTERN_BYTES) != g_nor_rom_meta[10]) { return -1; }
    ++s_recoveries;
    LOG("RECOVER stage=%s pass=%lu divider=%lu smp=%lu result=PASS spl_crc32=%08lx rtos_crc32=%08lx pattern_crc32=%08lx",
        stage, (unsigned long)pass, (unsigned long)divider, (unsigned long)smp,
        (unsigned long)g_nor_rom_meta[5],
        (unsigned long)g_nor_rom_meta[14], (unsigned long)g_nor_rom_meta[10]);
    return 0;
}

static int rom_candidate(uint32_t pass, uint32_t divider, uint32_t smp)
{
    uint32_t round;
    uint32_t ce = ce_bits(divider);
    trial_t t;
    int result = 0;
    memset(&t, 0, sizeof(t));
    t.bytes = s_spl_bytes + PATTERN_BYTES;
    t.cause = "none";
    t.mismatch_word = UINT32_MAX;
    if (select_address_bytes(s_rom_address_bytes) != 0) { return -2; }
    if (ce == UINT32_MAX || rom_reader_configure_ce(divider, smp, ce) != ROM_IO_OK) {
        t.cause = "configure";
        result = -1;
    } else {
        for (round = 0U; round < NOR_SCAN_ROUNDS; ++round) {
            if (rom_round(&t) != 0) { result = -1; break; }
            ++t.rounds;
        }
    }
    ++s_results;
    if (result != 0) { ++s_failed; }
    else { summary_record(s_rom_timing, divider, smp, t.rounds, t.read_us); }
    LOG("RESULT stage=ROM_SINGLE pass=%lu divider=%lu sclk_hz=%lu smp=%lu result=%s rounds=%lu cause=%s bytes=%lu spl_crc32=%08lx pattern_crc32=%08lx rom_us=%lu word=%08lx error=%d SFCCDR=%08lx DEV_CONF=%08lx GLB=%08lx",
        (unsigned long)pass, (unsigned long)divider, (unsigned long)pin_sclk_hz(divider),
        (unsigned long)smp, result == 0 ? "PASS" : "FAIL", (unsigned long)t.rounds, t.cause,
        (unsigned long)t.bytes, (unsigned long)t.crc32, (unsigned long)t.pattern_crc32,
        (unsigned long)t.read_us, (unsigned long)t.mismatch_word, t.error,
        (unsigned long)rom_reader_sfccdr(), (unsigned long)rom_reader_dev_conf(),
        (unsigned long)ns_reg(0U));
    if (result != 0 && recover("ROM_SINGLE", pass, divider, smp) != 0) { return -2; }
    return s_log_error == 0 ? result : -2;
}

static int dma_candidate(uint32_t pass, uint32_t divider, uint32_t smp)
{
    uint32_t round;
    uint32_t ce = ce_bits(divider);
    trial_t t;
    int result = 0;
    memset(&t, 0, sizeof(t));
    t.bytes = s_rtos_bytes;
    t.cause = "none";
    t.mismatch_word = UINT32_MAX;
    if (select_address_bytes(s_profile.address_bytes) != 0) { return -2; }
    if (ce == UINT32_MAX || ns_configure(divider, smp, ce) != NS_OK) {
        t.cause = "configure";
        result = -1;
    } else {
        for (round = 0U; round < NOR_SCAN_ROUNDS; ++round) {
            if (dma_round(&t) != 0) { result = -1; break; }
            ++t.rounds;
        }
    }
    ++s_results;
    if (result != 0) { ++s_failed; }
    else { summary_record(s_dma_timing, divider, smp, t.rounds, t.load_sum_us); }
    LOG("RESULT stage=SPL_QUAD_DMA pass=%lu divider=%lu sclk_hz=%lu smp=%lu result=%s rounds=%lu cause=%s bytes=%lu crc32=%08lx expected_crc32=%08lx physical_crc32=%08lx load_sum_us=%lu word=%08lx error=%d SFCCDR=%08lx DEV_CONF=%08lx GLB=%08lx DMA_transfers=%lu DMA_bytes=%lu",
        (unsigned long)pass, (unsigned long)divider, (unsigned long)pin_sclk_hz(divider),
        (unsigned long)smp, result == 0 ? "PASS" : "FAIL", (unsigned long)t.rounds, t.cause,
        (unsigned long)t.bytes, (unsigned long)t.crc32, (unsigned long)g_nor_rom_meta[14],
        (unsigned long)t.physical_crc32, (unsigned long)t.load_sum_us,
        (unsigned long)t.mismatch_word, t.error, (unsigned long)ns_sfccdr(),
        (unsigned long)ns_reg(4U), (unsigned long)ns_reg(0U),
        (unsigned long)t.dma_transfers, (unsigned long)t.dma_bytes);
    if (result != 0 && recover("SPL_QUAD_DMA", pass, divider, smp) != 0) { return -2; }
    return s_log_error == 0 ? result : -2;
}

static void aggregate_maps(uint32_t f)
{
    uint32_t smp, pass;
    for (smp = 0U; smp < 32U; ++smp) {
        bool rom_ok = true, quad_ok = true;
        for (pass = 0U; pass < NOR_SCAN_PASSES; ++pass) {
            if (s_rom_pass[pass][f][smp] != 'P') { rom_ok = false; }
            if (s_quad_pass[pass][f][smp] != 'P') { quad_ok = false; }
        }
        s_rom_map[f][smp] = rom_ok ? 'P' : 'F';
        /* F includes SMP values skipped because the ROM stage did not pass. */
        s_quad_map[f][smp] = rom_ok && quad_ok ? 'P' : 'F';
        s_qualified_map[f][smp] = rom_ok && quad_ok ? 'P' : 'F';
    }
    s_rom_map[f][32] = '\0';
    s_quad_map[f][32] = '\0';
    s_qualified_map[f][32] = '\0';
}

static int scan(void)
{
    uint32_t f, pass, step, smp;
    (void)memset(s_rom_timing, 0, sizeof(s_rom_timing));
    (void)memset(s_dma_timing, 0, sizeof(s_dma_timing));
    if (check_all_at_control() != 0) { return -1; }
    LOG("BASELINE_VALID array_writes=0");
    for (f = 0U; f < FREQUENCIES; ++f) {
        uint32_t ce = ce_bits(s_dividers[f]);
        uint32_t eligible = 0U;
        if (ce == UINT32_MAX) { return -1; }
        /* Complete all 03h passes first; only their full-pass intersection is eligible for DMA. */
        for (pass = 0U; pass < NOR_SCAN_PASSES; ++pass) {
            char map[33];
            for (step = 0U; step < 32U; ++step) {
                int rc;
                smp = pass == 0U ? step : 31U - step;
                rc = rom_candidate(pass, s_dividers[f], smp);
                if (rc == -2) { return -1; }
                s_rom_pass[pass][f][smp] = rc == 0 ? 'P' : 'F';
                if (s_rom_pass[pass][f][smp] == 'F' && s_log_error != 0) { return -1; }
            }
            for (smp = 0U; smp < 32U; ++smp) { map[smp] = s_rom_pass[pass][f][smp]; }
            map[32] = '\0';
            LOG("SWEEP stage=ROM_SINGLE pass=%lu divider=%lu map=%s",
                (unsigned long)pass, (unsigned long)s_dividers[f], map);
        }
        aggregate_maps(f);
        for (smp = 0U; smp < 32U; ++smp) {
            bool all_pass = true;
            for (pass = 0U; pass < NOR_SCAN_PASSES; ++pass) {
                if (s_rom_pass[pass][f][smp] != 'P') { all_pass = false; }
            }
            if (all_pass) { ++eligible; }
            for (pass = 0U; pass < NOR_SCAN_PASSES; ++pass) { s_quad_pass[pass][f][smp] = 'F'; }
        }
        s_eligible[f] = eligible;
        s_skipped += 32U - eligible;

        /* Four-line DMA work is intentionally skipped for every ROM-failing SMP. */
        for (pass = 0U; pass < NOR_SCAN_PASSES; ++pass) {
            char map[33];
            for (step = 0U; step < 32U; ++step) {
                int rc;
                smp = pass == 0U ? step : 31U - step;
                if (s_rom_map[f][smp] == 'P') {
                    rc = dma_candidate(pass, s_dividers[f], smp);
                    if (rc == -2) { return -1; }
                    s_quad_pass[pass][f][smp] = rc == 0 ? 'P' : 'F';
                    if (s_quad_pass[pass][f][smp] == 'F' && s_log_error != 0) { return -1; }
                }
            }
            for (smp = 0U; smp < 32U; ++smp) { map[smp] = s_quad_pass[pass][f][smp]; }
            map[32] = '\0';
            LOG("SWEEP stage=SPL_QUAD_DMA pass=%lu divider=%lu map=%s",
                (unsigned long)pass, (unsigned long)s_dividers[f], map);
        }
        aggregate_maps(f);
        LOG("FREQUENCY_END divider=%lu eligible_smps=%lu skipped_by_rom=%lu",
            (unsigned long)s_dividers[f], (unsigned long)eligible, (unsigned long)(32U - eligible));
    }
    if (check_all_at_control() != 0) { return -1; }
    LOG("--------------");
    LOG("NOR boot-read summary: BootROM single-line + SPL quad DMA.");
    LOG("FLASH_SUMMARY name=%s id=%06lx capacity_bytes=%lu capacity_status=%s address_bytes=%lu profile_source=%s SPL_SUPPORT=%s",
        s_profile.name, (unsigned long)s_profile.jedec_id,
        (unsigned long)s_profile.capacity_bytes, s_generic_profile ? "UNKNOWN" : "TABLE",
        (unsigned long)s_profile.address_bytes, s_profile_source,
        s_spl_table_listed ? "TABLE_ENTRY" : "UNSUPPORTED");
    LOG("SPL_SUPPORT id=%06lx table_status=%s source=BUNDLED_SPL_TABLE scanner_profile=%s",
        (unsigned long)s_profile.jedec_id, s_spl_table_listed ? "LISTED" : "NOT_LISTED",
        s_generic_profile ? "GENERIC_READ_ONLY" : "TABLE");
    LOG("READ_PROTOCOL rom_cmd=03 rom_address_bytes=%lu spl_cmd=6b spl_address_bytes=%lu dummy_cycles=8 transfer_mode=5",
        (unsigned long)s_rom_address_bytes, (unsigned long)s_profile.address_bytes);
    if (!s_spl_table_listed) {
        LOG("This Flash ID is not supported by the bundled SPL table; scan passes do not add SPL device support.");
    }
    LOG("passes=%u rounds=%u; both stages must pass every configured sweep and round at the same divider/SMP.",
        NOR_SCAN_PASSES, NOR_SCAN_ROUNDS);
    LOG("QUALIFICATION P=ROM_SINGLE_AND_SPL_QUAD_DMA_ALL_PASSES_ROUNDS; skipped_DMA_is_F_not_a_DMA_error");
    if (NOR_SCAN_PASSES == 1U && NOR_SCAN_ROUNDS == 1U) {
        LOG("SINGLE_READ_SCREENING repeated_stability=NOT_RECHECKED");
    }
    LOG("--------------");
    LOG("sclk_hz is the Flash pin frequency in Hz: APLL/(2*divider).");
    LOG("Only qualified_map is shown: positions are SMP0..31; P=all reads passed in both stages, F=not qualified or skipped.");
    LOG("DMA is skipped after a ROM non-pass; a skip is F, not a measured DMA failure.");
    LOG("quad_attempted_smps=SMP count with DMA reads attempted; skipped_by_rom_smps=skipped count; qualified_smps=joint-pass count.");
    LOG("--------------");
    LOG("PERFORMANCE gives each stage's arithmetic mean over all joint-pass SMPs per frequency, without per-SMP listings or recommendations; ROM=SPL_AND_PATTERN, DMA=REFERENCE_RTOS.");
    LOG("Per-SMP rate=bytes_per_round*point_samples*1000/point_read_sum_us; read_avg_KBps is the equal-weight arithmetic mean across all joint-P SMPs; KB=1000B.");
    LOG("CRC/logging/clock setup are excluded; no joint P or invalid timing at any joint-P SMP means UNAVAILABLE, without averaging only a subset.");
    if (s_rom_max_sclk_hz == 0U) {
        LOG("CLOCK_LIMIT_UNKNOWN=measured candidate with unknown device clock limits; NO_PASS=no passing SMP.");
    } else {
        LOG("MEASURED_CANDIDATE=measured candidate; EXPERIMENT_ONLY=above the %luHz 03h single-line reference limit; NO_PASS=no passing SMP.", (unsigned long)s_rom_max_sclk_hz);
    }
    LOG("Require COMPLETE and no log loss; select the settings yourself and verify repeated real BootROM/SPL cold starts.");
    for (f = 0U; f < FREQUENCIES; ++f) {
        uint32_t passed = 0U, smp;
        for (smp = 0U; smp < 32U; ++smp) {
            if (s_qualified_map[f][smp] == 'P') { ++passed; }
        }
        LOG("--------------");
        LOG("Frequency row: divider=%lu, Flash SCLK=%luHz; Full parameters and results follow.",
            (unsigned long)s_dividers[f], (unsigned long)pin_sclk_hz(s_dividers[f]));
        LOG("TABLE divider=%lu sclk_hz=%lu qualified_map=%s quad_attempted_smps=%lu skipped_by_rom_smps=%lu qualified_smps=%lu scan_status=%s limit=%s",
            (unsigned long)s_dividers[f], (unsigned long)pin_sclk_hz(s_dividers[f]),
            s_qualified_map[f],
            (unsigned long)s_eligible[f],
            (unsigned long)(32U - s_eligible[f]),
            (unsigned long)passed,
            passed == 0U ? "NO_PASS" : s_rom_max_sclk_hz == 0U ? "CLOCK_LIMIT_UNKNOWN" :
                within_rom_profile(s_dividers[f]) ? "MEASURED_CANDIDATE" : "EXPERIMENT_ONLY",
            frequency_limit(s_dividers[f]));
        summary_performance("ROM_SINGLE", "SPL_AND_PATTERN", f,
                            s_spl_bytes + PATTERN_BYTES, s_rom_timing);
        summary_performance("SPL_QUAD_DMA", "REFERENCE_RTOS", f,
                            s_rtos_bytes, s_dma_timing);
    }
    LOG("--------------");
    LOG("NOR summary end; confirm the following log-health and final completion records.");
    LOG("--------------");
    return s_log_error == 0 ? 0 : -1;
}

static int open_controller(void)
{
    hal_sfc_clock_config_t clock;
    im_sfc_config_t config;
    if (hal_sfc_clock_default_get(&clock) != IM_OK ||
        hal_cpm_clk_enable(clock.clock_id) != IM_OK ||
        hal_cpm_clk_enable(clock.gate_id) != IM_OK) { return -1; }
    ll_cpm_set_sfc_device_clock(CPM_SFC_DEVICE_CLOCK_DIV_CLK);
    if (hal_cpm_clk_set_parent(HAL_CPM_ID_CLK_CGU_SFC, HAL_CPM_ID_CLK_SCLK_A) != IM_OK ||
        im_sfc_config_default(&config) != IM_OK || sfc_perform_apply_board_timing(&config) != IM_OK) {
        return -1;
    }
    config.clock.default_rate_hz = 0U;
    config.use_irq = false;
    config.device_config.sample_delay = 0U;
    if (im_sfc_init(&s_sfc, &config) != IM_OK) { return -1; }
    s_open = true;
    return 0;
}

static int identify(void)
{
    uint32_t id = 0U;
    rom_io_trace_t trace;
    int error;
    if (configure_control() != 0) {
        LOG("DEVICE_FAIL reason=configure");
        return -1;
    }
    error = rom_reader_id(&id, &trace);
    if (error != ROM_IO_OK) {
        LOG("DEVICE_FAIL reason=id_read error=%d actual=%06lx", error, (unsigned long)id);
        return -1;
    }
    if (NOR_PROFILE_JEDEC_ID != 0U && id != NOR_PROFILE_JEDEC_ID) {
        LOG("DEVICE_FAIL reason=jedec_id expected=%06lx actual=%06lx",
            (unsigned long)NOR_PROFILE_JEDEC_ID, (unsigned long)id);
        return -1;
    }
    error = rom_reader_detect_address_bytes(&s_rom_address_bytes, &trace);
    if (error != ROM_IO_OK) {
        LOG("DEVICE_FAIL reason=boot_address_width error=%d", error);
        return -1;
    }
    s_current_address_bytes = s_rom_address_bytes;
    s_spl_table_listed = nor_spl_table_has_id(id);
    s_generic_profile = nor_scan_profile_find(id, &s_profile, &s_rom_max_sclk_hz,
                                              &s_profile_source) != 0;
    if (s_generic_profile) {
        if (id == 0U || id == 0xffffffU) {
            LOG("DEVICE_FAIL reason=invalid_id actual=%06lx", (unsigned long)id);
            return -1;
        }
        /* Retain the detected Flash mode for unknown protocols. CRC checks
         * confirm only the existing fixed scan regions, not full capacity. */
        const ns_profile_t generic = {
            .name = "UNKNOWN", .capacity_bytes = 0U,
            .command = 0x6bU, .dummy_cycles = 8U, .transfer_mode = 5U
        };
        s_profile = generic;
        s_profile.address_bytes = s_rom_address_bytes;
        s_profile.jedec_id = id;
        s_rom_max_sclk_hz = 0U;
        s_profile_source = "GENERIC_READ_ONLY_PROTOCOL";
    }
    if (s_profile.address_bytes == 3U && s_rom_address_bytes != 3U) {
        LOG("DEVICE_FAIL reason=address_mode_mismatch rom_address_bytes=%lu spl_address_bytes=3",
            (unsigned long)s_rom_address_bytes);
        return -1;
    }
    if (s_profile.capacity_bytes != 0U &&
        (uint64_t)g_nor_rom_meta[8] + g_nor_rom_meta[9] > s_profile.capacity_bytes) {
        LOG("DEVICE_FAIL reason=capacity capacity_bytes=%lu", (unsigned long)s_profile.capacity_bytes);
        return -1;
    }
    LOG("PROFILE_SELECT mode=%s id=%06lx supported_profiles=%lu",
        s_generic_profile ? "GENERIC_READ_ONLY" : NOR_PROFILE_JEDEC_ID == 0U ? "AUTO" : "FIXED",
        (unsigned long)id, (unsigned long)nor_scan_profile_count());
    LOG("NOR_DEVICE name=%s id=%06lx capacity_bytes=%lu address_bytes=%lu max_rom_sclk_hz=%lu max_quad_sclk_hz=%lu profile_source=%s capacity_status=%s address_window_bytes=%llu",
        s_profile.name, (unsigned long)id, (unsigned long)s_profile.capacity_bytes,
        (unsigned long)s_profile.address_bytes, (unsigned long)s_rom_max_sclk_hz,
        (unsigned long)s_profile.max_sclk_hz, s_profile_source,
        s_generic_profile ? "UNKNOWN" : "TABLE",
        1ULL << (s_profile.address_bytes * 8U));
    LOG("READ_PROTOCOL rom_cmd=03 rom_address_bytes=%lu spl_cmd=6b spl_address_bytes=%lu dummy_cycles=8 transfer_mode=5",
        (unsigned long)s_rom_address_bytes, (unsigned long)s_profile.address_bytes);
    if (s_generic_profile) {
        LOG("GENERIC_PROTOCOL single_cmd=03 quad_cmd=6b address_bytes=%lu dummy_cycles=8 QE=UNCHANGED status_writes=0 address_mode_writes=0 capacity=UNKNOWN",
            (unsigned long)s_profile.address_bytes);
    }
    LOG("SPL_SUPPORT id=%06lx table_status=%s source=BUNDLED_SPL_TABLE scanner_profile=%s",
        (unsigned long)id, s_spl_table_listed ? "LISTED" : "NOT_LISTED",
        s_generic_profile ? "GENERIC_READ_ONLY" : "TABLE");
    if (!s_spl_table_listed) {
        LOG("This Flash ID is not supported by the bundled SPL table; continuing generic read-only screening, without adding SPL device support.");
    } else if (s_generic_profile) {
        LOG("This Flash ID is listed in the SPL table but outside the scanner profile subset; continuing generic read-only screening.");
    }
    LOG("NOR_TIMING hold_ns=%lu setup_ns=%lu read_deselect_ns=%lu ce_policy=LEGACY_ZERO_0_0_0",
        (unsigned long)s_profile.hold_ns, (unsigned long)s_profile.setup_ns,
        (unsigned long)s_profile.deselect_ns);
    return 0;
}

static int boot_check(void)
{
    uint32_t divider = g_nor_rom_meta[3];
    uint32_t smp = g_nor_rom_meta[4];
    uint32_t i;
    uint32_t expected_dev = (smp << 16U) | 7U;
    const uint32_t desc[][5] = {
        {0x10000010U, 0x10000010U, 0x04205101U, 8U, 0U},
        {0x10000000U, 0x100000d4U, 0x55773310U, 0U, 7U},
        {0x1000002cU, 0x100000d4U, 0x61000370U, 0U, 0x18U},
        {0x10000000U, 0x100000d4U, 0x95073310U, 0x3c000000U, 0U},
        {0x1000002cU, 0x100000d4U, 0x41000370U, 0xc0000000U, 0U},
        {0x10000058U, 0x10000058U, 0x20000100U | (divider - 1U), 0U, 0x10000000U},
        {0xffffffffU, 0xffffffffU, 0U, 0U, 0U}
    };
    if (divider < 3U || divider > 256U || smp > 31U || g_nor_rom_meta[11] != expected_dev ||
        s_spl_reference[0x40U / 4U] != 0x45474e49U ||
        s_spl_reference[0x44U / 4U] != 252U ||
        s_spl_reference[0x48U / 4U] != 792000000U ||
        s_spl_reference[0x4cU / 4U] != 0x95073310U ||
        s_spl_reference[0x50U / 4U] != expected_dev ||
        s_spl_reference[0x54U / 4U] != 0U || s_spl_reference[0x58U / 4U] != 0U ||
        s_spl_reference[0x5cU / 4U] != 0U ||
        memcmp(&s_spl_reference[0x60U / 4U], desc, sizeof(desc)) != 0) { return -1; }
    for (i = (0x60U + sizeof(desc)) / 4U; i < 0x13cU / 4U; ++i) {
        if (s_spl_reference[i] != 0U) { return -1; }
    }
    ++s_controls;
    LOG("CONTROL stage=rom_probe result=PASS spl_crc32=%08lx rtos_crc32=%08lx pattern_crc32=%08lx",
        (unsigned long)g_nor_rom_meta[5], (unsigned long)g_nor_rom_meta[14],
        (unsigned long)g_nor_rom_meta[10]);
    LOG("ROM_BOOT_ENV divider=%lu smp=%lu SFCCDR_ENV=%08lx DEV_CONF=%08lx result=PASS",
        (unsigned long)divider, (unsigned long)smp,
        (unsigned long)(0x20000100U | (divider - 1U)), (unsigned long)expected_dev);
    LOG("ROM_BOOT_RESULT result=PASS_ENTRY flash_spl_crc32=PASS rtos_crc32=PASS pattern_crc32=PASS loaded_spl_check=NOT_MEASURED repeats=1");
    return 0;
}

int main(void)
{
    uint32_t cpu = 0U, apll = 0U, sclk_a = 0U, mpll = 0U, extal = 0U;
    uint32_t i;
    int result = -1;
    error_code_t ret;
    s_dropped_start = im_log_get_dropped_count();
    LOG("NOR_BOOT_SCAN_V1 mode=%lu frequencies=%lu passes=%u rounds=%u smps=32 apll_hz=792000000 ce=0/0/0 reader=%s ce_policy=LEGACY_ENV_ZERO scope=SDK_TWO_STAGE_ROM_SINGLE_AND_SPL_QUAD_DMA",
        (unsigned long)g_nor_rom_meta[2], (unsigned long)FREQUENCIES,
        NOR_SCAN_PASSES, NOR_SCAN_ROUNDS, NS_READER_CONTRACT);
    ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_CCLK, &cpu);
    if (ret == IM_OK) { ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_APLL, &apll); }
    if (ret == IM_OK) { ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_SCLK_A, &sclk_a); }
    if (ret == IM_OK) { ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_MPLL, &mpll); }
    if (ret == IM_OK) { ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_EXTAL, &extal); }
    LOG("CLOCKS cpu_hz=%lu apll_hz=%lu sclk_a_hz=%lu mpll_hz=%lu extal_hz=%lu error=%d",
        (unsigned long)cpu, (unsigned long)apll, (unsigned long)sclk_a,
        (unsigned long)mpll, (unsigned long)extal, ret);
    if (ret != IM_OK || apll == 0U || sclk_a != apll || extal != 24000000U ||
        cpu != 792000000U || apll != 792000000U ||
        g_nor_rom_meta[0] != META_MAGIC || g_nor_rom_meta[1] != 1U ||
        g_nor_rom_meta[2] > 1U || g_nor_rom_meta[6] <= 0x800U ||
        g_nor_rom_meta[6] > SLOT_BYTES || (g_nor_rom_meta[6] & 63U) != 0U ||
        g_nor_rom_meta[7] != NOR_PROFILE_JEDEC_ID ||
        g_nor_rom_meta[8] != 0x200000U || g_nor_rom_meta[9] != PATTERN_BYTES ||
        g_nor_rom_meta[12] != 0x100000U || g_nor_rom_meta[13] < 0x134U ||
        g_nor_rom_meta[13] > MAX_RTOS_BYTES || (g_nor_rom_meta[13] & 3U) != 0U ||
        (uint64_t)g_nor_rom_meta[12] + g_nor_rom_meta[13] > g_nor_rom_meta[8] ||
        g_nor_rom_meta[15] != 0U || FREQUENCIES == 0U || FREQUENCIES > 16U ||
        NOR_SCAN_PASSES < 1U || NOR_SCAN_PASSES > 2U ||
        NOR_SCAN_ROUNDS < 1U || NOR_SCAN_ROUNDS > 10U) { goto out; }
    s_apll_hz = apll;
    for (i = 0U; i < FREQUENCIES; ++i) {
        uint32_t j;
        if (s_dividers[i] < 3U || s_dividers[i] > 256U ||
            s_dividers[i] > (s_apll_hz / 2U) / 1000000U || ce_bits(s_dividers[i]) == UINT32_MAX) { goto out; }
        for (j = 0U; j < i; ++j) { if (s_dividers[i] == s_dividers[j]) { goto out; } }
    }
    if (nor_scan_profiles_validate() != 0) { LOG("DEVICE_FAIL reason=spl_profile_table"); goto out; }
    if (open_controller() != 0) { goto out; }
    if (identify() != 0) { goto out; }
    {
        uint32_t id = 0U;
        ns_trace_t trace;
        ns_qe_trace_t qe = {0};
        int qe_result = ns_read_id(&id, &trace);
        if (qe_result == NS_OK && id == s_profile.jedec_id && !s_generic_profile) {
            qe_result = ns_prepare_quad(&s_profile, &qe);
        }
        if (qe_result != NS_OK || id != s_profile.jedec_id) {
            if (qe_result == NS_DRIVE) {
                LOG("DRIVE_STRENGTH_NOT_QUALIFIED configuration=%02lx required=75_100_150_percent; drive register is not modified", (unsigned long)qe.configuration);
            }
            LOG("QUAD_PREPARE_FAIL id=%06lx expected=%06lx error=%d", (unsigned long)id,
                (unsigned long)s_profile.jedec_id, qe_result);
            goto out;
        }
        if (!s_generic_profile && s_profile.jedec_id == 0x852018U) {
            LOG("PY25Q128HA_CONFIG value=%02lx drive_code=%lu quad_133MHz_condition=PASS register_writes=0",
                (unsigned long)qe.configuration, (unsigned long)((qe.configuration >> 5U) & 3U));
        }
        if (!s_generic_profile) {
            LOG("QE before=%02lx after=%02lx writes=%lu volatile=%lu array_writes=0",
                (unsigned long)qe.before, (unsigned long)qe.after,
                (unsigned long)qe.writes, (unsigned long)qe.volatile_write);
        }
    }
    if (capture_reference() != 0) { LOG("REFERENCE_FAIL; abort"); goto out; }
    if (s_generic_profile) {
        trial_t trial = {0};
        int error = ns_configure(CONTROL_DIV, 0U, CONTROL_CE);
        if (error == NS_OK) { error = dma_round(&trial); }
        LOG("GENERIC_QUAD_CHECK result=%s bytes=%lu crc32=%08lx expected_crc32=%08lx physical_crc32=%08lx error=%d",
            error == NS_OK ? "PASS" : "FAIL", (unsigned long)s_rtos_bytes,
            (unsigned long)trial.crc32, (unsigned long)g_nor_rom_meta[14],
            (unsigned long)trial.physical_crc32, error == NS_OK ? 0 : trial.error != 0 ? trial.error : error);
        if (error != NS_OK) {
            LOG("GENERIC_PROTOCOL_NOT_CONFIRMED cause=%s; check protocol, QE and control timing; flash_state_unchanged=1",
                trial.cause != NULL ? trial.cause : "configure");
            goto out;
        }
        /* Restore ROM FIFO31 after the DMA baseline, before control reads. */
        if (configure_control() != 0) { goto out; }
    }
    if (g_nor_rom_meta[2] == 1U) {
        if (boot_check() != 0) { LOG("ROM_ENV_FAIL; abort"); goto out; }
    } else {
        for (i = 0U; i < FREQUENCIES; ++i) {
            LOG("PLAN index=%lu divider=%lu sclk_hz=%lu CE=0/0/0 DEV_CONF=00000007 limit=%s",
                (unsigned long)i, (unsigned long)s_dividers[i],
                (unsigned long)pin_sclk_hz(s_dividers[i]),
                frequency_limit(s_dividers[i]));
        }
        if (scan() != 0) { goto out; }
    }
    result = 0;
out:
    if (s_open) {
        if (s_address_restore_needed && select_address_bytes(s_rom_address_bytes) != 0) {
            LOG("ADDRESS_RESTORE_FAIL target_bytes=%lu", (unsigned long)s_rom_address_bytes);
            result = -1;
        }
        if (ns_stop() != NS_OK) { result = -1; }
        (void)im_sfc_deinit(&s_sfc);
    }
    if (im_log_flush() != IM_OK || s_log_error != 0 || im_log_get_dropped_count() != s_dropped_start) {
        result = -1;
    }
    LOG("LOG_HEALTH dropped=%lu flush=%d",
        (unsigned long)(im_log_get_dropped_count() - s_dropped_start), s_log_error ? -1 : 0);
    LOG("SCAN_END mode=%lu results=%lu failed=%lu skipped=%lu recovery=%lu controls=%lu",
        (unsigned long)g_nor_rom_meta[2], (unsigned long)s_results, (unsigned long)s_failed,
        (unsigned long)s_skipped, (unsigned long)s_recoveries, (unsigned long)s_controls);
    if (s_log_error != 0 || im_log_get_dropped_count() != s_dropped_start) { result = -1; }
    if (result == 0) { LOG("NOR_BOOT_SCAN COMPLETE"); }
    else { LOG("NOR_BOOT_SCAN ABORT; discard partial qualification maps"); }
    return result;
}
