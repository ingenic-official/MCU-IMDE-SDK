#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "hal_cpm.h"
#include "im_cache.h"
#include "im_log.h"
#include "im_sfc.h"
#include "sfc_perform_common.h"
#include "v1_cpu.h"
#include "nand_identity.h"
#include "scan_reader.h"
#include "scan_reader_cdt.h"
#include "nand_scan_device.h"
#include "nand_boot_scan.h"

/* Host patches this symbol using its ELF address. Dataset is a separate,
 * immutable RTOS binary appended to firmware, so its CRC is not circular.
 * magic/version/mode/divider/smp/engine/offset/bytes/crc/profile/CE/reserved */
const volatile uint32_t g_spl_scan_meta[12] __attribute__((used,aligned(4)))={
    0x53534d50U,1U,0U,6U,8U,0U,0x100000U,0U,0U,0U,0U,0U
};
static const uint32_t dividers[]={NAND_BOOT_SCAN_DIVIDERS};
#define FREQUENCIES (sizeof(dividers)/sizeof(dividers[0]))
static const uint32_t engines[]={SPL_SCAN_ENGINE_VALUES};
#define SCAN_CDT_DMA 2U
#define ENGINES (sizeof(engines)/sizeof(engines[0]))
#define MAX_BYTES (256U*1024U)
static uint32_t reference[MAX_BYTES/4U] __attribute__((aligned(128)));
static uint32_t buffer[MAX_BYTES/4U] __attribute__((aligned(128)));
static uint32_t header[32] __attribute__((aligned(128)));
static char maps[3][FREQUENCIES][2][33];
/* Retain successful point timings until the final joint P map is known.
 * Samples from failed or skipped points are never reported as qualified rates. */
