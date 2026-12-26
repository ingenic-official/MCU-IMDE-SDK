/* Current-board ROM protocol screening, not an execution of immutable ROM code.
 * Known parts write block16 during preparation; unknown parts stay read-only. */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "hal_cpm.h"
#include "im_log.h"
#include "im_sfc.h"
#include "im_time.h"
#include "ll_cpm.h"
#include "sfc_perform_common.h"
#include "v1_cpu.h"
#include "rom_reader.h"
#include "nand_identity.h"
#include "nand_boot_scan.h"
#include "nand_scan_device.h"

#define PAGE_WORDS 512U
#define PAGE_BYTES 2048U
#define BLOCK_PAGES 64U
#define BLOCK_ROW 1024U
#define SLOT_BYTES 32768U
#define PREP_TIMEOUT 2000U
#define META_MAGIC 0x52534d50U

/* Patched by the host packer using the ELF symbol, never by target flash writes.
 * magic,version,mode(0 scan/1 real-ROM boot check),divider,smp,SPL body CRC32,
 * SPL declared bytes,PSRAM profile(0 efuse/1 fixed APS256XXN), expected env CE.
 * Metadata version 2 binds real-ROM probes to their selected CE fields. */
const volatile uint32_t g_nand_rom_scan_meta[9] __attribute__((used,aligned(4))) = {
    META_MAGIC, 2U, 0U, 10U, 8U, 0U, 0U, 0U, 0x0ae0U
};
const uint32_t g_nand_boot_dividers[] = { NAND_BOOT_SCAN_DIVIDERS };
#define FREQUENCIES (sizeof(g_nand_boot_dividers) / sizeof(g_nand_boot_dividers[0]))
const uint32_t g_nand_boot_frequency_count = FREQUENCIES;
static im_sfc_t s_sfc;
static bool s_open;
static const nand_spl_flash_t *s_chip;
static nand_spl_flash_t s_generic_chip;
static bool s_generic;
static nand_id_trace_t s_id;
/* The packer supplies an independent RTOS dataset and its expected CRC. */
extern const volatile uint32_t g_spl_scan_meta[12];
static uint32_t s_ref[SLOT_BYTES / 4U] __attribute__((aligned(128)));
static uint32_t s_spl[SLOT_BYTES / 4U] __attribute__((aligned(128)));
static uint32_t s_block[BLOCK_PAGES * PAGE_WORDS] __attribute__((aligned(128)));
static uint32_t s_pattern[PAGE_WORDS] __attribute__((aligned(128)));
static rom_io_trace_t s_traces[BLOCK_PAGES];
static uint32_t s_length;
static uint32_t s_pattern_crc;
uint32_t g_nand_rom_controls, g_nand_rom_results, g_nand_rom_failed;
uint32_t g_nand_rom_recoveries, g_nand_rom_fallbacks;
char g_nand_rom_qualified_map[FREQUENCIES][33];
nand_rom_timing_t g_nand_rom_timing[FREQUENCIES][32];
uint32_t g_nand_rom_bytes_per_round;
static char s_maps[2][FREQUENCIES][33];

static uint32_t sclk_hz(uint32_t divider)
{
    return NAND_BOOT_PARENT_HZ / (2U * divider);
}

typedef struct {
    const char *result;
    const char *set;
    uint32_t page, word, got, expected, round;
    uint32_t spl_us, pattern_us, fallback;
    int error;
    rom_io_trace_t trace;
} trial_t;

static uint32_t crc_step(uint32_t crc, const void *buffer, uint32_t bytes)
{
    const uint8_t *p = buffer;
    while (bytes-- != 0U) {
        uint32_t i;
        crc ^= *p++;
        for (i = 0U; i < 8U; ++i) { crc = (crc >> 1U) ^ ((crc & 1U) ? 0xedb88320U : 0U); }
    }
    return crc;
}

static uint32_t crc32(const void *buffer, uint32_t bytes)
{ return ~crc_step(0xffffffffU, buffer, bytes); }

static void pattern(uint32_t page)
{
    static const uint32_t p[] = { 0U, 0x5a5a5a5aU, 0x55555555U,
        0xa5a5a5a5U, 0xaaaaaaaaU, 0xffffffffU };
    uint32_t i, seed = 0x7f4a7c15U ^ (page * 0x9e3779b9U);
    for (i = 0U; i < PAGE_WORDS; ++i) {
        seed = seed * 1664525U + 1013904223U;
        s_pattern[i] = i < 12U ? p[(page + i) % 6U] : seed;
    }
}

