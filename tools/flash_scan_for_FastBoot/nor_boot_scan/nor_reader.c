/* Experimental NOR 6Bh continuous CPU FIFO / SFC internal DMA reader.
 * Shared verbatim by the SDK scanner and freestanding SPL probe. No NAND
 * page commands, external PDMA, IRQ, CDT, erase or program commands exist. */
#include "nor_reader.h"
#include <stddef.h>

#define NS_BASE 0x13440000U
#define NS_CDR 0x10000058U
#define NS_GLB 0x00U
#define NS_DEV 0x04U
#define NS_CFG0 0x14U
#define NS_LENGTH 0x2cU
#define NS_ADDR 0x30U
#define NS_MEMORY 0x60U
#define NS_TRIG 0x64U
#define NS_STATUS 0x68U
#define NS_CLEAR 0x6cU
#define NS_INTC 0x70U
#define NS_CFG1 0x9cU
#define NS_DATA 0x1000U
#define NS_END 16U
#define NS_RREQ 4U
#define NS_TREQ 8U
#define NS_ERRORS 3U
#define NS_ACTIVE 0xe0U
#define NS_IO_TICKS (20000U * 24U)
/* An entire image is one transaction. A per-page NAND deadline would reject
 * valid large NOR reads; retain a bounded one-second transaction deadline. */
#define NS_DATA_TICKS (1000000U * 24U)
#ifdef NOR_SPL_READER_HOST_SIM
extern uint32_t ns_sim_rd(uint32_t address);
extern void ns_sim_wr(uint32_t address, uint32_t value);
extern void ns_sim_barrier(void);
#define RD(a) ns_sim_rd((a))
#define WR(a,v) ns_sim_wr((a),(v))
#define BARRIER() ns_sim_barrier()
#else
#define RD(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define WR(a,v) (*(volatile uint32_t *)(uintptr_t)(a) = (uint32_t)(v))
#define BARRIER() __asm__ volatile("fence iorw, iorw" ::: "memory")
#endif