typedef struct {
    uint32_t samples,load_sum_us,total_sum_us,load_min_us;
} performance_t;
static performance_t performance[ENGINES][FREQUENCIES][32];
static im_sfc_t sfc;
static const nand_spl_flash_t *chip;
static nand_spl_flash_t generic_chip;
static bool generic_read_only;
static ss_geometry_t geometry;
static uint32_t results,failures,controls,dropped,cdt_prepare_us;
uint32_t g_nand_spl_results, g_nand_spl_failed, g_nand_spl_controls;
static uint32_t flash_id;
static const nand_scan_device_profile_t *device_profile;
static uint32_t sclk_hz(uint32_t divider)
{ return NAND_BOOT_PARENT_HZ/(2U*divider); }
static const char *flash_spec(uint32_t divider)
{
    return nand_scan_flash_spec(device_profile,divider,NAND_BOOT_PARENT_HZ);
}
static int configure_control(void)
{ return ss_configure(20U,0U,0xae0U); }
static int configure(uint32_t divider,uint32_t smp)
{
    /* Both stages use the SPL ENV default CE values; do not recalculate them
     * from datasheet timing in nanoseconds. */
    return ss_configure(divider,smp,NAND_SCAN_CE_BITS);
}
static int read_id(void *context,uint8_t width,uint32_t *word)
{
    ss_trace_t trace={0};
    (void)context;
    return ss_command(0x9fU,0U,width,0U,3U,word,false,&trace);
}
static int identify(void)
{
    nand_id_trace_t id;
    uint32_t a0=0U,b0=0U,readback=0U;
    ss_trace_t trace={0};
    int r=nand_id_probe(read_id,NULL,&id);
    IM_LOGI("NAND_ID result=%s raw0=%08lx raw1=%08lx addr_bytes=%u error0=%d error1=%d",
        r==NAND_ID_OK ? "KNOWN":r==NAND_ID_UNKNOWN ? "UNKNOWN":"FAIL",(unsigned long)id.raw[0],(unsigned long)id.raw[1],
        (unsigned int)id.address_width,id.errors[0],id.errors[1]);
    if (r!=NAND_ID_OK && r!=NAND_ID_UNKNOWN) {
        const char *reason=r==NAND_ID_IO ? "id_io_error":"id_probe_error";
        IM_LOGE("DEVICE_FAIL reason=%s name=UNKNOWN name_source=NONE; no feature writes",reason);
        return -1;
    }
    flash_id=id.word;
    chip=nand_spl_flash_find((uint8_t)id.word,(uint8_t)(id.word>>8U));
    generic_read_only=chip==NULL;
    if (generic_read_only) {
        if (nand_spl_flash_contains((uint8_t)id.word,(uint8_t)(id.word>>8U))) {
            IM_LOGE("DEVICE_FAIL reason=unsupported_layout_or_ecc; requires 2048-byte pages and supported SPL ECC; no feature writes");
            return -1;
        }
        generic_chip=(nand_spl_flash_t){"UNKNOWN",(uint16_t)(((id.word&255U)<<8U)|((id.word>>8U)&255U)),
            2048U,0U,2U,0U,0U,0U};
        chip=&generic_chip;
        device_profile=NULL;
        geometry=(ss_geometry_t){2048U,0U,0U,0U,0U,0U,true};
        IM_LOGW("This SPL table does not list Flash ID=%04x; continuing with a generic read-only scan. A pass does not mean the SPL supports this device.",chip->id);
        IM_LOGW("SPL_SUPPORT=UNSUPPORTED id=%04x source=BUNDLED_SPL_TABLE protocol=GENERIC_READ_ONLY ECC=NOT_DECODED",chip->id);
        IM_LOGI("GENERIC_PROTOCOL stage=SPL page_bytes=2048 column_bytes=2 pages_per_block=UNKNOWN cmd=6b dummy=8 QE=UNCHANGED feature_writes=0 array_writes=0 OOB=NOT_INTERPRETED PLANE=NOT_INFERRED");
        return 0;
    }
    IM_LOGI("SPL_SUPPORT=TABLE_ENTRY id=%04x source=BUNDLED_SPL_TABLE",chip->id);
    IM_LOGI("NAND_DEVICE name=%s id=%04x page_bytes=%lu ppb=%lu name_source=SPL_TABLE capacity=UNKNOWN ordering_suffix=NOT_IDENTIFIED",
        chip->name,chip->id,(unsigned long)chip->page_size,(unsigned long)chip->pages_per_block);
    device_profile=nand_scan_device_profile(chip->id);
    IM_LOGI("FLASH_LIMIT id=%04x clock_limit_hz=%lu source=%s conditions=%s scope=DATASHEET_REFERENCE_ONLY",
        chip->id,(unsigned long)nand_scan_clock_limit(device_profile),
        nand_scan_limit_source(device_profile),nand_scan_limit_conditions(device_profile));
    /* ECC decoding comes directly from the first matching SPL entry. */
    if (device_profile==NULL) {
        IM_LOGE("DEVICE_FAIL id=%04x reason=no_current_SPL_protocol_profile; no feature writes",chip->id); return -1;
    }
    geometry=(ss_geometry_t){chip->page_size,chip->pages_per_block,(uint8_t)(chip->id),
        device_profile->ecc_shift,device_profile->ecc_width,device_profile->ecc_error_mask,false};
    IM_LOGI("SCAN_SUPPORT id=%04x geometry=SUPPORTED protocol=SUPPORTED hardware_qualification=NOT_ESTABLISHED",chip->id);
    if (configure_control()!=SS_OK ||
        ss_command(0x0fU,0xa0U,1U,0U,1U,&a0,false,&trace)!=SS_OK ||
        ss_command(0x0fU,0xb0U,1U,0U,1U,&b0,false,&trace)!=SS_OK) { return -1; }
    /* Match the SPL: preserve B0[7] on GD M7 and XCSP devices, clear reserved
     * bits, and set QE/ECC. */
    a0=0U;
    bool preserve_b0_bit7 = nand_scan_preserve_b0_bit7(chip->id);
    b0=nand_scan_b0_value(chip->id,(uint8_t)b0);
    uint8_t required_b0_mask=nand_scan_required_b0_mask(chip->id);
    if (ss_command(0x1fU,0xa0U,1U,0U,1U,&a0,true,&trace)!=SS_OK ||
        ss_command(0x1fU,0xb0U,1U,0U,1U,&b0,true,&trace)!=SS_OK ||
        ss_command(0x0fU,0xb0U,1U,0U,1U,&readback,false,&trace)!=SS_OK ||
        (readback&required_b0_mask)!=required_b0_mask) {
        IM_LOGE("FEATURE_FAIL B0=%02lx written=%02lx required_mask=%02x policy=%s",(unsigned long)readback,
            (unsigned long)b0,(unsigned int)required_b0_mask,preserve_b0_bit7 ? "PRESERVE_BIT7_ECC_QUAD":"ECC_BUF_QUAD");
        return -1;
    }
    IM_LOGI("PROTOCOL cmd=6b address_bytes=2 dummy=8 fifo_words=32 dma_burst=32 OIP=PER_ENGINE extra500us=0 CDT=PER_ENGINE CGE=0 feature_policy=%s B0=%02lx",
        preserve_b0_bit7 ? "PRESERVE_BIT7_ECC_QUAD":"ECC_BUF_QUAD",
        (unsigned long)readback);
    return 0;
}
static const char *engine_name(uint32_t engine)
{
    return engine==SS_CPU ? "CPU":engine==SS_DMA ? "DMA":
        engine==SCAN_CDT_DMA ? "CDT_DMA":"UNKNOWN";
}
static const char *engine_reader(uint32_t engine)
{ return engine==SCAN_CDT_DMA ? "CDT":"DIRECT"; }
/* Decimal KB/s. Use all successful rounds before integer division so the
 * displayed average in microseconds does not introduce another rounding. */