static error_code_t command(uint8_t cmd, uint32_t address, uint8_t width,
    uint8_t dummy, bool write, void *buffer, uint32_t bytes)
{
    im_sfc_direct_transfer_t t;
    (void)memset(&t, 0, sizeof(t));
    t.execution.direction = write ? HAL_SFC_DIRECTION_WRITE : HAL_SFC_DIRECTION_READ;
    t.execution.phase_count = 1U;
    t.execution.phases[0].phase.command_enabled = true;
    t.execution.phases[0].phase.command = cmd;
    t.execution.phases[0].phase.address_width = width;
    t.execution.phases[0].phase.dummy_cycles = dummy;
    t.execution.phases[0].phase.data_enabled = bytes != 0U;
    t.execution.phases[0].phase.data_endian = HAL_SFC_ENDIAN_LSB_FIRST;
    t.execution.phases[0].phase.word_unit = HAL_SFC_WORD_UNIT_1BYTE;
    t.execution.phases[0].phase.transfer_mode = HAL_SFC_TRANSFER_STANDARD_SPI;
    t.execution.phases[0].device_address = address;
    t.execution.data_transfer.operation_mode = HAL_SFC_OPERATION_CPU;
    t.execution.data_transfer.transfer_length = bytes;
    if (write) { t.buffers.tx_buffer = buffer; } else { t.buffers.rx_buffer = buffer; }
    return im_sfc_direct_transfer(&s_sfc, &t, PREP_TIMEOUT);
}

static error_code_t feature(uint8_t addr, uint32_t *value)
{ *value = 0U; return command(0x0fU, addr, 1U, 0U, false, value, 1U); }

static int id_read(void *context, uint8_t width, uint32_t *word)
{
    (void)context;
    return command(0x9fU, 0U, width, 0U, false, word, 3U);
}

/* Unknown IDs may use a read-only protocol screen; never program their Feature
 * registers or infer an ECC layout from another device. */
static int identify(void)
{
    uint8_t mid, did, extra;
    int result = nand_id_probe(id_read, NULL, &s_id);
    IM_LOGI("NAND_ID result=%s attempts=%lu raw0=%08lx raw1=%08lx error0=%d error1=%d addr_bytes=%u",
        result == NAND_ID_OK ? "KNOWN" : (result == NAND_ID_UNKNOWN ? "UNKNOWN" : "IO_ERROR"),
        (unsigned long)s_id.attempts, (unsigned long)s_id.raw[0], (unsigned long)s_id.raw[1],
        s_id.errors[0], s_id.errors[1], (unsigned int)s_id.address_width);
    if (result != NAND_ID_OK && result != NAND_ID_UNKNOWN) {
        IM_LOGE("DEVICE_FAIL reason=id_not_accepted; no feature writes or erase"); return -1;
    }
    mid = (uint8_t)s_id.word; did = (uint8_t)(s_id.word >> 8U); extra = (uint8_t)(s_id.word >> 16U);
    s_chip = nand_spl_flash_find(mid, did);
    s_generic = s_chip == NULL;
    if (s_chip == NULL) {
        if (nand_spl_flash_contains(mid, did)) {
            IM_LOGE("DEVICE_FAIL reason=unsupported_layout_or_ecc id=%02x:%02x:%02x; requires 2048-byte pages and supported SPL ECC; no feature writes or erase", mid, did, extra);
            return -1;
        }
        s_generic_chip = (nand_spl_flash_t){"UNKNOWN", (uint16_t)((mid << 8U) | did),
            PAGE_BYTES, 0U, 2U, 0U, 0U, 0U};
        s_chip = &s_generic_chip;
        IM_LOGW("This SPL table does not list Flash ID=%02x:%02x:%02x; continuing with a generic read-only scan. A pass does not mean the SPL supports this device.", mid, did, extra);
        IM_LOGW("SPL_SUPPORT=UNSUPPORTED id=%02x:%02x:%02x source=BUNDLED_SPL_TABLE protocol=GENERIC_READ_ONLY ECC=NOT_DECODED feature_writes=0 array_writes=0", mid, did, extra);
        IM_LOGI("GENERIC_LAYOUT page_bytes=2048 column_bytes=2 pages_per_block=UNKNOWN block_operations=NONE; require SPL/RTOS CRC checks before scan");
    } else {
        IM_LOGI("SPL_SUPPORT=TABLE_ENTRY id=%02x:%02x source=BUNDLED_SPL_TABLE", mid, did);
    }
    IM_LOGI("NAND_DEVICE name=%s id=%02x:%02x:%02x addr_bytes=%u page_bytes=%lu pages_per_block=%s block_count=UNKNOWN geometry_source=%s",
        s_chip->name, mid, did, extra, (unsigned int)s_id.address_width,
        (unsigned long)s_chip->page_size, s_generic ? "UNKNOWN" : "64",
        s_generic ? "GENERIC_2K_CANDIDATE" : "SPL_FAST_BOOT_LAYOUT");
    /* The combined scan is destructive during ROM-stage preparation. Require
     * the later SPL protocol/ECC profile before the reserved-block erase. */
    if (!s_generic && nand_scan_device_profile(s_chip->id) == NULL) {
        IM_LOGE("DEVICE_FAIL reason=no_current_SPL_protocol_profile id=%04x; no feature writes or erase",
            (unsigned int)s_chip->id);
        return -1;
    }
    return 0;
}

