/* SPL NAND protocol adapted from drivers/sfc/sfc_nand.c in the sibling SPL
 * tree. CPU FIFO32 and direct SFC DMA share 13 / software 0f-c0 / 6b, with
 * no ROM-only 500us wait, CDT, IRQ, bounce buffers or sample fallback.
 * Extra bounds/timeout/error guards make this a screening implementation. */
#include "scan_reader.h"
#include <stddef.h>
#ifndef SPL_SCAN_FREESTANDING
#include <string.h>
#endif
#ifndef SFC_BASE
#define SFC_BASE 0x13440000U
#endif
#define SFCCDR 0x10000058U
#define GLB 0x00U
#define DEV 0x04U
#define CFG0 0x14U
#define LENGTH 0x2cU
#define ADDRESS 0x30U
#define MEMORY 0x60U
#define TRIG 0x64U
#define STATUS 0x68U
#define CLEAR 0x6cU
#define INTC 0x70U
#define CFG1 0x9cU
#define DATA 0x1000U
#define END 16U
#define REQUEST 4U
#define ERRORS 3U
#define LIMIT_TICKS (20000U * 24U)
#ifdef SPL_SCAN_HOST_SIM
extern uint32_t ss_sim_rd(uint32_t address);
extern void ss_sim_wr(uint32_t address, uint32_t value);
extern void ss_sim_barrier(void);
#define RD(a) ss_sim_rd(a)
#define WR(a,v) ss_sim_wr((a),(v))
#define BARRIER() ss_sim_barrier()
#else
#define RD(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define WR(a,v) (*(volatile uint32_t *)(uintptr_t)(a)=(uint32_t)(v))
#define BARRIER() __asm__ volatile("fence iorw, iorw" ::: "memory")
#endif