static uint32_t scan_rate_kbps(uint32_t bytes,uint32_t rounds,uint32_t elapsed_us)
{
    return elapsed_us==0U ? 0U:
        (uint32_t)(((uint64_t)bytes*rounds*1000U)/elapsed_us);
}
static void report_performance(uint32_t engine_index,uint32_t frequency,const char *joint)
{
    uint32_t engine=engines[engine_index],qualified=0U,rom_timed=0U,spl_timed=0U;
    uint32_t rom_samples=0U,spl_samples=0U;
    uint64_t rom_us=0U,load_us=0U,total_us=0U;
    uint64_t rom_rates=0U,load_rates=0U,total_rates=0U;
    for (uint32_t smp=0U;smp<32U;++smp) {
        if (joint[smp]!='P') { continue; }
        const nand_rom_timing_t *r=&g_nand_rom_timing[frequency][smp];
        const performance_t *p=&performance[engine_index][frequency][smp];
        ++qualified;
        if (r->samples==ROM_SCAN_PASSES*ROM_SCAN_ROUNDS && r->read_sum_us!=0U &&
            g_nand_rom_bytes_per_round!=0U) {
            ++rom_timed;rom_samples+=r->samples;rom_us+=r->read_sum_us;
            rom_rates+=scan_rate_kbps(g_nand_rom_bytes_per_round,r->samples,r->read_sum_us);
        }
        if (p->samples==SPL_SCAN_PASSES*SPL_SCAN_ROUNDS && p->load_min_us!=0U &&
            p->load_sum_us!=0U && p->total_sum_us!=0U) {
            ++spl_timed;spl_samples+=p->samples;load_us+=p->load_sum_us;total_us+=p->total_sum_us;
            load_rates+=scan_rate_kbps(g_spl_scan_meta[7],p->samples,p->load_sum_us);
            total_rates+=scan_rate_kbps(g_spl_scan_meta[7],p->samples,p->total_sum_us);
        }
    }
    if (qualified==0U || rom_timed!=qualified) {
        IM_LOGI("PERFORMANCE stage=ROM_SINGLE divider=%lu dataset=%s bytes_per_round=%lu qualified_smps=%lu timed_smps=%lu status=UNAVAILABLE reason=%s",
            (unsigned long)dividers[frequency],generic_read_only ? "SPL_ONLY":"SPL_AND_PATTERN",
            (unsigned long)g_nand_rom_bytes_per_round,(unsigned long)qualified,(unsigned long)rom_timed,
            qualified==0U ? "NO_QUALIFIED_SMP":"INVALID_TIMING");
    } else {
        IM_LOGI("PERFORMANCE stage=ROM_SINGLE divider=%lu dataset=%s bytes_per_round=%lu qualified_smps=%lu timed_smps=%lu samples=%lu read_avg_us=%lu read_avg_KBps=%lu rate_average=ARITHMETIC_OVER_SMPS status=MEASURED kb_bytes=1000",
            (unsigned long)dividers[frequency],generic_read_only ? "SPL_ONLY":"SPL_AND_PATTERN",
            (unsigned long)g_nand_rom_bytes_per_round,(unsigned long)qualified,(unsigned long)rom_timed,
            (unsigned long)rom_samples,(unsigned long)(rom_us/rom_samples),(unsigned long)(rom_rates/qualified));
    }
    if (qualified==0U || spl_timed!=qualified) {
        IM_LOGI("PERFORMANCE stage=SPL_QUAD_DMA engine=%s divider=%lu dataset=REFERENCE_RTOS bytes_per_round=%lu qualified_smps=%lu timed_smps=%lu status=UNAVAILABLE reason=%s",
            engine_name(engine),(unsigned long)dividers[frequency],(unsigned long)g_spl_scan_meta[7],
            (unsigned long)qualified,(unsigned long)spl_timed,
            qualified==0U ? "NO_QUALIFIED_SMP":"INVALID_TIMING");
    } else {
        IM_LOGI("PERFORMANCE stage=SPL_QUAD_DMA engine=%s divider=%lu dataset=REFERENCE_RTOS bytes_per_round=%lu qualified_smps=%lu timed_smps=%lu samples=%lu load_avg_us=%lu total_avg_us=%lu load_avg_KBps=%lu total_avg_KBps=%lu rate_average=ARITHMETIC_OVER_SMPS status=MEASURED kb_bytes=1000",
            engine_name(engine),(unsigned long)dividers[frequency],(unsigned long)g_spl_scan_meta[7],
            (unsigned long)qualified,(unsigned long)spl_timed,(unsigned long)spl_samples,
            (unsigned long)(load_us/spl_samples),
            (unsigned long)(total_us/spl_samples),(unsigned long)(load_rates/qualified),
            (unsigned long)(total_rates/qualified));
    }
}
typedef struct {
    int error;
    uint32_t header_us,load_us,total_us,crc,physical_crc,mismatch;
    ss_trace_t trace;
} trial_t;
static int transfer(uint32_t engine,bool capture,trial_t *t)
{
    uint32_t i,bytes=g_spl_scan_meta[7],offset=g_spl_scan_meta[6];
    uint32_t *dst=capture ? reference:buffer;
    bool dma=engine!=SS_CPU;
    uintptr_t irq;
    uint64_t start,begin,loaded;
    (void)memset(t,0,sizeof(*t));
    t->mismatch=UINT32_MAX;
    if (engine>SCAN_CDT_DMA || (engine==SCAN_CDT_DMA && !SPL_SCAN_HAS_CDT)) {
        t->error=SS_ARGUMENT; return -1;
    }
    for (i=0U;i<bytes/4U;++i) { dst[i]=capture ? 0xdeadbeefU:~reference[i]; }
    (void)memset(header,0xa5,sizeof(header));
    if (im_log_flush()!=IM_OK) { t->error=SS_ARGUMENT; return -1; }
    irq=v1_cpu_irq_save();
    start=ss_ticks();
    if (dma) { sys_cache_data_clean_invalidate_by_addr(dst,bytes); }
    begin=ss_ticks();
    /* Header/OOB remain CPU operations, matching the proposed SPL DMA path. */
    t->error=ss_read(&geometry,offset+0x114U,32U,header,SS_CPU,&t->trace);
    t->header_us=(uint32_t)((ss_ticks()-begin)/24U);
    if (t->error==SS_OK && (header[0]!=0x534f5452U || header[1]!=1U ||
        header[7]!=0x80000000U || header[3]-header[7]!=bytes)) { t->error=SS_ARGUMENT; }
    loaded=ss_ticks();
    if (t->error==SS_OK) {
#if SPL_SCAN_HAS_CDT
        if (engine==SCAN_CDT_DMA)
            t->error=ss_read_cdt(&geometry,offset,bytes,dst,SS_DMA,&t->trace);
        else
#endif
            t->error=ss_read(&geometry,offset,bytes,dst,(enum ss_engine)engine,&t->trace);
    }
    t->load_us=(uint32_t)((ss_ticks()-loaded)/24U);
    /* A timed-out DMA must be quiesced before any buffer read/cache operation. */
    if (ss_stop()!=SS_OK) { v1_cpu_irq_restore(irq); IM_LOGE("FATAL cannot_stop_SFC; stop scan"); for (;;) { } }
    if (dma) { sys_cache_data_invalidate_by_addr(dst,bytes); }
    else { sys_cache_data_clean_by_addr(dst,bytes); }
    t->total_us=(uint32_t)((ss_ticks()-start)/24U);
    v1_cpu_irq_restore(irq);
    if (t->error!=SS_OK) { return -1; }
    if (t->trace.data_glb!=(engine==SCAN_CDT_DMA ? SS_GLB_CDT_DMA:
                           dma ? SS_GLB_DMA:SS_GLB_CPU)) {
        t->error=SS_ARGUMENT;
        return -1;
    }
    t->crc=ss_crc32(dst,bytes);
    t->physical_crc=ss_crc32((const volatile void *)((uintptr_t)dst&0x7fffffffU),bytes);
    if (!capture) {
        for (i=0U;i<bytes/4U;++i) { if (dst[i]!=reference[i]) { t->mismatch=i; break; } }
    }
    return t->crc==g_spl_scan_meta[8] && t->physical_crc==g_spl_scan_meta[8] &&
        (capture || t->mismatch==UINT32_MAX) &&
        (!dma || (t->trace.dma_bytes==bytes && t->trace.dma_pages!=0U)) ? 0:-1;
}
static int control(const char *stage)
{
    trial_t trial;
    int r;
    if (configure_control()!=SS_OK) { return -1; }
    r=transfer(SS_CPU,controls==0U,&trial);
    ++controls;
    IM_LOGI("CONTROL stage=%s result=%s crc=%08lx physical_crc=%08lx expected=%08lx error=%d",
        stage,r==0 ? "PASS":"FAIL",(unsigned long)trial.crc,(unsigned long)trial.physical_crc,
        (unsigned long)g_spl_scan_meta[8],trial.error);
    return r;
}
static int scan(void)
{
    uint32_t f,engine_index,engine,pass,n,round;
    uint32_t qualified[3][FREQUENCIES]={{0U}};
    (void)memset(performance,0,sizeof(performance));
    for (f=0U;f<FREQUENCIES;++f) {
        uint32_t ce=NAND_SCAN_CE_BITS,eligible=0U;
        if (g_nand_rom_qualified_map[f][32]!='\0') { return -1; }
        for (n=0U;n<32U;++n) {
            if (g_nand_rom_qualified_map[f][n]=='P') { ++eligible; }
        }
        IM_LOGI("FREQUENCY divider=%lu sclk_hz=%lu rom_passed_smps=%lu CE_codes=%lu/%lu/%lu flash_spec=%s",
            (unsigned long)dividers[f],(unsigned long)sclk_hz(dividers[f]),
            (unsigned long)eligible,(unsigned long)((ce>>11U)&3U),(unsigned long)((ce>>9U)&3U),(unsigned long)((ce>>5U)&15U),
            flash_spec(dividers[f]));
        for (engine_index=0U;engine_index<ENGINES;++engine_index) {
            engine=engines[engine_index];
            for (pass=0U;pass<SPL_SCAN_PASSES;++pass) {
                for (n=0U;n<32U;++n) { maps[engine][f][pass][n]='F'; }
                maps[engine][f][pass][32]='\0';
            }
        }
        for (engine_index=0U;engine_index<ENGINES;++engine_index) {
            engine=engines[engine_index];
            IM_LOGI("PATH engine=%s reader=%s OIP=%s CDT=%u data_glb=%08lx ecc_check=%s",
                engine_name(engine),engine_reader(engine),
                engine==SCAN_CDT_DMA ? "HARDWARE":"SOFTWARE",
                engine==SCAN_CDT_DMA ? 1U:0U,
                (unsigned long)(engine==SCAN_CDT_DMA ? SS_GLB_CDT_DMA:
                                engine==SS_DMA ? SS_GLB_DMA:SS_GLB_CPU),
                generic_read_only ? "NOT_DECODED":engine==SCAN_CDT_DMA ? "AFTER_DMA":"BEFORE_DATA");
            if (control("before_engine")!=0) { return -1; }
            for (pass=0U;pass<SPL_SCAN_PASSES;++pass) {
                for (n=0U;n<32U;++n) {
                    uint32_t smp=pass==0U ? n:31U-n,completed=0U,sum=0U,total=0U,min=UINT32_MAX,max=0U;
                    uint32_t actual_clock,actual_dev;
                    trial_t t={0};
                    if (!nand_boot_scan_spl_eligible(g_nand_rom_qualified_map[f][smp])) { continue; }
                    int r=configure(dividers[f],smp);
                    actual_clock=ss_sfccdr(); actual_dev=ss_reg(4U);
                    if (r!=SS_OK) { t.error=r; }
                    if (r==SS_OK) {
                        for (round=0U;round<SPL_SCAN_ROUNDS;++round) {
                            if (ss_crc32(reference,g_spl_scan_meta[7])!=g_spl_scan_meta[8]) { return -1; }
                            r=transfer(engine,false,&t);
                            if (r!=0) { break; }
                            ++completed; sum+=t.load_us; total+=t.total_us;
                            if (t.load_us<min) { min=t.load_us; }
                            if (t.load_us>max) { max=t.load_us; }
                        }
                    }
                    maps[engine][f][pass][smp]=completed==SPL_SCAN_ROUNDS ? 'P':'F';
                    if (completed==SPL_SCAN_ROUNDS) {
                        performance_t *p=&performance[engine_index][f][smp];
                        if (p->samples==0U || min<p->load_min_us) { p->load_min_us=min; }
                        p->samples+=completed;p->load_sum_us+=sum;p->total_sum_us+=total;
                    }
                    ++results;
                    if (completed!=SPL_SCAN_ROUNDS) { ++failures; }
                    IM_LOGI("RESULT engine=%s pass=%lu divider=%lu sclk_hz=%lu smp=%lu result=%s rounds=%lu load_us=%lu total_us=%lu min_us=%lu max_us=%lu reader=%s bytes=%lu load_KBps=%lu total_KBps=%lu load_sum_us=%lu total_sum_us=%lu cdt_prepare_us=%lu",
                        engine_name(engine),(unsigned long)pass,(unsigned long)dividers[f],
                        (unsigned long)sclk_hz(dividers[f]),(unsigned long)smp,
                        completed==SPL_SCAN_ROUNDS ? "PASS_CANDIDATE":"FAIL",(unsigned long)completed,
                        (unsigned long)(completed!=0U ? sum/completed:0U),
                        (unsigned long)(completed!=0U ? total/completed:0U),
                        (unsigned long)(completed!=0U ? min:0U),(unsigned long)max,
                        engine_reader(engine),(unsigned long)g_spl_scan_meta[7],
                        (unsigned long)scan_rate_kbps(g_spl_scan_meta[7],completed,sum),
                        (unsigned long)scan_rate_kbps(g_spl_scan_meta[7],completed,total),
                        (unsigned long)sum,(unsigned long)total,
                        (unsigned long)(engine==SCAN_CDT_DMA ? cdt_prepare_us:0U));
                    IM_LOGI("DETAIL error=%d crc=%08lx physical_crc=%08lx word=%08lx SR=%08lx status=%02lx row=%lu DMA_pages=%lu DMA_bytes=%lu SFCCDR=%08lx DEV_CONF=%08lx GLB=%08lx",
                        t.error,(unsigned long)t.crc,(unsigned long)t.physical_crc,(unsigned long)t.mismatch,
                        (unsigned long)t.trace.sr,(unsigned long)t.trace.status,(unsigned long)t.trace.row,
                        (unsigned long)t.trace.dma_pages,(unsigned long)t.trace.dma_bytes,
                        (unsigned long)actual_clock,(unsigned long)actual_dev,(unsigned long)t.trace.data_glb);
                    if (ss_stop()!=SS_OK) { return -1; }
                    if (r!=0 && control("after_failure")!=0) { return -1; }
                }
                IM_LOGI("SWEEP stage=SPL_PAYLOAD engine=%s pass=%lu divider=%lu map=%s",
                    engine_name(engine),(unsigned long)pass,(unsigned long)dividers[f],maps[engine][f][pass]);
            }
            if (control("after_engine")!=0) { return -1; }
        }
    }
    IM_LOGI("--------------");
    IM_LOGI("SPL RTOS read statistics and final two-stage summary.");
    IM_LOGI("Detected Flash model, actual ID and page/block geometry follow.");
    IM_LOGI("FLASH_SUMMARY stage=SPL name=%s id=%02x:%02x:%02x page_bytes=%lu pages_per_block=%s block_count=UNKNOWN capacity_bytes=UNKNOWN reference_bytes=%lu name_source=%s SPL_SUPPORT=%s ECC=%s ordering_suffix=NOT_IDENTIFIED",
        chip->name,(unsigned int)(flash_id&255U),(unsigned int)((flash_id>>8U)&255U),
        (unsigned int)((flash_id>>16U)&255U),(unsigned long)chip->page_size,
        generic_read_only ? "UNKNOWN":"64",(unsigned long)g_spl_scan_meta[7],generic_read_only ? "GENERIC_READ_ONLY":"SPL_TABLE",
        generic_read_only ? "UNSUPPORTED":"TABLE_ENTRY",generic_read_only ? "NOT_DECODED":"SPL_TABLE");
    if (generic_read_only) {
        IM_LOGI("GENERIC_READ_ONLY: CRC/word comparisons qualify these reads only; ECC/OOB/block geometry and actual SPL support remain unverified.");
    }
    IM_LOGI("--------------");
    IM_LOGI("sclk_hz is the Flash SCLK pin frequency in Hz, not the SFC device clock.");
    IM_LOGI("sclk_hz is the Flash SCLK pin frequency in Hz, not the SFC device clock.");
    IM_LOGI("Both stages use the SPL ENV default CE=0/0/1; see FREQUENCY for actual values. Preparation and recovery use conservative CE values.");
    IM_LOGI("Both stages use SPL ENV default CE=0/0/1; see FREQUENCY; reference/recovery retain conservative CE.");
    IM_LOGI("Selected payload engines=%s; CPU19.8MHz/SMP0 reference/recovery checks remain enabled",SPL_SCAN_ENGINE_NAMES);
    IM_LOGI("P=all configured passes/rounds passed full RTOS CRC/physical CRC/word compare; F=failed; passes=%u rounds=%u",
        SPL_SCAN_PASSES,SPL_SCAN_ROUNDS);
    if (SPL_SCAN_PASSES==1U && SPL_SCAN_ROUNDS==1U) {
        IM_LOGI("SINGLE_READ_SCREENING: one read per frequency/SMP; P is an initial candidate, not repeated stability validation");
    }
    IM_LOGI("--------------");
    IM_LOGI("CPU=FIFO32; DMA=DIRECT; maximum burst=32 beats; header=CPU; generic=NO_OOB_OR_ECC_DECODE; SPL_BOOT=NOT_RECHECKED");
    IM_LOGI("TIMING_SCOPE load_us=%s total_us=PRECACHE_HEADER_PAYLOAD_STOP_POSTCACHE excluded=CONFIG_PREPARE_CRC_COMPARE_UART kb_bytes=1000",
        generic_read_only ? "PAYLOAD_READER_NO_OOB_ECC_DECODE":"PAYLOAD_READER_WITH_OOB_AND_ECC");
    IM_LOGI("load_KBps/total_KBps use decimal KB=1000 bytes; DMA=DIRECT, CDT_DMA=CDT; hardware poll count is not a software status-read count");
    IM_LOGI("Each frequency reports mean rates over joint-passing SMPs plus the joint P/F map, without listing or recommending individual SMPs; ROM includes page load/status polling/500us wait/reads.");
    IM_LOGI("ROM dataset=full SPL plus 64-page pattern (generic: SPL only); SPL DMA dataset=reference RTOS; see bytes_per_round.");
    IM_LOGI("Compute KB/s from bytes_per_round * samples * 1000 / summed microseconds per SMP, then take the equal-weight arithmetic mean across joint-passing SMPs.");
    IM_LOGI("load includes page load/status polling and known-device ECC/OOB checks; total adds cache/header/stop. Both exclude CRC, compare, UART and clock configuration.");
    IM_LOGI("No joint P or valid timing means UNAVAILABLE; rates never substitute theoretical wire speed or failed samples.");
    IM_LOGI("--------------");
    IM_LOGI("Model name comes from SPL_TABLE; READ ID does not establish the complete ordering suffix; verify the actual Flash datasheet.");
    IM_LOGI("FLASH_LIMIT is device-specific; clock_limit_hz=0 means NOT_VERIFIED, not a zero-Hz device rating.");
    IM_LOGI("WITHIN_REFERENCE_LIMIT compares a datasheet reference only; electrical conditions, board timing and long-term stability are not certified.");
    IM_LOGI("OVERSPEC_EXPERIMENT exceeds this device reference; NOT_VERIFIED has no checked reference; P does not imply datasheet compliance.");
    IM_LOGI("Require COMPLETE + LOG_HEALTH dropped=0; user-selected settings still require real SPL boot validation.");
    IM_LOGI("--------------");
    IM_LOGI("Only qualified_map is shown, from SMP0 to SMP31: P requires all single-line and quad-DMA sweeps/rounds to pass; otherwise F.");
    IM_LOGI("spl_attempted_smps=points scanned by SPL; skipped_by_rom_smps=points skipped after ROM failure; qualified_smps=joint P count.");
    IM_LOGI("Skipped SPL points are F; they are not measured SPL read failures. Choose the final setting from qualified_map.");
    IM_LOGI("--------------");
    IM_LOGI("qualified_map uses SPL ENV default CE=0/0/1; SDK timing values do not override the scan.");
    IM_LOGI("A measured P is not datasheet timing certification; repeat the scan after changing ENV CE.");
    IM_LOGI("scan_status: MEASURED_CANDIDATE=measured candidate; NO_PASS=no passing SMP; EXPERIMENT_ONLY=above a known clock limit.");
    IM_LOGI("REFERENCE_LIMIT_NOT_VERIFIED: this device clock limit is unverified; P is an experimental result only.");
    IM_LOGI("--------------");
    for (engine_index=0U;engine_index<ENGINES;++engine_index) {
        engine=(uint32_t)engines[engine_index];
        for (f=0U;f<FREQUENCIES;++f) {
            char map[33];
            for (n=0U;n<32U;++n) {
                bool passed=true;
                for (pass=0U;pass<SPL_SCAN_PASSES;++pass) {
                    if (maps[engine][f][pass][n]!='P') { passed=false; }
                }
                map[n]=passed ? 'P':'F';
                if (passed) { ++qualified[engine][f]; }
            }
            map[32]='\0';
            uint32_t divider=dividers[f];
            const char *status=nand_scan_result_status(device_profile,qualified[engine][f],
                divider,NAND_BOOT_PARENT_HZ);
            IM_LOGI("SPL_TABLE engine=%s divider=%lu sclk_hz=%lu ce=0/0/1 base_dev_conf=%08lx ce_policy=%s passed_smps=%lu scan_status=%s flash_spec=%s reader=%s",
                engine_name(engine),(unsigned long)divider,(unsigned long)sclk_hz(divider),
                (unsigned long)(NAND_SCAN_CE_BITS|7U),NAND_SCAN_CE_POLICY,
                (unsigned long)qualified[engine][f],status,flash_spec(divider),engine_reader(engine));

            {
                char joint[33];
                uint32_t attempted=0U,joint_passed=0U;
                for (n=0U;n<32U;++n) {
                    bool spl_passed=true;
                    for (pass=0U;pass<SPL_SCAN_PASSES;++pass) {
                        if (maps[engine][f][pass][n]!='P') { spl_passed=false; }
                    }
                    if (g_nand_rom_qualified_map[f][n]=='P') { ++attempted; }
                    joint[n]=nand_boot_scan_joint_result(g_nand_rom_qualified_map[f][n],
                        spl_passed ? map[n]:'F');
                    if (joint[n]=='P') { ++joint_passed; }
                }
                joint[32]='\0';
                IM_LOGI("TABLE engine=%s divider=%lu sclk_hz=%lu qualified_map=%s spl_attempted_smps=%lu skipped_by_rom_smps=%lu qualified_smps=%lu",
                    engine_name(engine),(unsigned long)divider,(unsigned long)sclk_hz(divider),
                    joint,(unsigned long)attempted,
                    (unsigned long)(32U-attempted),(unsigned long)joint_passed);
                report_performance(engine_index,f,joint);
            }
            IM_LOGI("--------------");
        }
    }
    return 0;
}
int nand_spl_scan_stage(void)
{
    uint32_t cpu=0U,mpll=0U,apll=0U,extal=0U;
    im_sfc_config_t cfg;
    int r=-1;
    bool opened=false;
    dropped=im_log_get_dropped_count();
    IM_LOGI("SPL_RTOS_READ_SCAN_V1 mode=%lu frequencies=%lu engines=%lu engine_list=%s passes=%u rounds=%u smps=32 reader_rev=3 report_rev=1 device_profile_rev=1 ecc_policy=SPL_TABLE_OR_GENERIC_CRC_ONLY fifo_words=32 dma_burst=32 ce_policy=%s engine_report_rev=1 cdt_reader_rev=1 rate_unit=KB_PER_S kb_bytes=1000",
        (unsigned long)g_spl_scan_meta[2],(unsigned long)FREQUENCIES,(unsigned long)ENGINES,
        SPL_SCAN_ENGINE_NAMES,SPL_SCAN_PASSES,SPL_SCAN_ROUNDS,
        g_spl_scan_meta[2]==0U ? NAND_SCAN_CE_POLICY:"PROBE_SELECTED");
    if (g_spl_scan_meta[0]!=0x53534d50U || g_spl_scan_meta[1]!=1U) { goto out; }
    if (g_spl_scan_meta[2]==1U) {
        if (g_spl_scan_meta[5]>SCAN_CDT_DMA) { goto out; }
        uint32_t desired=0x00000100U|(g_spl_scan_meta[3]-1U);
        uint32_t dev=(g_spl_scan_meta[4]<<16U)|g_spl_scan_meta[10]|7U;
        if (ss_sfccdr()!=desired || ss_reg(4U)!=dev ||
            (ss_reg(0U)&~(1U<<6U))!=SS_GLB_CPU) {
            IM_LOGE("SPL_BOOT_RESULT result=FAIL runtime_registers_changed"); goto out;
        }
        IM_LOGI("SPL_BOOT_RESULT engine=%s divider=%lu smp=%lu result=PASS_ENTRY full_rtos_crc=SPL_CHECKED repeats=1 reader=%s engine_code=%lu",
            engine_name(g_spl_scan_meta[5]),(unsigned long)g_spl_scan_meta[3],(unsigned long)g_spl_scan_meta[4],
            engine_reader(g_spl_scan_meta[5]),(unsigned long)g_spl_scan_meta[5]);
        /* This entry verifies retained SPL registers without issuing new SFC
         * commands. The SPL did not hand its observed RDID to this RTOS, so
         * neither a build-time CD71 assumption nor its rating is justified. */
        IM_LOGI("SPL_BOOT_SCOPE flash_spec=NOT_VERIFIED clock_limit_hz=0 source=NOT_AVAILABLE_IN_RTOS_PROBE device_id=UNKNOWN");
        IM_LOGI("SPL_BOOT_CE codes=%lu/%lu/%lu DEV_CONF=%08lx",
            (unsigned long)((g_spl_scan_meta[10]>>11U)&3U), (unsigned long)((g_spl_scan_meta[10]>>9U)&3U),
            (unsigned long)((g_spl_scan_meta[10]>>5U)&15U), (unsigned long)dev);
        IM_LOGI("SPL_BOOT_NOTE one successful entry only; repeat cold starts and qualify customer conditions");
        r=0; goto out;
    }
    if (g_spl_scan_meta[2]!=0U || g_spl_scan_meta[7]<0x134U || g_spl_scan_meta[7]>MAX_BYTES ||
        (g_spl_scan_meta[7]&3U)!=0U || g_spl_scan_meta[6]!=0x100000U) { goto out; }
    if (SPL_SCAN_PASSES!=ROM_SCAN_PASSES || SPL_SCAN_ROUNDS!=ROM_SCAN_ROUNDS) { goto out; }
    for (uint32_t f=0U;f<FREQUENCIES;++f) {
        if (dividers[f]!=g_nand_boot_dividers[f] || g_nand_rom_qualified_map[f][32]!='\0') { goto out; }
        for (uint32_t n=0U;n<32U;++n) {
            if (g_nand_rom_qualified_map[f][n]!='P' && g_nand_rom_qualified_map[f][n]!='F') { goto out; }
        }
    }
    if (hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_CCLK,&cpu)!=IM_OK ||
        hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_APLL,&apll)!=IM_OK ||
        hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_MPLL,&mpll)!=IM_OK ||
        hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_EXTAL,&extal)!=IM_OK) { goto out; }
    IM_LOGI("CLOCKS cpu_hz=%lu apll_hz=%lu mpll_hz=%lu extal_hz=%lu",
        (unsigned long)cpu,(unsigned long)apll,(unsigned long)mpll,(unsigned long)extal);
    if (cpu!=792000000U || apll!=792000000U || mpll!=1000000000U || extal!=24000000U) { goto out; }
    if (hal_cpm_clk_set_parent(HAL_CPM_ID_CLK_CGU_SFC,HAL_CPM_ID_CLK_SCLK_A)!=IM_OK ||
        im_sfc_config_default(&cfg)!=IM_OK || sfc_perform_apply_board_timing(&cfg)!=IM_OK) { goto out; }
    cfg.clock.default_rate_hz=0U; cfg.use_irq=false;
    if (im_sfc_init(&sfc,&cfg)!=IM_OK) { goto out; }
    opened=true;
    if (configure_control()!=SS_OK || identify()!=0) { goto out; }