static error_code_t ready(uint32_t *status)
{
    uint64_t start = sys_time_get_us();
    do {
        error_code_t ret = feature(0xc0U, status);
        if (ret != IM_OK) { return ret; }
        if ((*status & 1U) == 0U) { return IM_OK; }
    } while (sys_time_get_us() - start < 2000000U);
    return IM_ERR_TIMEOUT;
}

static error_code_t open_low(void)
{
    hal_sfc_clock_config_t clk;
    im_sfc_config_t cfg;
    error_code_t ret = hal_sfc_clock_default_get(&clk);
    if (ret == IM_OK) { ret = hal_cpm_clk_enable(clk.clock_id); }
    if (ret == IM_OK) { ret = hal_cpm_clk_enable(clk.gate_id); }
    if (ret == IM_OK) {
        ll_cpm_set_sfc_device_clock(CPM_SFC_DEVICE_CLOCK_DIV_CLK);
        ret = hal_cpm_clk_set_parent(HAL_CPM_ID_CLK_CGU_SFC, HAL_CPM_ID_CLK_SCLK_A);
    }
    if (ret == IM_OK) { ret = im_sfc_config_default(&cfg); }
    if (ret == IM_OK) { ret = sfc_perform_apply_board_timing(&cfg); }
    if (ret != IM_OK) { return ret; }
    /* APLL792 / 8 = 99MHz device clock, 49.5MHz on the Flash pin. */
    cfg.clock.default_rate_hz = NAND_BOOT_PARENT_HZ / 8U;
    cfg.device_config.sample_delay = 4U;
    cfg.device_config.ce_hold_time = HAL_SFC_CE_1_CYCLE;
    cfg.device_config.ce_setup_time = HAL_SFC_CE_1_CYCLE;
    cfg.device_config.ce_deselect_interval = HAL_SFC_CE_4_CYCLES;
    cfg.use_irq = false;
    ret = im_sfc_init(&s_sfc, &cfg);
    if (ret == IM_OK) {
        s_open = true;
        /* Check the actual source/divider before ID/Feature/array writes.
         * Keep the SDK FIFO32 preparation path until capture_spl(). */
        if ((rom_reader_sfccdr() & ~(1U << 29U)) != 0x00000107U) {
            IM_LOGE("PREP_FAIL stage=clock_config divider=8 smp=4 SFCCDR=%08lx DEV_CONF=%08lx",
                (unsigned long)rom_reader_sfccdr(),
                (unsigned long)rom_reader_dev_conf());
            return IM_ERR_IO;
        }
        IM_LOGI("PREP_CLOCK divider=8 sclk_hz=%lu smp=4 SFCCDR=%08lx DEV_CONF=%08lx",
            (unsigned long)sclk_hz(8U), (unsigned long)rom_reader_sfccdr(),
            (unsigned long)rom_reader_dev_conf());
    }
    return ret;
}

static int prepare(void)
{
    uint32_t a0 = 0U, b0 = 0U, expected_b0, status = 0U, mark, page, crc = 0xffffffffU;
    if (s_chip == NULL || s_generic) { return -1; }
    if (feature(0xa0U, &a0) != IM_OK || feature(0xb0U, &b0) != IM_OK) {
        IM_LOGE("PREP_FAIL stage=feature_read; no erase"); return -1;
    }
    a0 &= ~0x1cU;
    b0 = nand_scan_b0_value(s_chip->id, (uint8_t)b0);
    expected_b0 = b0;
    uint8_t required_b0_mask = nand_scan_required_b0_mask(s_chip->id);
    if (command(0x1fU, 0xa0U, 1U, 0U, true, &a0, 1U) != IM_OK ||
        command(0x1fU, 0xb0U, 1U, 0U, true, &b0, 1U) != IM_OK ||
        feature(0xa0U, &a0) != IM_OK || feature(0xb0U, &b0) != IM_OK) {
        IM_LOGE("PREP_FAIL stage=feature_io; no erase"); return -1;
    }
    /* Match the SPL B0 write value. ECC is always enabled on 2G XCSP parts;
     * only verify the QE readback. */
    if ((a0 & 0x1cU) != 0U || (b0 & required_b0_mask) != required_b0_mask) {
        IM_LOGE("PREP_FAIL stage=feature_verify A0=%02lx B0=%02lx written_B0=%02lx required_mask=%02x; no erase",
            (unsigned long)a0, (unsigned long)b0, (unsigned long)expected_b0, (unsigned int)required_b0_mask); return -1;
    }
    IM_LOGI("PREP NAND=%s id=%02x:%02x B0=%02lx low_sclk_hz=%lu smp=4",
        s_chip->name, (unsigned int)(s_id.word & 255U), (unsigned int)((s_id.word >> 8U) & 255U),
        (unsigned long)b0, (unsigned long)sclk_hz(8U));
    /* Refuse to erase either of the two marked manufacturer bad-block pages. */
    for (page = 0U; page < 2U; ++page) {
        mark = 0U;
        if (command(0x13U, BLOCK_ROW + page, 3U, 0U, false, NULL, 0U) != IM_OK ||
            ready(&status) != IM_OK ||
            command(0x03U, PAGE_BYTES, 2U, 8U, false, &mark, 1U) != IM_OK ||
            (mark & 255U) != 255U) {
            IM_LOGE("PREP_FAIL stage=bad_block page=%lu marker=%02lx; no erase", (unsigned long)page, (unsigned long)(mark & 255U));
            return -1;
        }
    }
    IM_LOGI("PREP ERASE_ONCE block=16 range=00200000..0021ffff");
    if (command(0x06U, 0U, 0U, 0U, false, NULL, 0U) != IM_OK ||
        command(0xd8U, BLOCK_ROW, 3U, 0U, false, NULL, 0U) != IM_OK ||
        ready(&status) != IM_OK || (status & 4U) != 0U) { return -1; }
    for (page = 0U; page < BLOCK_PAGES; ++page) {
        pattern(page);
        crc = crc_step(crc, s_pattern, PAGE_BYTES);
        if (command(0x06U, 0U, 0U, 0U, false, NULL, 0U) != IM_OK ||
            command(0x02U, 0U, 2U, 0U, true, s_pattern, PAGE_BYTES) != IM_OK ||
            command(0x10U, BLOCK_ROW + page, 3U, 0U, false, NULL, 0U) != IM_OK ||
            ready(&status) != IM_OK || (status & 8U) != 0U) {
            IM_LOGE("PREP_FAIL stage=program page=%lu status=%02lx", (unsigned long)page, (unsigned long)status); return -1;
        }
    }
    s_pattern_crc = ~crc;
    IM_LOGI("PREP written_pages=64 expected_crc32=%08lx verified=0", (unsigned long)s_pattern_crc);
    return 0;
}

