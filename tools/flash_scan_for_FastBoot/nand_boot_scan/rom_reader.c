/* Adapted from production g32s10 ROM sfc_boot.c/clkutils.c, commit
 * 770d173ca0ac213fbaf83fd40526fa14379dd48c. Definitions in common/bootrom_sfc.h.
 * Runs from PSRAM within the SDK; matching the protocol does not reproduce
 * ROM execution placement or prove successful ROM boot. See the README. */
#include "rom_reader.h"
#include "bootrom_sfc.h"
#include <stddef.h>
#include <string.h>

#define SFCCDR_ADDR 0x10000058U
#define MTIME_LO    0x12a0bff8U
#define MTIME_HI    0x12a0bffcU
#define TICKS_US    24U
#define IO_LIMIT_US 20000U

#ifdef ROM_READER_HOST_SIM
extern uint32_t rom_sim_read(uint32_t);
extern void rom_sim_write(uint32_t, uint32_t);
#define RD(a) rom_sim_read((uint32_t)(a))
#define WR(a,v) rom_sim_write((uint32_t)(a), (uint32_t)(v))
#else
#define RD(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define WR(a,v) (*(volatile uint32_t *)(uintptr_t)(a) = (uint32_t)(v))
#endif

static uint32_t req_timeout;

uint64_t rom_reader_ticks(void)
{
    uint32_t hi, lo, again;
    do { hi = RD(MTIME_HI); lo = RD(MTIME_LO); again = RD(MTIME_HI); } while (hi != again);
    return ((uint64_t)hi << 32U) | lo;
}

static int expired(uint64_t start, uint32_t us)
{
    return rom_reader_ticks() - start >= (uint64_t)us * TICKS_US;
}

static void delay_us(uint32_t us)
{
    uint64_t until = rom_reader_ticks() + (uint64_t)us * TICKS_US + 1U;
    while (rom_reader_ticks() < until) { }
}

uint32_t rom_reader_sfccdr(void) { return RD(SFCCDR_ADDR); }
uint32_t rom_reader_dev_conf(void) { return RD(SFC_DEV_CONF(0)); }
void rom_reader_new_boot(void) { req_timeout = 0U; }

static int wait_end(rom_io_trace_t *t)
{
    uint64_t start = rom_reader_ticks();
    for (;;) {
        t->sr = RD(SFC_SR(0));
        if ((t->sr & (OVER | UNDER)) != 0U) { return ROM_IO_FIFO; }
        if ((t->sr & END) != 0U) { WR(SFC_SCR(0), CLR_END); return ROM_IO_OK; }
        if (expired(start, IO_LIMIT_US)) { return ROM_IO_TIMEOUT; }
    }
}

int rom_reader_configure(uint32_t divider, uint32_t smp)
{ return rom_reader_configure_ce(divider, smp, 0x0ae0U); }

int rom_reader_configure_ce(uint32_t divider, uint32_t smp, uint32_t ce_bits)
{
    uint32_t v, i;
    uint64_t start;
    if (divider < 3U || divider > 256U || smp > 31U || (ce_bits & ~0x1fe0U) != 0U) { return ROM_IO_ARGUMENT; }
    WR(SFC_TRIG(0), STOP);
    start = rom_reader_ticks();
    while ((RD(SFC_SR(0)) & BUSY_MSK) != 0U) {
        if (expired(start, IO_LIMIT_US)) { return ROM_IO_TIMEOUT; }
    }
    WR(SFC_TRIG(0), FLUSH);
    /* SCLK_A/APLL source, ORI_SEL=1, CE initially clear; bounded update. */
    v = 0x00000100U | (divider - 1U);
    WR(SFCCDR_ADDR, v);
    WR(SFCCDR_ADDR, v | (1U << 29U));
    start = rom_reader_ticks();
    while ((RD(SFCCDR_ADDR) & (1U << 28U)) != 0U) {
        if (expired(start, IO_LIMIT_US)) { return ROM_IO_TIMEOUT; }
    }
    WR(SFCCDR_ADDR, v);
    if (RD(SFCCDR_ADDR) != v) { return ROM_IO_ARGUMENT; }
    /* ROM controller init with selected env CE fields. No CDT, DMA or IRQ. */
    v = RD(SFC_GLB0(0));
    v &= ~(TRAN_DIR | OP_MODE | CDT_EN | DES_EN | THRESHOLD_MSK | PHASE_NUM_MSK);
    v |= WP_EN | (THRESHOLD << THRESHOLD_OFFSET);
    WR(SFC_GLB0(0), v);
    WR(SFC_DEV_CONF(0), (smp << 16U) | ce_bits | 7U);
    for (i = 0U; i < 6U; ++i) {
        WR(SFC_TRAN_CONF0(0,i), 0U);
        WR(SFC_TRAN_CONF1(0,i), 0U);
    }
    WR(SFC_SCR(0), CLR_END | CLR_TREQ | CLR_RREQ | CLR_OVER | CLR_UNDER);
    WR(SFC_INTC(0), MASK_END | MASK_TREQ | MASK_RREQ | MASK_OVER | MASK_UNDR);
    return rom_reader_dev_conf() == ((smp << 16U) | ce_bits | 7U) ? ROM_IO_OK : ROM_IO_ARGUMENT;
}