#if SPL_SCAN_HAS_CDT
    {
        uint64_t begin;
        uintptr_t irq;
        int prepared;
        if (im_log_flush()!=IM_OK) { goto out; }
        irq=v1_cpu_irq_save();
        begin=ss_ticks();
        prepared=ss_cdt_prepare();
        cdt_prepare_us=(uint32_t)((ss_ticks()-begin)/24U);
        v1_cpu_irq_restore(irq);
        IM_LOGI("CDT_PREPARE result=%s elapsed_us=%lu outside_load_us=1 scope=ONCE_PER_SCAN",
            prepared==SS_OK ? "PASS":"FAIL",(unsigned long)cdt_prepare_us);
        if (prepared!=SS_OK) { goto out; }
    }
#endif
    IM_LOGI("REFERENCE offset=%08lx bytes=%lu expected_crc=%08lx array_writes=0 clock_limit_hz=%lu",
        (unsigned long)g_spl_scan_meta[6],(unsigned long)g_spl_scan_meta[7],(unsigned long)g_spl_scan_meta[8],
        (unsigned long)nand_scan_clock_limit(device_profile));
    if (control("baseline")!=0 || control("baseline_repeat")!=0) {
        if (generic_read_only) {
            IM_LOGE("GENERIC_PROTOCOL_NOT_CONFIRMED stage=SPL; check 2048-byte page layout, 6Bh protocol, existing QE state and control timing; feature_writes=0 array_writes=0");
        }
        goto out;
    }
    if (scan()!=0) { goto out; }
    r=0;
out:
    if (opened) {
        if (ss_stop()!=SS_OK) { r=-1; }
        (void)im_sfc_deinit(&sfc);
    }
    if (im_log_flush()!=IM_OK || im_log_get_dropped_count()!=dropped) { r=-1; }
    IM_LOGI("PHASE_LOG_HEALTH stage=SPL dropped=%lu",(unsigned long)(im_log_get_dropped_count()-dropped));
    g_nand_spl_results=results;
    g_nand_spl_failed=failures;
    g_nand_spl_controls=controls;
    IM_LOGI("PHASE_END stage=SPL result=%s results=%lu failed=%lu controls=%lu",
        r==0 ? "PASS":"FAIL",(unsigned long)results,(unsigned long)failures,(unsigned long)controls);
    (void)im_log_flush();
    return r;
}