/* Interrupts stay masked for one complete dataset read, like ROM. Logs and
 * comparisons run afterward. A failed high-speed transaction has a 20ms guard. */
static int read_set(bool spl, uint32_t *dst, trial_t *r)
{
    uint32_t page, pages = spl ? (s_length + PAGE_BYTES - 1U) / PAGE_BYTES : BLOCK_PAGES;
    uint32_t remaining = spl ? s_length / 4U : BLOCK_PAGES * PAGE_WORDS;
    uintptr_t saved = v1_cpu_irq_save();
    int ret = 0;
    r->set = spl ? "spl" : "pattern";
    for (page = 0U; page < pages; ++page) {
        uint32_t words = remaining > PAGE_WORDS ? PAGE_WORDS : remaining;
        r->page = page;
        r->error = rom_reader_page((spl ? 0U : BLOCK_ROW) + page,
                                   dst + page * PAGE_WORDS, words, &r->trace);
        s_traces[page] = r->trace;
        r->fallback += r->trace.fallback;
        if (spl) { r->spl_us += r->trace.read_us; } else { r->pattern_us += r->trace.read_us; }
        if (r->error != ROM_IO_OK) {
            r->result = r->error == ROM_IO_FIFO ? "FAIL_FIFO" : "FAIL_IO";
            ret = -1; break;
        }
        remaining -= words;
    }
    v1_cpu_irq_restore(saved);
    return ret;
}

static int compare(bool spl, const uint32_t *data, trial_t *r)
{
    uint32_t page, i, pages = spl ? (s_length + PAGE_BYTES - 1U) / PAGE_BYTES : BLOCK_PAGES;
    for (page = 0U; page < pages; ++page) {
        const uint32_t *expected;
        uint32_t words = spl && page == pages - 1U ? (s_length - page * PAGE_BYTES) / 4U : PAGE_WORDS;
        if (spl) { expected = s_ref + page * PAGE_WORDS; }
        else { pattern(page); expected = s_pattern; }
        for (i = 0U; i < words; ++i) {
            if (data[page * PAGE_WORDS + i] != expected[i]) {
                r->set = spl ? "spl" : "pattern";
                r->page = page; r->word = i; r->got = data[page * PAGE_WORDS + i]; r->expected = expected[i];
                r->trace = s_traces[page];
                r->result = "FAIL_DATA"; return -1;
            }
        }
    }
    return 0;
}

static int low(void)
{ rom_reader_new_boot(); return rom_reader_configure(8U, 4U); }