static int send(uint32_t cmd, uint32_t addr, uint32_t width, uint32_t data,
                rom_io_trace_t *t)
{
    uint32_t v;
    /* Production routine stops a still-busy transaction. The scanner also bounds the wait. */
    if ((RD(SFC_SR(0)) & BUSY_MSK) != 0U) {
        WR(SFC_TRIG(0), STOP);
        if (wait_end(t) != ROM_IO_OK) { return ROM_IO_TIMEOUT; }
    }
    WR(SFC_SCR(0), CLR_END | CLR_TREQ | CLR_RREQ | CLR_OVER | CLR_UNDER);
    v = RD(SFC_GLB0(0));
    v = (v & ~PHASE_NUM_MSK) | (1U << PHASE_NUM_OFFSET);
    WR(SFC_GLB0(0), v);
    v = RD(SFC_TRAN_CONF0(0,0));
    v &= ~(ADDR_WIDTH_MSK | DMYBITS_MSK | CMD_MSK | FMAT | DATEEN);
    v |= (width << ADDR_WIDTH_OFFSET) | CMDEN | cmd;
    if (data != 0U) { v |= DATEEN; }
    WR(SFC_TRAN_CONF0(0,0), v);
    WR(SFC_DEV_ADDR(0,0), addr);
    WR(SFC_DEV_ADDR_PLUS(0,0), 0U);
    WR(SFC_TRIG(0), START);
    return ROM_IO_OK;
}

static int get_feature(rom_io_trace_t *t)
{
    uint64_t start = rom_reader_ticks();
    int ret;
    if (req_timeout != 0U) {
        WR(SFC_TRAN_LEN(0), 0U);
        ret = send(0x0fU, 0xc0U, 1U, 0U, t);
        delay_us(500U);
        t->fallback = 1U;
        return ret;
    }
    WR(SFC_TRAN_LEN(0), 1U);
    for (;;) {
        ++t->status_polls;
        ret = send(0x0fU, 0xc0U, 1U, 1U, t);
        if (ret != ROM_IO_OK) { return ret; }
        while ((RD(SFC_SR(0)) & RECE_REQ) == 0U) {
            if (expired(start, 600U)) { req_timeout = 1U; t->fallback = 1U; return ROM_IO_OK; }
        }
        WR(SFC_SCR(0), CLR_RREQ);
        t->status = RD(SFC_RM_DR(0));
        ret = wait_end(t);
        if (ret != ROM_IO_OK) { return ret; }
        if ((t->status & SPINAND_IS_BUSY) == 0U) { return ROM_IO_OK; }
        if (expired(start, 600U)) { req_timeout = 1U; t->fallback = 1U; return ROM_IO_OK; }
    }
}

static int receive(uint32_t *dst, uint32_t words, rom_io_trace_t *t)
{
    uint64_t start = rom_reader_ticks();
    while (t->moved_words < words) {
        uint32_t n, i;
        t->sr = RD(SFC_SR(0));
        /* Extra guards: production ROM normally does not reject these flags. */
        if ((t->sr & (OVER | UNDER)) != 0U) { return ROM_IO_FIFO; }
        if ((t->sr & RECE_REQ) != 0U) {
            WR(SFC_SCR(0), CLR_RREQ);
            n = words - t->moved_words;
            if (n > THRESHOLD) { n = THRESHOLD; }
            for (i = 0U; i < n; ++i) { *dst++ = RD(SFC_RM_DR(0)); ++t->moved_words; }
        }
        if (expired(start, IO_LIMIT_US)) { return ROM_IO_TIMEOUT; }
    }
    return wait_end(t);
}

int rom_reader_page(uint32_t row, uint32_t *dst, uint32_t words, rom_io_trace_t *t)
{
    uint64_t start;
    int ret;
    if (dst == NULL || t == NULL || words == 0U || words > 512U) { return ROM_IO_ARGUMENT; }
    (void)memset(t, 0, sizeof(*t));
    start = rom_reader_ticks();
    WR(SFC_TRAN_LEN(0), 0U);
    ret = send(0x13U, row, 3U, 0U, t);
    if (ret == ROM_IO_OK) { ret = wait_end(t); }
    if (ret == ROM_IO_OK) { ret = get_feature(t); }
    if (ret == ROM_IO_OK) {
        delay_us(500U);
        WR(SFC_TRAN_LEN(0), words * 4U);
        ret = send(0x03U, 0U, 3U, 1U, t);
        if (ret == ROM_IO_OK) { ret = receive(dst, words, t); }
    }
    t->read_us = (uint32_t)((rom_reader_ticks() - start) / TICKS_US);
    return ret;
}