uint64_t ns_ticks(void)
{
    uint32_t hi, lo, again;
    do { hi=RD(0x12a0bffcU); lo=RD(0x12a0bff8U); again=RD(0x12a0bffcU); } while (hi!=again);
    return ((uint64_t)hi<<32U)|lo;
}
uint32_t ns_reg(uint32_t offset) { return RD(NS_BASE+offset); }
uint32_t ns_sfccdr(void) { return RD(NS_CDR); }
uint32_t ns_crc32(const volatile void *data, uint32_t bytes)
{
    const volatile uint8_t *p=data;
    uint32_t crc=0xffffffffU, bit;
    while (bytes--!=0U) {
        crc^=*p++;
        for (bit=0U;bit<8U;++bit) { crc=(crc>>1U)^((0U-(crc&1U))&0xedb88320U); }
    }
    return ~crc;
}
int ns_ce_code(uint32_t ns, uint32_t parent_hz, uint32_t divider, uint32_t max_code)
{
    uint64_t product, denominator, steps;
    if (parent_hz==0U || divider<3U || divider>256U || max_code>15U) { return -1; }
    product=(uint64_t)ns*parent_hz;
    denominator=(uint64_t)divider*1000000000ULL;
    steps=product/denominator+(product%denominator!=0U);
    if (steps==0U) { steps=1U; }
    return steps>max_code+1U ? -1 : (int)(steps-1U);
}
static int expired(uint64_t begin, uint32_t limit) { return ns_ticks()-begin>=limit; }
static void trace_clear(ns_trace_t *t)
{
    t->sr=0U; t->moved_words=0U; t->dma_transfers=0U; t->dma_bytes=0U;
    t->data_glb=0U; t->status=0U; t->polls=0U;
}
static int wait_idle(ns_trace_t *t, bool errors)
{
    uint64_t begin=ns_ticks();
    do {
        uint32_t sr=ns_reg(NS_STATUS);
        if (t!=NULL) { t->sr=sr; }
        if (errors && (sr&NS_ERRORS)!=0U) { return NS_FIFO; }
        if ((sr&NS_ACTIVE)==0U) { BARRIER(); return NS_OK; }
    } while (!expired(begin,NS_IO_TICKS));
    return NS_TIMEOUT;
}
int ns_stop(void)
{
    int r;
    WR(NS_BASE+NS_TRIG,2U);
    r=wait_idle(NULL,false);
    if (r!=NS_OK) { return r; }
    WR(NS_BASE+NS_TRIG,4U);
    WR(NS_BASE+NS_CLEAR,31U);
    BARRIER();
    return NS_OK;
}
int ns_configure(uint32_t divider, uint32_t smp, uint32_t ce_bits)
{
    uint32_t v, i;
    uint64_t begin;
    if (divider<3U || divider>256U || smp>31U || (ce_bits&~0x1fe0U)!=0U) { return NS_ARGUMENT; }
    if (ns_stop()!=NS_OK) { return NS_TIMEOUT; }
    /* Select SCLK_A (APLL), matching BootROM ENV and SPL handoff. */
    v=0x00000100U|(divider-1U);
    WR(NS_CDR,v); WR(NS_CDR,v|(1U<<29U));
    begin=ns_ticks();
    while ((RD(NS_CDR)&(1U<<28U))!=0U) {
        if (expired(begin,NS_IO_TICKS)) { return NS_TIMEOUT; }
    }
    WR(NS_CDR,v);
    if (ns_sfccdr()!=v) { return NS_ARGUMENT; }
    WR(NS_BASE+NS_GLB,NS_GLB_CPU);
    WR(NS_BASE+NS_DEV,(smp<<16U)|ce_bits|7U);
    /* Select chip0, with DQS/XIP disabled, and clear all unused phases. */
    WR(NS_BASE+0x94U,0U);
    for (i=0U;i<6U;++i) {
        WR(NS_BASE+NS_CFG0+4U*i,0U);
        WR(NS_BASE+NS_CFG1+4U*i,0U);
    }
    WR(NS_BASE+NS_INTC,31U);
    WR(NS_BASE+0x78U,0U);
    BARRIER();
    return ns_reg(NS_DEV)==((smp<<16U)|ce_bits|7U) ? NS_OK:NS_ARGUMENT;
}
static int start(uint32_t cmd, uint32_t addr, uint32_t width, uint32_t dummy,
                 uint32_t bytes, uint32_t mode, bool write, bool dma, uint32_t physical)
{
    uint32_t glb=NS_GLB_CPU;
    int r=ns_stop();
    if (r!=NS_OK) { return r; }
    if (write) { glb|=1U<<13U; }
    if (dma) { glb|=1U<<6U; WR(NS_BASE+NS_MEMORY,physical); }
    WR(NS_BASE+NS_GLB,glb);
    WR(NS_BASE+NS_CFG0,cmd|(1U<<24U)|(width<<26U)|(dummy<<17U)|(bytes!=0U ? 1U<<16U:0U));
    WR(NS_BASE+NS_CFG1,mode<<4U);
    WR(NS_BASE+NS_ADDR,addr);
    WR(NS_BASE+0x48U,0U);
    WR(NS_BASE+NS_LENGTH,bytes);
    WR(NS_BASE+NS_TRIG,4U);
    BARRIER();
    WR(NS_BASE+NS_TRIG,1U);
    return NS_OK;
}
static int wait_end(ns_trace_t *t, uint32_t limit)
{
    uint64_t begin=ns_ticks();
    do {
        t->sr=ns_reg(NS_STATUS);
        if ((t->sr&NS_ERRORS)!=0U) { return NS_FIFO; }
        if ((t->sr&NS_END)!=0U) {
            WR(NS_BASE+NS_CLEAR,NS_END);
            return wait_idle(t,true);
        }
    } while (!expired(begin,limit));
    return NS_TIMEOUT;
}
static int receive(uint32_t *dst, uint32_t bytes, ns_trace_t *t)
{
    uint32_t remaining=(bytes+3U)/4U;
    uint64_t begin=ns_ticks();
    while (remaining!=0U) {
        uint32_t available, n;
        t->sr=ns_reg(NS_STATUS);
        if ((t->sr&NS_ERRORS)!=0U) { return NS_FIFO; }
        available=(t->sr>>16U)&127U;
        if (available>64U) { return NS_FIFO; }
        if ((t->sr&(NS_RREQ|NS_END))!=0U && available!=0U) {
            WR(NS_BASE+NS_CLEAR,NS_RREQ);
            n=remaining>NS_FIFO_WORDS ? NS_FIFO_WORDS:remaining;
            if (n>available) { n=available; }
            t->moved_words+=n;
            remaining-=n;
            while (n>=4U) {
                dst[0]=ns_reg(NS_DATA); dst[1]=ns_reg(NS_DATA);
                dst[2]=ns_reg(NS_DATA); dst[3]=ns_reg(NS_DATA);
                dst+=4U; n-=4U;
            }
            while (n--!=0U) { *dst++=ns_reg(NS_DATA); }
        } else if ((t->sr&NS_END)!=0U) { return NS_FIFO; }
        if (remaining!=0U && expired(begin,NS_DATA_TICKS)) { return NS_TIMEOUT; }
    }
    return wait_end(t,NS_IO_TICKS);
}
/* Private status/address-mode API; no array program/erase commands. */
static int command(uint32_t cmd, uint32_t bytes, uint32_t *word, bool write, ns_trace_t *t)
{
    int r;
    uint64_t begin;
    if (t==NULL || bytes>4U || (bytes!=0U && word==NULL) ||
        (cmd!=0x9fU && cmd!=0x05U && cmd!=0x35U && cmd!=0x15U &&
         cmd!=0x50U && cmd!=0x06U && cmd!=0x31U && cmd!=0x01U &&
         cmd!=0xb7U && cmd!=0xe9U) ||
        (write && !((cmd==0x31U && bytes==1U) || (cmd==0x01U && bytes>=1U))) ||
        (!write && (cmd==0x31U || cmd==0x01U)) ||
        ((cmd==0x50U || cmd==0x06U || cmd==0xb7U || cmd==0xe9U) &&
         (bytes!=0U || write))) { return NS_ARGUMENT; }
    trace_clear(t);
    r=start(cmd,0U,0U,0U,bytes,0U,write,false,0U);
    if (r!=NS_OK) { return r; }
    if (!write && bytes!=0U) { return receive(word,bytes,t); }
    if (write) {
        begin=ns_ticks();
        do {
            t->sr=ns_reg(NS_STATUS);
            if ((t->sr&NS_ERRORS)!=0U) { return NS_FIFO; }
            if ((t->sr&NS_TREQ)!=0U) { break; }
            if (expired(begin,NS_IO_TICKS)) { return NS_TIMEOUT; }
        } while (true);
        WR(NS_BASE+NS_CLEAR,NS_TREQ);
        WR(NS_BASE+NS_DATA,*word);
    }
    return wait_end(t,NS_IO_TICKS);
}
int ns_read_id(uint32_t *jedec_id, ns_trace_t *trace)
{
    uint32_t word=0U;
    int r;
    if (jedec_id==NULL || trace==NULL) { return NS_ARGUMENT; }
    r=command(0x9fU,3U,&word,false,trace);
    if (r==NS_OK) { *jedec_id=((word&255U)<<16U)|(word&0xff00U)|((word>>16U)&255U); }
    return r;
}
static int profile_ok(const ns_profile_t *p)
{
    return p!=NULL && (p->address_bytes==3U || p->address_bytes==4U) &&
        (p->address_bytes==4U || p->capacity_bytes<=NS_ADDRESS_WINDOW_BYTES) &&
        p->command==0x6bU && p->dummy_cycles==8U && p->transfer_mode==5U;
}
static int wait_ready(ns_trace_t *t)
{
    uint64_t begin=ns_ticks();
    uint32_t status=0U;
    int r;
    do {
        r=command(0x05U,1U,&status,false,t);
        if (r!=NS_OK) { return r; }
        t->status=status&255U;
        if ((status&1U)==0U) { return NS_OK; }
    } while (!expired(begin,NS_IO_TICKS));
    return NS_TIMEOUT;
}
int ns_set_address_mode(const ns_profile_t *p, bool four_byte)
{
    ns_trace_t t;
    int r;
    if (!profile_ok(p) || p->capacity_bytes==0U || p->address_bytes!=4U ||
        (ns_sfccdr()&0xc0000100U)!=0x00000100U || (ns_sfccdr()&255U)<19U) {
        return NS_ARGUMENT;
    }
    r=command(0x06U,0U,NULL,false,&t);
    if (r==NS_OK) { r=command(four_byte ? 0xb7U:0xe9U,0U,NULL,false,&t); }
    return r==NS_OK ? wait_ready(&t):r;
}
int ns_prepare_quad(const ns_profile_t *p, ns_qe_trace_t *q)
{
    ns_trace_t t;
    uint32_t id=0U, status=0U, value;
    int r;
    if (!profile_ok(p) || p->capacity_bytes==0U || q==NULL ||
        !((p->qe_read_cmd==0x35U && (p->qe_mask==2U || p->qe_mask==4U)) ||
          (p->qe_read_cmd==0x05U && p->qe_mask==0x40U)) ||
        p->qe_read_bytes!=1U || p->qe_write_bytes==0U || p->qe_write_bytes>4U ||
        (p->qe_write_cmd!=0x31U && p->qe_write_cmd!=0x01U) ||
        (p->qe_write_cmd==0x31U && p->qe_write_bytes!=1U) ||
        (p->jedec_id==0xef4018U && (p->qe_write_cmd!=0x31U || p->qe_write_bytes!=1U))) { return NS_ARGUMENT; }
    q->before=0U; q->after=0U; q->writes=0U; q->volatile_write=0U; q->configuration=0U;
    /* Refuse status writes above the known low-speed preparation range. */
    if ((ns_sfccdr()&0xc0000100U)!=0x00000100U || (ns_sfccdr()&255U)<19U) { return NS_ARGUMENT; }
    r=ns_read_id(&id,&t);
    if (r!=NS_OK || id!=p->jedec_id) { return r!=NS_OK ? r:NS_ARGUMENT; }
    r=wait_ready(&t);
    if (r!=NS_OK) { return r; }
    if (p->jedec_id==0x852018U) {
        /* PY25Q128HA Rev2.3 p12/p36-37: 6Bh/8 dummy at 133MHz is
         * specified for DRV=75/100/150%, not the 50% encoding C6:C5=01.
         * Read the configuration; do not change any nonvolatile drive bits. */
        r=command(0x15U,1U,&status,false,&t);
        if (r!=NS_OK) { return r; }
        q->configuration=status&255U;
        if (((status>>5U)&3U)==1U) { return NS_DRIVE; }
    }
    r=command(p->qe_read_cmd,p->qe_read_bytes,&status,false,&t);
    if (r!=NS_OK) { return r; }
    q->before=status&255U; q->after=q->before;
    if ((status&p->qe_mask)==p->qe_mask) { return NS_OK; }
    /* Match SPL fast boot: W25Q128 preserves SR2 with 50h; every other
     * matched profile uses 06h and its original SPL table write template. */
    bool volatile_write=p->jedec_id==0xef4018U;
    value=volatile_write ? (status|p->qe_mask)&255U:p->qe_write_value;
    r=command(volatile_write ? 0x50U:0x06U,0U,NULL,false,&t);
    if (r!=NS_OK) { return r; }
    r=command(p->qe_write_cmd,p->qe_write_bytes,&value,true,&t);
    q->writes=1U; q->volatile_write=volatile_write ? 1U:0U;
    if (r!=NS_OK) { return r; }
    r=wait_ready(&t);
    if (r!=NS_OK) { return r; }
    r=command(p->qe_read_cmd,p->qe_read_bytes,&status,false,&t);
    if (r!=NS_OK) { return r; }
    q->after=status&255U;
    return (q->after&p->qe_mask)==p->qe_mask && (!volatile_write || q->after==value) ? NS_OK:NS_QE;
}
static int read_data(const ns_profile_t *p, uint32_t offset, uint32_t bytes,
                     uint32_t *dst, enum ns_engine engine, bool quad, ns_trace_t *t)
{
    int r;
    uint64_t limit;
    if (!profile_ok(p) || t==NULL || dst==NULL || bytes==0U || (bytes&3U)!=0U ||
        ((uintptr_t)dst&3U)!=0U ||
        (engine!=NS_CPU && engine!=NS_DMA) || (!quad && engine!=NS_CPU)) { return NS_ARGUMENT; }
    /* Unknown physical capacity uses the detected protocol's address window.
     * The caller validates fixed reference ranges before trusting scan data. */
    limit=p->capacity_bytes!=0U ? p->capacity_bytes:
        p->address_bytes==4U ? (1ULL<<32U):NS_ADDRESS_WINDOW_BYTES;
    if ((uint64_t)offset+bytes>limit) { return NS_ARGUMENT; }
    trace_clear(t);
    r=start(quad ? p->command:0x03U,offset,p->address_bytes,quad ? p->dummy_cycles:0U,
            bytes,quad ? p->transfer_mode:0U,false,engine==NS_DMA,(uint32_t)(uintptr_t)dst&0x7fffffffU);
    if (r!=NS_OK) { return r; }
    t->data_glb=ns_reg(NS_GLB);
    if (engine==NS_CPU) { return receive(dst,bytes,t); }
    r=wait_end(t,NS_DATA_TICKS);
    if (r==NS_OK) { t->dma_transfers=1U; t->dma_bytes=bytes; }
    return r;
}
int ns_read(const ns_profile_t *p, uint32_t offset, uint32_t bytes,
            uint32_t *dst, enum ns_engine engine, ns_trace_t *t)
{ return read_data(p,offset,bytes,dst,engine,true,t); }
int ns_read_single(const ns_profile_t *p, uint32_t offset, uint32_t bytes,
                   uint32_t *dst, ns_trace_t *t)
{ return read_data(p,offset,bytes,dst,NS_CPU,false,t); }