static int capture_spl(void)
{
    trial_t r = {0};
    const uint8_t *raw = (const uint8_t *)s_ref;
    s_length = g_nand_rom_scan_meta[6];
    uint32_t actual_crc;
    int configured;
    if (s_length < 0x800U || s_length > SLOT_BYTES || s_length % 64U != 0U) {
        IM_LOGE("REFERENCE_ERROR set=spl cause=length bytes=%lu", (unsigned long)s_length); return -1;
    }
    /* SDK ID/Feature/program commands leave FIFO32: restore ROM FIFO31. */
    configured = low();
    if (configured != ROM_IO_OK) {
        IM_LOGE("REFERENCE_ERROR set=spl cause=configure error=%d", configured); return -1;
    }
    if (read_set(true, s_ref, &r) != 0 || r.fallback != 0U) {
        IM_LOGE("REFERENCE_ERROR set=spl cause=io page=%lu error=%d status=%02lx fallback=%lu moved_words=%lu SR=%08lx SFCCDR=%08lx DEV_CONF=%08lx",
            (unsigned long)r.page, r.error, (unsigned long)r.trace.status,
            (unsigned long)r.fallback, (unsigned long)r.trace.moved_words,
            (unsigned long)r.trace.sr, (unsigned long)rom_reader_sfccdr(),
            (unsigned long)rom_reader_dev_conf()); return -1;
    }
    if (s_ref[4] != s_length || raw[8] != 0U || raw[10] != 2U || raw[11] != 2U) {
        IM_LOGE("REFERENCE_ERROR set=spl cause=header"); return -1;
    }
    actual_crc = crc32(raw + 0x800U, s_length - 0x800U);
    if (actual_crc != g_nand_rom_scan_meta[5]) {
        IM_LOGE("REFERENCE_ERROR set=spl cause=crc actual_crc32=%08lx expected_crc32=%08lx",
            (unsigned long)actual_crc, (unsigned long)g_nand_rom_scan_meta[5]); return -1;
    }
    IM_LOGI("SPL_REFERENCE bytes=%lu pages=%lu body_crc32=%08lx verified=1",
        (unsigned long)s_length, (unsigned long)((s_length + 2047U) / 2048U), (unsigned long)g_nand_rom_scan_meta[5]);
    return 0;
}

/* Unknown parts never enter prepare(). Confirm the fixed 2KiB page-addressing
 * protocol against independent packed data at 1MiB as well as the SPL CRC.
 * This proves these reads, not physical block geometry or an ECC status map. */
static int generic_layout_check(void)
{
    uint32_t offset = g_spl_scan_meta[6], bytes = g_spl_scan_meta[7];
    uint32_t row = offset / PAGE_BYTES, remaining = bytes, crc = 0xffffffffU;
    if (g_spl_scan_meta[0] != 0x53534d50U || g_spl_scan_meta[1] != 1U ||
        offset != 0x100000U || bytes < 0x134U || bytes > 256U * 1024U ||
        (bytes & 3U) != 0U || low() != ROM_IO_OK) { return -1; }
    while (remaining != 0U) {
        rom_io_trace_t trace;
        uint32_t count = remaining > PAGE_BYTES ? PAGE_BYTES : remaining;
        (void)memset(s_pattern, 0xa5, sizeof(s_pattern));
        if (rom_reader_page(row++, s_pattern, count / 4U, &trace) != ROM_IO_OK ||
            trace.fallback != 0U) { return -1; }
        crc = crc_step(crc, s_pattern, count);
        remaining -= count;
    }
    crc = ~crc;
    IM_LOGI("GENERIC_LAYOUT_CHECK result=%s page_bytes=2048 column_bytes=2 pages_per_block=UNKNOWN reference_bytes=%lu crc32=%08lx expected_crc32=%08lx feature_writes=0 array_writes=0",
        crc == g_spl_scan_meta[8] ? "PASS" : "FAIL", (unsigned long)bytes,
        (unsigned long)crc, (unsigned long)g_spl_scan_meta[8]);
    return crc == g_spl_scan_meta[8] ? 0 : -1;
}

static int control(const char *where, int32_t pass, uint32_t divider)
{
    trial_t r = {0};
    if (low() != ROM_IO_OK || read_set(true, s_spl, &r) != 0 || compare(true, s_spl, &r) != 0 ||
        (!s_generic && (read_set(false, s_block, &r) != 0 || compare(false, s_block, &r) != 0 ||
        crc32(s_block, sizeof(s_block)) != s_pattern_crc)) || r.fallback != 0U) {
        IM_LOGE("CONTROL_FAIL where=%s set=%s page=%lu", where, r.set ? r.set : "config", (unsigned long)r.page); return -1;
    }
    ++g_nand_rom_controls;
    IM_LOGI("CONTROL_PASS where=%s pass=%ld divider=%lu pattern_crc32=%08lx spl_body_crc32=%08lx",
        where, (long)pass, (unsigned long)divider, (unsigned long)s_pattern_crc, (unsigned long)g_nand_rom_scan_meta[5]);
    return 0;
}