uint64_t ss_ticks(void)
{
    uint32_t hi, lo, hi2;
    do { hi=RD(0x12a0bffcU); lo=RD(0x12a0bff8U); hi2=RD(0x12a0bffcU); } while (hi!=hi2);
    return ((uint64_t)hi<<32U)|lo;
}
uint32_t ss_reg(uint32_t offset) { return RD(SFC_BASE+offset); }
uint32_t ss_sfccdr(void) { return RD(SFCCDR); }
uint32_t ss_crc32(const volatile void *data, uint32_t bytes)
{
    const volatile uint8_t *p=data;
    uint32_t crc=0xffffffffU, bit;
    while (bytes--!=0U) {
        crc^=*p++;
        for (bit=0;bit<8U;++bit) { crc=(crc>>1U)^((0U-(crc&1U))&0xedb88320U); }
    }
    return ~crc;
}
int ss_ce_code(uint32_t ns, uint32_t parent_hz, uint32_t divider, uint32_t max_code)
{
    uint64_t denominator=(uint64_t)divider*1000000000ULL;
    uint64_t steps, product;
    if (parent_hz==0U || divider==0U || divider>256U || max_code>15U) { return -1; }
    /* pin SCLK=parent/(2*divider); one half-cycle=divider/parent seconds. */
    product=(uint64_t)ns*parent_hz;
    steps=product/denominator+(product%denominator!=0U);
    if (steps==0U) { steps=1U; }
    return steps>max_code+1U ? -1 : (int)(steps-1U);
}
static int expired(uint64_t begin) { return ss_ticks()-begin>=LIMIT_TICKS; }
static int end(ss_trace_t *t)
{
    uint64_t begin=ss_ticks();
    do {
        t->sr=ss_reg(STATUS);
        if ((t->sr&ERRORS)!=0U) { return SS_FIFO; }
        if ((t->sr&END)!=0U) { WR(SFC_BASE+CLEAR,END); BARRIER(); return SS_OK; }
    } while (!expired(begin));
    return SS_TIMEOUT;
}
int ss_stop(void)
{
    uint64_t begin=ss_ticks();
    WR(SFC_BASE+TRIG,2U);
    /* Include WORKING as well as bus BUSY before cache/DMA buffer access. */
    while ((ss_reg(STATUS)&0xe0U)!=0U) { if (expired(begin)) { return SS_TIMEOUT; } }
    WR(SFC_BASE+TRIG,4U);
    WR(SFC_BASE+CLEAR,31U);
    BARRIER();
    return SS_OK;
}
int ss_configure(uint32_t divider, uint32_t smp, uint32_t ce_bits)
{
    uint32_t v;
    uint64_t begin;
    if (divider<3U || divider>256U || smp>31U || (ce_bits&~0x1fe0U)!=0U) { return SS_ARGUMENT; }
    if (ss_stop()!=SS_OK) { return SS_TIMEOUT; }
    v=0x00000100U|(divider-1U); /* SCLK_A/APLL, ORI_SEL=1. */
    WR(SFCCDR,v); WR(SFCCDR,v|(1U<<29U));
    begin=ss_ticks();
    while ((RD(SFCCDR)&(1U<<28U))!=0U) { if (expired(begin)) { return SS_TIMEOUT; } }
    WR(SFCCDR,v);
    if (ss_sfccdr()!=v) { return SS_ARGUMENT; }
    WR(SFC_BASE+GLB,SS_GLB_CPU);
    WR(SFC_BASE+DEV,(smp<<16U)|ce_bits|7U);
    WR(SFC_BASE+INTC,31U);
    /* Keep the SDK HAL default CGE=0 for all cases; not another scan axis. */
    WR(SFC_BASE+0x78U,0U);
    BARRIER();
    return ss_reg(DEV)==((smp<<16U)|ce_bits|7U) ? SS_OK : SS_ARGUMENT;
}
static void start(uint32_t cmd,uint32_t addr,uint32_t width,uint32_t dummy,
                  uint32_t bytes,bool quad,bool write,bool dma,uint32_t physical)
{
    uint32_t glb=SS_GLB_CPU;
    WR(SFC_BASE+TRIG,2U);
    WR(SFC_BASE+CLEAR,31U);
    if (write) { glb|=1U<<13U; }
    if (dma) { glb|=1U<<6U; WR(SFC_BASE+MEMORY,physical); }
    WR(SFC_BASE+GLB,glb);
    WR(SFC_BASE+CFG0,cmd|(1U<<24U)|(width<<26U)|(dummy<<17U)|(bytes!=0U ? 1U<<16U : 0U));
    WR(SFC_BASE+CFG1,quad ? 5U<<4U : 0U);
    WR(SFC_BASE+ADDRESS,addr);
    WR(SFC_BASE+0x48U,0U);
    WR(SFC_BASE+LENGTH,bytes);
    WR(SFC_BASE+TRIG,4U);
    BARRIER();
    WR(SFC_BASE+TRIG,1U);
}
static int receive(uint32_t *dst,uint32_t bytes,ss_trace_t *t)
{
    uint32_t remaining=(bytes+3U)/4U;
    uint64_t begin=ss_ticks();
    while (remaining!=0U) {
        uint32_t n=0U,available;
        t->sr=ss_reg(STATUS);
        if ((t->sr&ERRORS)!=0U) { return SS_FIFO; }
        available=(t->sr>>16U)&127U;
        if (available>64U) { return SS_FIFO; }
        /* END can carry a short final FIFO tail without RECE_REQ. Never
         * blindly read a full threshold, including for ID/status/OOB. */
        if ((t->sr&(REQUEST|END))!=0U && available!=0U) {
            WR(SFC_BASE+CLEAR,REQUEST);
            n=remaining>SS_FIFO_WORDS ? SS_FIFO_WORDS : remaining;
            if (n>available) { n=available; }
            t->moved_words+=n;
            remaining-=n;
            /* Four explicit volatile reads reduce the loop overhead while
             * preserving FIFO order; the scalar tail handles 1..3 words. */
            while (n>=4U) {
                dst[0]=ss_reg(DATA); dst[1]=ss_reg(DATA);
                dst[2]=ss_reg(DATA); dst[3]=ss_reg(DATA);
                dst+=4U; n-=4U;
            }
            while (n--!=0U) { *dst++=ss_reg(DATA); }
            continue; /* At most 512 words/page; check timeout when stalled. */
        }
        if ((t->sr&END)!=0U) { return SS_FIFO; } /* Truncated data phase. */
        if (expired(begin)) { return SS_TIMEOUT; }
    }
    return end(t);
}
int ss_command(uint32_t cmd,uint32_t addr,uint32_t width,uint32_t dummy,
               uint32_t bytes,uint32_t *word,bool write,ss_trace_t *t)
{
    uint64_t begin;
    if (t==NULL || bytes>4U || (bytes!=0U && word==NULL) || width>3U || dummy>63U ||
        (cmd!=0x13U && cmd!=0x0fU && cmd!=0x9fU && cmd!=0x1fU) ||
        (write && (cmd!=0x1fU || bytes!=1U)) || (!write && cmd==0x1fU)) { return SS_ARGUMENT; }
    start(cmd,addr,width,dummy,bytes,false,write,false,0U);
    if (!write && bytes!=0U) { return receive(word,bytes,t); }
    if (write) {
        begin=ss_ticks();
        while ((ss_reg(STATUS)&8U)==0U) {
            if ((ss_reg(STATUS)&ERRORS)!=0U) { return SS_FIFO; }
            if (expired(begin)) { return SS_TIMEOUT; }
        }
        WR(SFC_BASE+CLEAR,8U); WR(SFC_BASE+DATA,*word);
    }
    return end(t);
}
static int page(const ss_geometry_t *g,uint32_t row,uint32_t column,uint32_t bytes,
                uint32_t *dst,enum ss_engine engine,ss_trace_t *t)
{
    uint64_t begin;
    uint32_t status=0U;
    bool data_page=column<g->page_bytes;
    int r=ss_command(0x13U,row,3U,0U,0U,NULL,false,t);
    t->row=row;
    if (r!=SS_OK) { return r; }
    begin=ss_ticks();
    do {
        ++t->polls;
        r=ss_command(0x0fU,0xc0U,1U,0U,1U,&status,false,t);
        t->status=status&255U;
        if (r!=SS_OK) { return r; }
        if (expired(begin)) { return SS_TIMEOUT; }
    } while ((status&1U)!=0U);
    if (!g->generic_read_only && g->ecc_width!=0U) {
        uint32_t ecc_status=(status>>g->ecc_shift)&((1U<<g->ecc_width)-1U);
        if ((g->ecc_error_mask&(1U<<ecc_status))!=0U) { return SS_ECC; }
    }
    /* Match the current SPL's device-ID plane rule, including CD:71. */
    if (!g->generic_read_only && (g->device_id==0x20U || g->device_id==0x22U ||
        g->device_id==0x24U || g->device_id==0x71U)) {
        column|=((row>>6U)&1U)<<12U;
    }
    start(0x6bU,column,2U,8U,bytes,true,false,engine==SS_DMA,
          (uint32_t)(uintptr_t)dst&0x7fffffffU);
    if (data_page) { t->data_glb=ss_reg(GLB); }
    if (engine==SS_DMA) {
        r=end(t);
        if (r!=SS_OK) { return r; }
        /* Finish outstanding bus activity before the next page reprograms
         * the DMA address or STOP/FLUSH can affect this transfer. */
        begin=ss_ticks();
        do {
            t->sr=ss_reg(STATUS);
            if ((t->sr&ERRORS)!=0U) { return SS_FIFO; }
            if ((t->sr&0xe0U)==0U) { break; }
            if (expired(begin)) { return SS_TIMEOUT; }
        } while (true);
        BARRIER();
        if (r==SS_OK) { ++t->dma_pages; t->dma_bytes+=bytes; }
        return r;
    }
    return receive(dst,bytes,t);
}
int ss_read(const ss_geometry_t *g,uint32_t offset,uint32_t bytes,uint32_t *dst,
            enum ss_engine engine,ss_trace_t *t)
{
    uint32_t remaining=bytes;
    if (g==NULL || dst==NULL || t==NULL || g->page_bytes!=2048U ||
        bytes==0U || ((uintptr_t)dst&3U)!=0U || (bytes&3U)!=0U || (offset&3U)!=0U ||
        offset+bytes<offset || (engine!=SS_CPU && engine!=SS_DMA) ||
        g->ecc_width>3U || g->ecc_shift>7U) { return SS_ARGUMENT; }
    if (g->generic_read_only) {
        /* Zero denotes unknown geometry/ECC, not a discovered block size. */
        if (g->pages_per_block!=0U || g->device_id!=0U || g->ecc_shift!=0U ||
            g->ecc_width!=0U || g->ecc_error_mask!=0U) { return SS_ARGUMENT; }
    } else if (g->pages_per_block!=64U) { return SS_ARGUMENT; }
    (void)memset(t,0,sizeof(*t));
    while (remaining!=0U) {
        uint32_t row=offset/2048U, column=offset%2048U;
        uint32_t n=2048U-column, marker=0U;
        int r;
        if (n>remaining) { n=remaining; }
        r=page(g,row,column,n,dst,engine,t);
        if (r!=SS_OK) { return r; }
        if (!g->generic_read_only && (row%64U)==0U) {
            r=page(g,row,2048U,4U,&marker,SS_CPU,t);
            if (r!=SS_OK) { return r; }
            if ((marker&255U)!=255U) { return SS_BAD_BLOCK; }
        }
        offset+=n; remaining-=n; dst+=n/4U;
    }
    return SS_OK;
}
