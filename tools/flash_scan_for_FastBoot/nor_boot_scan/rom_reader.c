/* NOR protocol port of g32s10 production BootROM sfc_boot.c. Runs in SDK
 * PSRAM, not immutable ROM. Timeout and FIFO error handling are scanner safeguards.
 * The ROM has no NAND page-load/OIP/dummy/500us operations on its NOR path. */
#include "rom_reader.h"
#include "bootrom_sfc.h"
#include <stddef.h>
#include <string.h>

#define SFCCDR_ADDR 0x10000058U
#define MTIME_LO 0x12a0bff8U
#define MTIME_HI 0x12a0bffcU
#define TICKS_US 24U
/* 32KiB at the slowest allowed SCLK (500MHz/256) takes about 135ms.
 * Keep every wait bounded without rejecting valid low-frequency transfers. */
#define IO_LIMIT_US 500000U

#ifdef ROM_READER_HOST_SIM
extern uint32_t rom_sim_read(uint32_t address);
extern void rom_sim_write(uint32_t address, uint32_t value);
#define RD(a) rom_sim_read((uint32_t)(a))
#define WR(a,v) rom_sim_write((uint32_t)(a), (uint32_t)(v))
#else
#define RD(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define WR(a,v) (*(volatile uint32_t *)(uintptr_t)(a) = (uint32_t)(v))
#endif

uint64_t rom_reader_ticks(void)
{
    uint32_t hi, lo, again;
    do {
        hi = RD(MTIME_HI); lo = RD(MTIME_LO); again = RD(MTIME_HI);
    } while (hi != again);
    return ((uint64_t)hi << 32U) | lo;
}

static int expired(uint64_t start)
{
    return rom_reader_ticks() - start >= (uint64_t)IO_LIMIT_US * TICKS_US;
}

uint32_t rom_reader_sfccdr(void) { return RD(SFCCDR_ADDR); }
uint32_t rom_reader_dev_conf(void) { return RD(SFC_DEV_CONF(0)); }

static int idle(void)
{
    uint64_t start;
    if ((RD(SFC_SR(0)) & BUSY_MSK) == 0U) { return ROM_IO_OK; }
    WR(SFC_TRIG(0), STOP);
    start = rom_reader_ticks();
    /* Production sfc_wait_busy() waits for these four FSM idle fields. */
    while ((RD(SFC_FSM(0)) & (FSM_AHB_MSK | FSM_SPI_MSK | FSM_DMAC_MSK | FSM_RMC_MSK)) != 0x10111U) {
        if (expired(start)) { return ROM_IO_TIMEOUT; }
    }
    WR(SFC_TRIG(0), FLUSH);
    return ROM_IO_OK;
}

int rom_reader_configure_ce(uint32_t divider, uint32_t smp, uint32_t ce_bits)
{
    uint32_t value, i;
    uint64_t start;
    if (divider < 3U || divider > 256U || smp > 31U ||
            (ce_bits & ~0x1fe0U) != 0U) { return ROM_IO_ARGUMENT; }
    if (idle() != ROM_IO_OK) { return ROM_IO_TIMEOUT; }
    WR(SFC_TRIG(0), STOP);
    WR(SFC_TRIG(0), FLUSH);
    /* Select SCLK_A (APLL) and the same divider as the BootROM ENV. */
    value = 0x00000100U | (divider - 1U);
    WR(SFCCDR_ADDR, value);
    WR(SFCCDR_ADDR, value | (1U << 29U));
    start = rom_reader_ticks();
    while ((RD(SFCCDR_ADDR) & (1U << 28U)) != 0U) {
        if (expired(start)) { return ROM_IO_TIMEOUT; }
    }
    WR(SFCCDR_ADDR, value);
    if (rom_reader_sfccdr() != value) { return ROM_IO_ARGUMENT; }
    value = RD(SFC_GLB0(0));
    value &= ~(TRAN_DIR | OP_MODE | CDT_EN | DES_EN | THRESHOLD_MSK |
               PHASE_NUM_MSK);
    value |= WP_EN | (THRESHOLD << THRESHOLD_OFFSET);
    WR(SFC_GLB0(0), value);
    /* These reset-state fields must not inherit a previous SDK XIP mode. */
    WR(SFC_GLB1(0), RD(SFC_GLB1(0)) & ~(XIP_EN | DQS_EN));
    WR(SFC_DEV_CONF(0), (smp << 16U) | ce_bits | 7U);
    for (i = 0U; i < 6U; ++i) {
        WR(SFC_TRAN_CONF0(0,i), 0U);
        WR(SFC_TRAN_CONF1(0,i), 0U);
    }
    WR(SFC_SCR(0), CLR_END | CLR_TREQ | CLR_RREQ | CLR_OVER | CLR_UNDER);
    WR(SFC_INTC(0), MASK_END | MASK_TREQ | MASK_RREQ | MASK_OVER | MASK_UNDR);
    return rom_reader_dev_conf() == ((smp << 16U) | ce_bits | 7U)
        ? ROM_IO_OK : ROM_IO_ARGUMENT;
}