static int recover(uint32_t pass, uint32_t divider, uint32_t smp, const trial_t *failed)
{
    rom_io_trace_t t;
    uint32_t words = PAGE_WORDS, row, i;
    bool spl = strcmp(failed->set, "spl") == 0;
    const uint32_t *expected;
    if (low() != ROM_IO_OK) { return -1; }
    row = (spl ? 0U : BLOCK_ROW) + failed->page;
    if (spl) {
        uint32_t remaining = s_length / 4U - failed->page * PAGE_WORDS;
        if (remaining < words) { words = remaining; }
        expected = s_ref + failed->page * PAGE_WORDS;
    } else { pattern(failed->page); expected = s_pattern; }
    if (rom_reader_page(row, s_spl, words, &t) != ROM_IO_OK || t.fallback != 0U) { return -1; }
    for (i = 0U; i < words; ++i) { if (s_spl[i] != expected[i]) { return -1; } }
    ++g_nand_rom_recoveries;
    IM_LOGI("RECOVERY pass=%lu divider=%lu smp=%lu set=%s page=%lu result=PASS",
        (unsigned long)pass, (unsigned long)divider, (unsigned long)smp,
        failed->set, (unsigned long)failed->page);
    return 0;
}

static int scan(void)
{
    uint32_t pass, f, step, round;
    uint32_t qualified[FREQUENCIES] = {0U};
    (void)memset(s_maps, '?', sizeof(s_maps));
    for (pass = 0U; pass < ROM_SCAN_PASSES; ++pass) {
        for (f = 0U; f < FREQUENCIES; ++f) {
            s_maps[pass][f][32] = '\0';
            for (step = 0U; step < 32U; ++step) {
                uint32_t smp = pass == 0U ? step : 31U - step;
                trial_t r = {0};
                r.result = "PASS";
                r.set = "spl";
                if (low() != ROM_IO_OK || rom_reader_configure_ce(g_nand_boot_dividers[f], smp, NAND_SCAN_CE_BITS) != ROM_IO_OK) { return -1; }
                rom_reader_new_boot();
                for (round = 0U; round < ROM_SCAN_ROUNDS; ++round) {
                    uint32_t i;
                    r.round = round;
                    /* Inverted reference prevents stale buffers from passing. */
                    for (i = 0U; i < s_length / 4U; ++i) { s_spl[i] = ~s_ref[i]; }
                    if (read_set(true, s_spl, &r) != 0 || compare(true, s_spl, &r) != 0) { break; }
                    if (!s_generic) {
                        for (i = 0U; i < BLOCK_PAGES * PAGE_WORDS; ++i) { s_block[i] = 0xdeadbeefU; }
                        if (read_set(false, s_block, &r) != 0 || compare(false, s_block, &r) != 0) { break; }
                    }
                }
                if (strcmp(r.result, "PASS") == 0 && r.fallback != 0U) { r.result = "PASS_FALLBACK"; }
                s_maps[pass][f][smp] = strcmp(r.result, "PASS") == 0 ? 'P' : 'F';
                if (s_maps[pass][f][smp] == 'P') {
                    g_nand_rom_timing[f][smp].samples += ROM_SCAN_ROUNDS;
                    g_nand_rom_timing[f][smp].read_sum_us += r.spl_us + r.pattern_us;
                }
                ++g_nand_rom_results;
                if (s_maps[pass][f][smp] == 'F') { ++g_nand_rom_failed; }
                /* Count every status-timeout fallback, even if the same trial
                 * later fails its data or transport check. */
                g_nand_rom_fallbacks += r.fallback;
                IM_LOGI("RESULT pass=%lu divider=%lu sclk_hz=%lu smp=%lu result=%s round=%lu set=%s page=%lu word=%lu got=%08lx expected=%08lx error=%d status=%02lx polls=%lu fallback=%lu moved=%lu SR=%08lx SFCCDR=%08lx DEV_CONF=%08lx spl_us=%lu pattern_us=%lu",
                    (unsigned long)pass, (unsigned long)g_nand_boot_dividers[f], (unsigned long)sclk_hz(g_nand_boot_dividers[f]),
                    (unsigned long)smp, r.result, (unsigned long)r.round, r.set,
                    (unsigned long)r.page, (unsigned long)r.word, (unsigned long)r.got, (unsigned long)r.expected,
                    r.error, (unsigned long)r.trace.status, (unsigned long)r.trace.status_polls,
                    (unsigned long)r.fallback, (unsigned long)r.trace.moved_words, (unsigned long)r.trace.sr,
                    (unsigned long)rom_reader_sfccdr(), (unsigned long)rom_reader_dev_conf(),
                    (unsigned long)r.spl_us, (unsigned long)r.pattern_us);
                if (s_maps[pass][f][smp] == 'F' && recover(pass, g_nand_boot_dividers[f], smp, &r) != 0) { return -1; }
            }
            if (control("frequency_end", (int32_t)pass, g_nand_boot_dividers[f]) != 0) { return -1; }
            IM_LOGI("SWEEP pass=%lu divider=%lu map=%s", (unsigned long)pass, (unsigned long)g_nand_boot_dividers[f], s_maps[pass][f]);
        }
    }
    if (control("after_scan", -1, 0U) != 0) { return -1; }
    IM_LOGI("--------------");
    IM_LOGI("BootROM SPL load: target SFC frequency / SMP scan summary");
    IM_LOGI("Detected Flash model, actual ID and page/block geometry follow.");
    IM_LOGI("FLASH_SUMMARY stage=ROM name=%s id=%02x:%02x:%02x page_bytes=%lu pages_per_block=%s block_count=UNKNOWN SPL_SUPPORT=%s ECC=%s",
        s_chip->name, (unsigned int)(s_id.word & 255U), (unsigned int)((s_id.word >> 8U) & 255U),
        (unsigned int)((s_id.word >> 16U) & 255U), (unsigned long)s_chip->page_size,
        s_generic ? "UNKNOWN" : "64", s_generic ? "UNSUPPORTED" : "TABLE_ENTRY",
        s_generic ? "NOT_DECODED" : "SPL_TABLE");
    IM_LOGI("--------------");
    IM_LOGI("sclk_hz is the Flash SCLK pin frequency in Hz, not the SFC device clock.");
    if (s_generic) {
        IM_LOGI("Unlisted devices use read-only scanning: each round reads the full SPL; no 64-page pattern is used, ECC is not decoded, and block layout is unknown. P does not indicate SPL support.");
        IM_LOGI("GENERIC_READ_ONLY passes=%u rounds=%u dataset=FULL_SPL pattern=NONE pages_per_block=UNKNOWN SPL_SUPPORT=UNSUPPORTED ECC=NOT_DECODED", ROM_SCAN_PASSES, ROM_SCAN_ROUNDS);
    } else {
        IM_LOGI("This scan uses passes=%u and rounds=%u; each round reads the full SPL and a 64-page data pattern.", ROM_SCAN_PASSES, ROM_SCAN_ROUNDS);
        IM_LOGI("Scan mode: passes=%u rounds=%u; each round reads the full SPL and a 64-page pattern.", ROM_SCAN_PASSES, ROM_SCAN_ROUNDS);
    }
    IM_LOGI("P=all configured reads passed; candidate only. F=at least one read failed.");
    if (ROM_SCAN_PASSES == 1U && ROM_SCAN_ROUNDS == 1U) {
        IM_LOGI("SINGLE_READ_SCREENING: one dataset read per frequency/SMP; initial candidates only");
    }
    IM_LOGI("Any status-timeout fallback is F and counted separately; it cannot qualify as a P.");
    IM_LOGI("SMP results are listed without an automatic recommendation; user-selected settings still require repeated real BootROM cold starts.");
    IM_LOGI("This scanner does not execute immutable ROM code. Require scan completion and no log loss before using the results.");
    IM_LOGI("This stage shows single-line statistics only; use qualified_map in the final two-stage summary.");
    IM_LOGI("The final joint summary reports both stage throughputs for every joint-passing SMP.");
    IM_LOGI("--------------");
    IM_LOGI("Both stages use SPL ENV default CE=0/0/1; SDK timing values do not override the scan.");
    IM_LOGI("Preparation/reference/recovery retain conservative CE; a measured P is not datasheet timing certification.");
    IM_LOGI("scan_status: MEASURED_CANDIDATE=measured candidate; NO_PASS=no passing SMP; EXPERIMENT_ONLY=above a known clock limit.");
    IM_LOGI("REFERENCE_LIMIT_NOT_VERIFIED: this device clock limit is unverified; P is an experimental result only.");
    IM_LOGI("--------------");
    for (f = 0U; f < FREQUENCIES; ++f) {
        char map[33];
        uint32_t smp;
        for (smp = 0U; smp < 32U; ++smp) {
            map[smp] = 'P';
            for (pass = 0U; pass < ROM_SCAN_PASSES; ++pass) {
                char c = s_maps[pass][f][smp];
                if (c == 'F') { map[smp] = 'F'; }
                else if (c != 'P') { map[smp] = 'F'; }
            }
            if (map[smp] == 'P') { ++qualified[f]; }
            g_nand_rom_qualified_map[f][smp] = map[smp];
        }
        map[32] = '\0';
        g_nand_rom_qualified_map[f][32] = '\0';
        uint32_t divider = g_nand_boot_dividers[f];
        const char *status = nand_scan_result_status(nand_scan_device_profile(s_chip->id),
            qualified[f], divider, NAND_BOOT_PARENT_HZ);
        IM_LOGI("TABLE divider=%lu sclk_hz=%lu ce=0/0/1 base_dev_conf=%08lx ce_policy=%s passed_smps=%lu scan_status=%s",
            (unsigned long)divider, (unsigned long)sclk_hz(divider),
            (unsigned long)(NAND_SCAN_CE_BITS | 7U), NAND_SCAN_CE_POLICY,
            (unsigned long)qualified[f], status);
        IM_LOGI("--------------");
    }
    return 0;
}

int nand_rom_scan_stage(void)
{
    uint32_t cpu = 0U, apll = 0U, extal = 0U, f;
    uint32_t dropped = im_log_get_dropped_count();
    int result = -1;
    error_code_t ret;
    (void)memset(g_nand_rom_timing, 0, sizeof(g_nand_rom_timing));
    g_nand_rom_bytes_per_round = 0U;
    IM_LOGI("BOOTROM_READ_SCAN_V1 mode=%lu frequencies=%lu passes=%u rounds=%u smps=32 identity=SPL_TABLE_OR_GENERIC_READ_ONLY ce_policy=%s scope=%s",
        (unsigned long)g_nand_rom_scan_meta[2], (unsigned long)FREQUENCIES, ROM_SCAN_PASSES, ROM_SCAN_ROUNDS,
        g_nand_rom_scan_meta[2] == 0U ? NAND_SCAN_CE_POLICY : "ENV_SELECTED",
        g_nand_rom_scan_meta[2] == 0U ? "ROM_PROTOCOL_SDK_SCAN" : "REAL_ROM_ENTRY_CHECK");
    ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_CCLK, &cpu);
    if (ret == IM_OK) { ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_APLL, &apll); }
    if (ret == IM_OK) { ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_EXTAL, &extal); }
    IM_LOGI("CLOCKS cpu_hz=%lu apll_hz=%lu extal_hz=%lu error=%d",
        (unsigned long)cpu, (unsigned long)apll, (unsigned long)extal, ret);
    if (ret != IM_OK || cpu != 792000000U || apll != 792000000U || extal != 24000000U ||
        g_nand_rom_scan_meta[0] != META_MAGIC || g_nand_rom_scan_meta[1] != 2U || g_nand_rom_scan_meta[2] != 0U ||
        g_nand_rom_scan_meta[3] < 3U || g_nand_rom_scan_meta[3] > 256U || g_nand_rom_scan_meta[4] > 31U ||
        g_nand_rom_scan_meta[6] <= 0x800U || g_nand_rom_scan_meta[6] > SLOT_BYTES || g_nand_rom_scan_meta[6] % 64U != 0U ||
        g_nand_rom_scan_meta[7] > 1U || (g_nand_rom_scan_meta[8] & ~0x1fe0U) != 0U) { goto out; }
    for (f = 0U; f < FREQUENCIES; ++f) {
        if (g_nand_boot_dividers[f] < 3U || g_nand_boot_dividers[f] > 256U) { goto out; }
    }
    if (open_low() != IM_OK || identify() != 0) { goto out; }
    IM_LOGI("SCAN_TIMING scan_ce=0/0/1 control_ce=1/1/7 capacity=UNKNOWN");
    for (f = 0U; f < FREQUENCIES; ++f) {
        uint32_t divider = g_nand_boot_dividers[f];
        uint32_t ce = NAND_SCAN_CE_BITS;
        IM_LOGI("PLAN index=%lu divider=%lu sclk_hz=%lu env_sfccdr=%08lx CE=%lu/%lu/%lu fifo=31 extra_us=500",
            (unsigned long)f, (unsigned long)divider, (unsigned long)sclk_hz(divider),
            (unsigned long)(0x20000100U|(divider-1U)), (unsigned long)((ce>>11U)&3U),
            (unsigned long)((ce>>9U)&3U), (unsigned long)((ce>>5U)&15U));
    }
    if (!s_generic && prepare() != 0) { goto out; }
    if (capture_spl() != 0 || (s_generic && generic_layout_check() != 0)) {
        if (s_generic) {
            IM_LOGE("GENERIC_PROTOCOL_NOT_CONFIRMED stage=ROM requires=2048_BYTE_PAGE_2_BYTE_COLUMN; incompatible layout/protocol/control timing or data; no feature writes or erase");
        }
        goto out;
    }
    if (control("before_scan", -1, 0U) != 0) { goto out; }
    g_nand_rom_bytes_per_round = s_length + (s_generic ? 0U : (uint32_t)sizeof(s_block));
    IM_LOGI("BASELINE_VALID dataset=%s pattern_crc32=%08lx scan_writes=0; following scans are read-only",
        s_generic ? "SPL_ONLY" : "SPL_AND_PATTERN", (unsigned long)s_pattern_crc);
    if (scan() != 0) { goto out; }
    ret = im_log_flush();
    IM_LOGI("PHASE_LOG_HEALTH stage=ROM dropped=%lu flush=%d", (unsigned long)(im_log_get_dropped_count() - dropped), ret);
    if (ret != IM_OK || im_log_get_dropped_count() != dropped) { goto out; }
    result = 0;
out:
    if (s_open) { (void)im_sfc_deinit(&s_sfc); }
    IM_LOGI("PHASE_END stage=ROM result=%s results=%lu failed=%lu fallback=%lu recovery=%lu controls=%lu",
        result == 0 ? "PASS" : "FAIL", (unsigned long)g_nand_rom_results,
        (unsigned long)g_nand_rom_failed, (unsigned long)g_nand_rom_fallbacks,
        (unsigned long)g_nand_rom_recoveries, (unsigned long)g_nand_rom_controls);
    return result;
}