static int receive(uint32_t *dst, uint32_t words, rom_io_trace_t *trace)
{
    uint64_t start = rom_reader_ticks();
    while (trace->moved_words < words) {
        uint32_t count, i;
        trace->sr = RD(SFC_SR(0));
        if ((trace->sr & (OVER | UNDER)) != 0U) { return ROM_IO_FIFO; }
        if ((trace->sr & RECE_REQ) != 0U) {
            WR(SFC_SCR(0), CLR_RREQ);
            count = words - trace->moved_words;
            if (count > THRESHOLD) { count = THRESHOLD; }
            for (i = 0U; i < count; ++i) {
                *dst++ = RD(SFC_RM_DR(0));
                ++trace->moved_words;
            }
        }
        if (expired(start)) { return ROM_IO_TIMEOUT; }
    }
    start = rom_reader_ticks();
    for (;;) {
        trace->sr = RD(SFC_SR(0));
        if ((trace->sr & (OVER | UNDER)) != 0U) { return ROM_IO_FIFO; }
        if ((trace->sr & END) != 0U) {
            WR(SFC_SCR(0), CLR_END);
            return ROM_IO_OK;
        }
        if (expired(start)) { return ROM_IO_TIMEOUT; }
    }
}

static int read_command(uint32_t cmd, uint32_t address, uint32_t width,
                        uint32_t bytes, uint32_t *dst, rom_io_trace_t *trace)
{
    uint64_t start = rom_reader_ticks();
    uint32_t value;
    int result;
    (void)memset(trace, 0, sizeof(*trace));
    result = idle();
    if (result == ROM_IO_OK) {
        WR(SFC_SCR(0), CLR_END | CLR_TREQ | CLR_RREQ | CLR_OVER | CLR_UNDER);
        value = (RD(SFC_GLB0(0)) & ~PHASE_NUM_MSK) | (1U << PHASE_NUM_OFFSET);
        WR(SFC_GLB0(0), value);
        WR(SFC_TRAN_LEN(0), bytes);
        /* No dummy bits, polling, DDR clock mode or additional phases. */
        WR(SFC_TRAN_CONF0(0,0), (width << ADDR_WIDTH_OFFSET) | CMDEN | DATEEN | cmd);
        WR(SFC_DEV_ADDR(0,0), address);
        WR(SFC_DEV_ADDR_PLUS(0,0), 0U);
        WR(SFC_TRIG(0), START);
        result = receive(dst, (bytes + 3U) / 4U, trace);
    }
    trace->read_us = (uint32_t)((rom_reader_ticks() - start) / TICKS_US);
    return result;
}

int rom_reader_detect_address_bytes(uint32_t *address_bytes, rom_io_trace_t *trace)
{
    uint32_t signature[4];
    const uint8_t *sig = (const uint8_t *)signature;
    uint32_t width;
    int result;
    if (address_bytes == NULL || trace == NULL) { return ROM_IO_ARGUMENT; }
    *address_bytes = 0U;
    result = read_command(0x03U, 0U, 6U, sizeof(signature), signature, trace);
    if (result != ROM_IO_OK) { return result; }
    /* The SPL starts 06 05 04 03 02 55 aa 55 aa. Extra address clocks
     * consume leading bytes; BootROM recovers the width from sig[0]. */
    width = sig[0];
    if ((width != 3U && width != 4U) || sig[width - 1U] != 0x55U ||
        sig[width] != 0xaaU || sig[width + 1U] != 0x55U ||
        sig[width + 2U] != 0xaaU) { return ROM_IO_ARGUMENT; }
    *address_bytes = width;
    return ROM_IO_OK;
}

int rom_reader_read(uint32_t address, uint32_t *dst, uint32_t words,
                    uint32_t address_bytes, rom_io_trace_t *trace)
{
    uint64_t limit = address_bytes == 4U ? (1ULL << 32U) : 0x1000000ULL;
    if (dst == NULL || trace == NULL || ((uintptr_t)dst & 3U) != 0U ||
            (address & 3U) != 0U || words == 0U || words > 8192U ||
            (address_bytes != 3U && address_bytes != 4U) ||
            (uint64_t)address + words * 4U > limit) {
        return ROM_IO_ARGUMENT;
    }
    return read_command(0x03U, address, address_bytes, words * 4U, dst, trace);
}

int rom_reader_id(uint32_t *jedec_id, rom_io_trace_t *trace)
{
    uint32_t raw = 0U;
    int result;
    if (jedec_id == NULL || trace == NULL) { return ROM_IO_ARGUMENT; }
    *jedec_id = 0U;
    result = read_command(0x9fU, 0U, 0U, 3U, &raw, trace);
    if (result == ROM_IO_OK) {
        *jedec_id = ((raw & 0xffU) << 16U) | (raw & 0xff00U) | ((raw >> 16U) & 0xffU);
    }
    return result;
}
