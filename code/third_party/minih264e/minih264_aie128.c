/*
 * Bit-exact AIE128 kernels for minih264e.
 *
 * The P-frame encoder spends most of its time evaluating integer SAD
 * candidates and generating fractional-luma predictors.  These routines keep
 * the scalar formulas and rounding unchanged, but process 8/16 pixels per
 * instruction.  No SR*SUM instruction is used; reductions are performed with
 * per-lane additions followed by a short scalar tail sum.
 *
 * Hot pure-arithmetic intrinsic chains are expressed with explicitly typed
 * temporaries for the fully-unrolled test build. Loads and stores remain in
 * their original order; chains with observable memory effects are not
 * reassociated.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <riscv_aie.h>

#include "minih264_aie128.h"

#if defined(__riscv) && IM_SIMD_MINIH264_AIE128_CPU_BOOST
#include <driver/clk.h>
#endif

#define IM_SIMD_MINIH264_AIE_ALIGN 16

int minih264_aie128_fractional_enabled;
int minih264_aie128_fractional_fused_enabled;
int minih264_aie128_widen_enabled;
int minih264_aie128_word_shuffle_enabled;
int minih264_aie128_half_pack_enabled;
int minih264_aie128_hpel_reuse_enabled;
int minih264_aie128_filter_pairs_enabled;
int minih264_aie128_diamond_enabled;
int minih264_aie128_sad4_enabled;
int minih264_aie128_skip_fused_enabled;
int minih264_aie128_hpel_axis_enabled;
int minih264_aie128_deblock_flat_enabled;
int minih264_aie128_edge_save_enabled;
int minih264_aie128_residual_bound_enabled;
int minih264_aie128_deblock_words_enabled;
int minih264_aie128_hpel_triplet_enabled;
int minih264_aie128_hpel_shift_enabled;
int minih264_aie128_mv_pack_enabled;
int minih264_aie128_cand_limit_enabled;
int minih264_aie128_lazy_enabled;
int minih264_aie128_intra_score_enabled;
#if IM_SIMD_MINIH264_AIE128_ROW_RUNS
int minih264_aie128_row_runs_enabled;
#endif
int minih264_aie128_chroma_pair_enabled;

#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
unsigned long minih264_aie128_r49_vertical;
unsigned long minih264_aie128_qpel_seed_calls[16];
unsigned long minih264_aie128_qpel_interp_calls[16];
unsigned long minih264_aie128_r48_pair[4];
unsigned long minih264_aie128_r45_chroma[5];
unsigned long minih264_aie128_r45_search[2];
unsigned long minih264_aie128_r45_span[3];
unsigned long minih264_aie128_r46_runs[6];
unsigned long minih264_aie128_r44_counts[8];
unsigned long minih264_aie128_half_calls, minih264_aie128_zero_hits;
unsigned long minih264_aie128_qpel_calls[16], minih264_aie128_chroma_calls[64];
unsigned long minih264_aie128_zmask_counts[16], minih264_aie128_skip_counts[5];
unsigned long minih264_aie128_deblock_counts[6];
unsigned long minih264_aie128_reuse_counts[4];
unsigned long minih264_aie128_preflight_counts[12];
unsigned long minih264_aie128_axis_counts[4];
unsigned long minih264_aie128_flat_counts[4];
unsigned long minih264_aie128_bound_counts[3];
unsigned long minih264_aie128_frame_counts[6];
unsigned long minih264_aie128_triplet_counts[3];
unsigned long minih264_aie128_shift_counts[4];
unsigned long minih264_aie128_plane_counts[4];
unsigned long minih264_aie128_limit_counts[4];
unsigned long minih264_aie128_lazy_counts[3];
unsigned long minih264_aie128_r41_counts[7];
unsigned long minih264_aie128_r43_counts[6];
#endif

#ifndef IM_SIMD_MINIH264_AIE128_HPEL_REUSE
#define IM_SIMD_MINIH264_AIE128_HPEL_REUSE 1
#endif

extern uint32_t arch_enable_ingenic_aie_vector(void);

/* Unmasked GSHUFVB and GSHUFWB_2 overwrite EVERY destination byte,
 * including zero-fill lanes. Their old destination is semantically dead.
 * Seeding it with the input permits in-place allocation; seeding with zero
 * made GCC emit an extra ORIB/move before nearly every hot shuffle. */
static inline __attribute__((always_inline)) aie_vuint8_t shuffle_bytes(
    aie_vuint8_t index, aie_vuint8_t value)
{
#if IM_SIMD_MINIH264_AIE128_SHUFFLE_DEST
    return _aie128_gshufvb(value,index,value);
#else
    return _aie128_gshufvb((aie_vuint8_t){0},index,value);
#endif
}

static inline __attribute__((always_inline)) aie_vuint8_t shuffle_word_bytes(
    aie_vuint32_t index, aie_vuint8_t value, int imm)
{
#if IM_SIMD_MINIH264_AIE128_SHUFFLE_DEST
    return _aie128_gshufwb_2(value,index,value,imm);
#else
    return _aie128_gshufwb_2((aie_vuint8_t){0},index,value,imm);
#endif
}

static inline int clip_u8(int value)
{
    if (value > 255)
        return 255;
    if (value < 0)
        return 0;
    return value;
}

/* V1 SRARI shifts first, then adds the last discarded bit. On these
 * bounded FIR/reconstruction inputs this is exactly (x+2^(n-1))>>n,
 * without a separate vector add or a live rounding-constant register.
 * No SUM register, reduction, or saturating approximation is involved. */
static inline __attribute__((always_inline)) aie_vint16_t rounded_half(
    aie_vint16_t value, int bits)
{
#if IM_SIMD_MINIH264_AIE128_ROUND_SHIFT
    return _aie128_srarih(value,bits);
#else
    aie_vint16_t round=(aie_vint16_t)_aie128_mfcpuw(
        (1u<<(bits-1)) | (1u<<(bits+15)));
    aie_vint16_t rounded=_aie128_addh(value,round);
    return _aie128_sraih(rounded,bits);
#endif
}

static inline __attribute__((always_inline)) aie_vint32_t rounded_word(
    aie_vint32_t value, int bits)
{
#if IM_SIMD_MINIH264_AIE128_ROUND_SHIFT
    return _aie128_srariw(value,bits);
#else
    aie_vint32_t round=_aie128_mfcpuw(1u<<(bits-1));
    aie_vint32_t rounded=_aie128_addw(value,round);
    return _aie128_sraiw(rounded,bits);
#endif
}

static inline aie_vint16_t abs_diff_u8(const uint8_t *a, const uint8_t *b,
                                       int high)
{
    aie_vuint8_t va = _aie128_lavb((void *)a, 0);
    aie_vuint8_t vb = _aie128_lavb((void *)b, 0);
    aie_vint16_t ea = high ? (aie_vint16_t)_aie128_extubh(va)
                           : (aie_vint16_t)_aie128_extubl(va);
    aie_vint16_t eb = high ? (aie_vint16_t)_aie128_extubh(vb)
                           : (aie_vint16_t)_aie128_extubl(vb);
    aie_vint16_t diff=_aie128_subh(ea,eb);
    return _aie128_absh(diff);
}

static inline aie_vuint8_t abs_diff_bytes(const uint8_t *a, const uint8_t *b)
{
    aie_vuint8_t va = _aie128_lavb((void *)a, 0);
    aie_vuint8_t vb = _aie128_lavb((void *)b, 0);
    /* Unsigned max-min gives all sixteen absolute differences without
     * widening both operands or loading them again for the high half. */
    aie_vuint8_t hi=_aie128_maxub(va,vb);
    aie_vuint8_t lo=_aie128_minub(va,vb);
    return (aie_vuint8_t)_aie128_subb((aie_vint8_t)hi,(aie_vint8_t)lo);
}

static inline __attribute__((always_inline)) aie_vuint8_t load_u8x8_pair(
    const uint8_t *a,const uint8_t *b)
{
    aie_vuint64_t pair=_aie128_lad((aie_vuint64_t){0},0,
        (unsigned long long *)a,0);
    pair=_aie128_lad(pair,1,(unsigned long long *)b,0);
    return (aie_vuint8_t)pair;
}

static inline uint32_t sum_u16x8(aie_vint16_t value)
{
    uint32_t pair[4] __attribute__((aligned(IM_SIMD_MINIH264_AIE_ALIGN)));
    uint32_t total;
    /* All callers reduce at most a 16x16 SAD: each lane <= 2*16*255.
     * Four low halfwords sum to <=32640, so word additions cannot carry
     * into the high halfwords. Ordinary C additions, no SIMD SUM opcode. */
    _aie128_savw((aie_vuint32_t)value, pair, 0);
    total = pair[0] + pair[1] + pair[2] + pair[3];
    return (total & 65535u) + (total >> 16);
}

#if IM_SIMD_MINIH264_AIE128_ROW_RUNS
void minih264_aie128_row_runs_build(minih264_aie128_row_runs *map,
    const uint8_t *reference,int stride,int width,int height)
{
    /* Reference expansion owns a 16-pixel halo on every side. Rebuild
     * AFTER reference selection and BEFORE any slice can modify dec. */
    const uint8_t *origin=reference-16*stride-16;
    int columns=(width+32)/16,rows=height+32;
    uint8_t *previous=map->runs;
    map->origin=origin;
    map->stride=stride;map->columns=columns;map->height=rows;
    memset(previous,0,columns);
    const uint8_t *row=origin+stride;
    for (int y=1;y<rows;y++,row+=stride,previous+=columns) {
        uint8_t *out=previous+columns;
        for (int x=0;x<columns;x++) {
            uint32_t words[4] __attribute__((aligned(16)));
            aie_vuint8_t current=_aie128_lavb((void *)(row+16*x),0);
            aie_vuint8_t previous=_aie128_lavb(
                (void *)(row+16*x-stride),0);
            aie_vuint8_t changed=_aie128_xorb(current,previous);
            _aie128_savw((aie_vuint32_t)changed,words,0);
            int same=!(words[0]|words[1]|words[2]|words[3]);
            unsigned prev=previous[x];
            out[x]=same ? (prev<255 ? prev+1:255):0;
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
            minih264_aie128_r46_runs[0]++;
            minih264_aie128_r46_runs[1]+=same;
#endif
        }
    }
}

/* Resolve once per block. No division, scan, or mutable shared state in
 * the FIR loop. An absent/out-of-range map makes every proof fail. */
static void row_runs_query(const minih264_aie128_row_runs *map,
    const uint8_t *src,int stride,int width,int height,uint8_t *runs)
{
    if (!minih264_aie128_row_runs_enabled || !map || !map->runs ||
        !map->origin || map->stride!=stride || stride<=0)
        goto absent;
    uintptr_t addr=(uintptr_t)src,base=(uintptr_t)map->origin;
    if (addr<base) goto absent;
    uintptr_t delta=addr-base;
    if (delta>=(uintptr_t)map->height*(unsigned)stride) goto absent;
    unsigned y=delta/(unsigned)stride,x=delta%(unsigned)stride;
    if (y+(unsigned)height>(unsigned)map->height ||
        x+(unsigned)width>(unsigned)map->columns*16) goto absent;
    unsigned first=x/16,last=(x+width-1)/16;
    const uint8_t *p=map->runs+y*map->columns+first;
    unsigned span=last-first;
    if (span<=2) {
        for (int n=0;n<height;n++,p+=map->columns) {
            unsigned a=p[0],b=p[span>>1],c=p[span];
            unsigned count=a<b ? a:b;
            runs[n]=count<c ? count:c;
        }
        return;
    }
    for (int n=0;n<height;n++,p+=map->columns) {
        unsigned count=255;
        for (unsigned k=0;k<=span;k++) if (p[k]<count) count=p[k];
        runs[n]=count;
    }
    return;
absent:
    memset(runs,0,height);
}
#define MINIH264_ROW_RUNS_QUERY(map,src,stride,width,height,runs) \
    row_runs_query((map),(src),(stride),(width),(height),(runs))
#else
#define MINIH264_ROW_RUNS_QUERY(map,src,stride,width,height,runs) \
    ((void)(map),(void)(src),(void)(stride),(void)(width),(void)(height), \
     (void)(runs))
#endif

int minih264_aie128_sad4_words(uint32_t r0,uint32_t r1,uint32_t r2,uint32_t r3,
    uint32_t x0,uint32_t x1,uint32_t x2,uint32_t x3)
{
    uint32_t r[4] __attribute__((aligned(16)))={r0,r1,r2,r3};
    uint32_t x[4] __attribute__((aligned(16)))={x0,x1,x2,x3};
    aie_vuint8_t diff=abs_diff_bytes((const uint8_t *)r,(const uint8_t *)x);
    aie_vuint16_t sum=_aie128_waddubl((aie_vuint16_t){0},diff);
    return (int)sum_u16x8((aie_vint16_t)_aie128_waddubh(sum,diff));
}

static inline __attribute__((always_inline)) int intra16_sad_fixed(
    const uint8_t *input, aie_vuint8_t predictor, int limit)
{
    aie_vuint16_t sum={0};
    for (int group=0;group<4;group++) {
        for (int row=0;row<4;row++) {
            aie_vuint8_t target=_aie128_lavb((void *)input,0);
            aie_vuint8_t maximum=_aie128_maxub(target,predictor);
            aie_vuint8_t minimum=_aie128_minub(target,predictor);
            aie_vuint8_t diff=(aie_vuint8_t)_aie128_subb(
                (aie_vint8_t)maximum,(aie_vint8_t)minimum);
            sum=_aie128_waddubl(sum,diff);
            sum=_aie128_waddubh(sum,diff);
            input+=16;
        }
        int sad=(int)sum_u16x8((aie_vint16_t)sum);
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
        minih264_aie128_r41_counts[1]+=4;
        if (sad>=limit) minih264_aie128_r41_counts[2]++;
#endif
        if (sad>=limit || group==3) return sad;
    }
    return 0;
}

static inline __attribute__((always_inline)) int intra16_sad_left(
    const uint8_t *input,const uint8_t *edge,int limit)
{
    aie_vuint16_t sum={0};
    for (int group=0;group<4;group++) {
        for (int row=0;row<4;row++) {
            aie_vuint8_t predictor=(aie_vuint8_t)_aie128_mfcpuw(
                (int32_t)(edge[group*4+row]*0x01010101u));
            aie_vuint8_t target=_aie128_lavb((void *)input,0);
            aie_vuint8_t maximum=_aie128_maxub(target,predictor);
            aie_vuint8_t minimum=_aie128_minub(target,predictor);
            aie_vuint8_t diff=(aie_vuint8_t)_aie128_subb(
                (aie_vint8_t)maximum,(aie_vint8_t)minimum);
            sum=_aie128_waddubl(sum,diff);
            sum=_aie128_waddubh(sum,diff);
            input+=16;
        }
        int sad=(int)sum_u16x8((aie_vint16_t)sum);
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
        minih264_aie128_r41_counts[1]+=4;
        if (sad>=limit) minih264_aie128_r41_counts[2]++;
#endif
        if (sad>=limit || group==3) return sad;
    }
    return 0;
}

int minih264_aie128_intra16_sad_limit(const uint8_t *input,
    const uint8_t *edge, int horizontal, int dc, int limit)
{
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_r41_counts[0]++;
#endif
    if (limit<=0) return 0;
    if (horizontal)
        return intra16_sad_left(input,edge,limit);
    aie_vuint8_t predictor;
    if (dc>=0)
        predictor=(aie_vuint8_t)_aie128_mfcpuw((int32_t)(dc*0x01010101u));
    else
        predictor=_aie128_lavb((void *)edge,0);
    return intra16_sad_fixed(input,predictor,limit);
}

int minih264_aie128_intra4_batch(const uint8_t *input, uint8_t *predictor,
    const uint32_t candidates[9][4], const uint8_t modes[9],
    int count, int predicted_mode, int penalty)
{
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_r41_counts[3]++;
    minih264_aie128_r41_counts[4]+=count;
#endif
    if (!IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_intra_score_enabled)) {
        int best=0,best_sad=0x7fffffff;
        for (int n=0;n<count;n++) {
            const uint8_t *p=(const uint8_t *)candidates[n];
            int sad=modes[n]!=predicted_mode ? penalty:0;
            for (int row=0;row<4;row++) for (int x=0;x<4;x++) {
                int d=input[row*16+x]-p[row*4+x];
                sad+=d<0 ? -d:d;
            }
            if (sad<best_sad) {best=n;best_sad=sad;}
        }
        for (int row=0;row<4;row++)
            *(uint32_t *)(predictor+row*16)=candidates[best][row];
        return modes[best]+(best_sad<<4);
    }
    /* Exactly four input bytes per row: no speculative 16-byte read past
     * the bottom/right corner of an intra4 input block. */
    aie_vuint32_t words=_aie128_law((aie_vuint32_t){0},0,(unsigned int *)input,0);
    words=_aie128_law(words,1,(unsigned int *)(input+16),0);
    words=_aie128_law(words,2,(unsigned int *)(input+32),0);
    words=_aie128_law(words,3,(unsigned int *)(input+48),0);
    int best=0,best_sad=0x7fffffff;
    for (int n=0;n<count;n++) {
        aie_vuint8_t p=_aie128_lavb((void *)candidates[n],0);
        aie_vuint8_t maximum=_aie128_maxub((aie_vuint8_t)words,p);
        aie_vuint8_t minimum=_aie128_minub((aie_vuint8_t)words,p);
        aie_vuint8_t diff=(aie_vuint8_t)_aie128_subb(
            (aie_vint8_t)maximum,(aie_vint8_t)minimum);
        aie_vuint16_t sum=_aie128_waddubl((aie_vuint16_t){0},diff);
        int sad=(int)sum_u16x8((aie_vint16_t)_aie128_waddubh(sum,diff));
        if (modes[n]!=predicted_mode) sad+=penalty;
        if (sad<best_sad) { best=n;best_sad=sad; }
    }
    for (int row=0;row<4;row++)
        *(uint32_t *)(predictor+row*16)=candidates[best][row];
    return modes[best]+(best_sad<<4);
}

unsigned minih264_aie128_mv_flags4(const uint32_t mvs[4], uint32_t current)
{
    aie_vuint32_t raw=_aie128_lavw((void *)mvs,0);
    const aie_vuint32_t low16={65535,65535,65535,65535};
    const aie_vuint32_t sign16={32768,32768,32768,32768};
    aie_vuint32_t x_low=_aie128_andw(raw,low16);
    aie_vuint32_t y_shifted=_aie128_srliw(raw,16);
    aie_vuint32_t x_sign=_aie128_xorw(x_low,sign16);
    aie_vuint32_t y_sign=_aie128_xorw(y_shifted,sign16);
    aie_vint32_t x=_aie128_subw(
        (aie_vint32_t)x_sign,(aie_vint32_t)sign16);
    aie_vint32_t y=_aie128_subw(
        (aie_vint32_t)y_sign,(aie_vint32_t)sign16);
    aie_vint32_t cx=_aie128_mfcpuw((int16_t)current);
    aie_vint32_t cy=_aie128_mfcpuw((int16_t)(current>>16));
    const aie_vint32_t three={3,3,3,3};
    aie_vint32_t x_diff=_aie128_subw(x,cx);
    aie_vint32_t y_diff=_aie128_subw(y,cy);
    aie_vint32_t x_abs=_aie128_absw(x_diff);
    aie_vint32_t y_abs=_aie128_absw(y_diff);
    aie_vint32_t x_score=_aie128_subw(three,x_abs);
    aie_vint32_t y_score=_aie128_subw(three,y_abs);
    aie_vuint32_t fx=(aie_vuint32_t)_aie128_sraiw(x_score,31);
    aie_vuint32_t fy=(aie_vuint32_t)_aie128_sraiw(y_score,31);
    aie_vint32_t flags=(aie_vint32_t)_aie128_orw(fx,fy);
    const aie_vuint8_t bytes={0,4,8,12,128,128,128,128,
                              128,128,128,128,128,128,128,128};
    uint32_t out;
    _aie128_saw((aie_vuint32_t)shuffle_bytes(bytes,(aie_vuint8_t)flags),
        0,(unsigned int *)&out,0);
    return out & 0x01010101u;
}

/* Strength bytes are 0..4 and the selected QP row is a 16-byte LUT.
 * GSHUFVB performs all sixteen independent table lookups at once. */
void minih264_aie128_deblock_tc0(const uint8_t *lut,
    const uint8_t *left_lut, const uint8_t *top_lut,
    const uint8_t *strength, uint8_t *tc0)
{
    aie_vuint8_t table=_aie128_lavb((void *)lut,0);
    aie_vuint8_t vertical=_aie128_lavb((void *)strength,0);
    aie_vuint8_t horizontal=_aie128_lavb((void *)(strength+16),0);
    _aie128_savb(shuffle_bytes(vertical,table),tc0,0);
    _aie128_savb(shuffle_bytes(horizontal,table),tc0+16,0);
    if (left_lut) {
        aie_vuint8_t value=shuffle_bytes(vertical,
            _aie128_lavb((void *)left_lut,0));
        _aie128_saw((aie_vuint32_t)value,0,(unsigned int *)tc0,0);
    }
    if (top_lut) {
        aie_vuint8_t value=shuffle_bytes(horizontal,
            _aie128_lavb((void *)top_lut,0));
        _aie128_saw((aie_vuint32_t)value,0,(unsigned int *)(tc0+16),0);
    }
}

#ifndef IM_SIMD_MINIH264_AIE128_DEBLOCK_NOOP
#define IM_SIMD_MINIH264_AIE128_DEBLOCK_NOOP 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_DEBLOCK_SPECIALIZE
#define IM_SIMD_MINIH264_AIE128_DEBLOCK_SPECIALIZE 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_RECON_HALF
#define IM_SIMD_MINIH264_AIE128_RECON_HALF 1
#endif

/* Test all lanes without SUM or a predicate-register dependency. A weak
 * edge with three zero updates need not be packed/transposed/stored again. */
static inline int deblock_updates(aie_vint16_t a, aie_vint16_t b,
    aie_vint16_t c, unsigned category)
{
    uint32_t lane[4] __attribute__((aligned(16)));
    aie_vuint32_t ab=_aie128_orw((aie_vuint32_t)a,(aie_vuint32_t)b);
    aie_vuint32_t any=_aie128_orw(ab,(aie_vuint32_t)c);
    _aie128_savw(any,lane,0);
    int changed=(lane[0]|lane[1]|lane[2]|lane[3])!=0;
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_deblock_counts[category*2]++;
    minih264_aie128_deblock_counts[category*2+1]+=!changed;
#else
    (void)category;
#endif
    return !IM_SIMD_MINIH264_AIE128_DEBLOCK_NOOP || changed;
}

static inline aie_vint16_t load_u8_lo(const uint8_t *src)
{
    aie_vuint8_t bytes=_aie128_lavb((void *)src,0);
    return (aie_vint16_t)_aie128_extubl(bytes);
}

/* No predicate-register or SUM dependency. Inspect actual vector bits;
 * callers either prove a flat edge or prove that every lane is inactive. */
static inline __attribute__((always_inline)) int preflight_zero(aie_vuint32_t value,
    unsigned category)
{
    uint32_t lane[4] __attribute__((aligned(16)));
    _aie128_savw(value,lane,0);
    int zero=!(lane[0]|lane[1]|lane[2]|lane[3]);
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_preflight_counts[category*2]++;
    minih264_aie128_preflight_counts[category*2+1]+=zero;
#else
    (void)category;
#endif
    return zero;
}

static inline aie_vint16_t load_s16x8(const int16_t *src)
{
    return (aie_vint16_t)_aie128_lavh((void *)src, 0);
}

static inline aie_vint16_t load_exact_u8x8(const uint8_t *src)
{
    /* The selected doubleword load is validated by the vertical deblock
     * selftest. Avoid eight scalar byte copies through an aligned local. */
    aie_vuint64_t bytes=_aie128_lad((aie_vuint64_t){0},0,
        (unsigned long long *)src,0);
    return (aie_vint16_t)_aie128_extubl((aie_vuint8_t)bytes);
}

/* WSUBUBL subtracts zero-extended bytes from halfword lanes; its modulo
 * 16-bit result reinterpreted as signed is exactly [-255,255]. Keep the
 * original eight-byte load footprint, including cropped chroma blocks. */
static inline aie_vint16_t residual_u8x8(const uint8_t *inp, const uint8_t *pred)
{
#if IM_SIMD_MINIH264_AIE128_RESIDUAL_WSUB
    aie_vuint64_t bytes=_aie128_lad((aie_vuint64_t){0},0,
        (unsigned long long *)pred,0);
    aie_vuint8_t p=(aie_vuint8_t)bytes;
    aie_vint16_t input=load_exact_u8x8(inp);
    return (aie_vint16_t)_aie128_wsububl((aie_vuint16_t)input,p);
#else
    aie_vint16_t input=load_exact_u8x8(inp);
    aie_vint16_t predictor=load_exact_u8x8(pred);
    return _aie128_subh(input,predictor);
#endif
}

static inline aie_vint16_t filter6_half(aie_vint16_t a, aie_vint16_t b,
                                       aie_vint16_t c, aie_vint16_t d,
                                       aie_vint16_t e, aie_vint16_t f)
{
    const aie_vint16_t five = (aie_vint16_t){5,5,5,5,5,5,5,5};
    const aie_vint16_t twenty = (aie_vint16_t){20,20,20,20,20,20,20,20};
    /* [1,-5,20,20,-5,1], without changing rounding or clipping.
     * For u8 input all halfword intermediates lie in [-2550,10710]. */
    aie_vint16_t outer=_aie128_addh(a,f);
    aie_vint16_t inner=_aie128_addh(b,e);
    aie_vint16_t center=_aie128_addh(c,d);
    aie_vint16_t inner_scaled=_aie128_mulh(inner,five);
    aie_vint16_t center_scaled=_aie128_mulh(center,twenty);
    aie_vint16_t outer_minus_inner=_aie128_subh(outer,inner_scaled);
    return _aie128_addh(outer_minus_inner,center_scaled);
}

static inline aie_vint16_t filter6_u8x8(const uint8_t *src, int step)
{
    return filter6_half(load_u8_lo(src), load_u8_lo(src + step),
                        load_u8_lo(src + 2 * step), load_u8_lo(src + 3 * step),
                        load_u8_lo(src + 4 * step), load_u8_lo(src + 5 * step));
}

/* Six byte loads supply both halves of a sixteen-pixel horizontal filter.
 * Accumulate symmetric pairs immediately to bound vector register pressure. */
static inline __attribute__((always_inline)) void filter6_u8x16_raw(const uint8_t *src,
    aie_vint16_t *lo, aie_vint16_t *hi, aie_vuint8_t *center, int x_offset)
{
    const aie_vint16_t five = (aie_vint16_t){5,5,5,5,5,5,5,5};
    const aie_vint16_t twenty = (aie_vint16_t){20,20,20,20,20,20,20,20};
    aie_vuint8_t a = _aie128_lavb((void *)src, 0);
    aie_vuint8_t b = _aie128_lavb((void *)(src + 5), 0);
#if IM_SIMD_MINIH264_AIE128_FILTER_DIRECT
    /* The same WADDUB semantics already used by SAD: widen only the
     * first byte vector, accumulate the second directly. Compile-time
     * selection avoids r28's runtime dispatch inside EVERY filter row. */
    aie_vuint16_t alow=_aie128_extubl(a);
    aie_vuint16_t ahigh=_aie128_extubh(a);
    aie_vint16_t l=(aie_vint16_t)_aie128_waddubl(alow,b);
    aie_vint16_t h=(aie_vint16_t)_aie128_waddubh(ahigh,b);
    a=_aie128_lavb((void *)(src+1),0); b=_aie128_lavb((void *)(src+4),0);
    alow=_aie128_extubl(a); ahigh=_aie128_extubh(a);
    aie_vint16_t pair_low=(aie_vint16_t)_aie128_waddubl(alow,b);
    aie_vint16_t pair_high=(aie_vint16_t)_aie128_waddubh(ahigh,b);
    aie_vint16_t scaled_low=_aie128_mulh(pair_low,five);
    aie_vint16_t scaled_high=_aie128_mulh(pair_high,five);
    l=_aie128_subh(l,scaled_low);
    h=_aie128_subh(h,scaled_high);
    a=_aie128_lavb((void *)(src+2),0); b=_aie128_lavb((void *)(src+3),0);
    *center=x_offset ? b:a;
    alow=_aie128_extubl(a); ahigh=_aie128_extubh(a);
    pair_low=(aie_vint16_t)_aie128_waddubl(alow,b);
    pair_high=(aie_vint16_t)_aie128_waddubh(ahigh,b);
    scaled_low=_aie128_mulh(pair_low,twenty);
    scaled_high=_aie128_mulh(pair_high,twenty);
    *lo=_aie128_addh(l,scaled_low);
    *hi=_aie128_addh(h,scaled_high);
#else
    aie_vuint16_t alow=_aie128_extubl(a);
    aie_vuint16_t ahigh=_aie128_extubh(a);
    aie_vuint16_t blow=_aie128_extubl(b);
    aie_vuint16_t bhigh=_aie128_extubh(b);
    aie_vint16_t l = _aie128_addh((aie_vint16_t)alow,(aie_vint16_t)blow);
    aie_vint16_t h = _aie128_addh((aie_vint16_t)ahigh,(aie_vint16_t)bhigh);
    a = _aie128_lavb((void *)(src + 1), 0);
    b = _aie128_lavb((void *)(src + 4), 0);
    alow=_aie128_extubl(a); ahigh=_aie128_extubh(a);
    blow=_aie128_extubl(b); bhigh=_aie128_extubh(b);
    aie_vint16_t pair_low=_aie128_addh((aie_vint16_t)alow,(aie_vint16_t)blow);
    aie_vint16_t pair_high=_aie128_addh((aie_vint16_t)ahigh,(aie_vint16_t)bhigh);
    aie_vint16_t scaled_low=_aie128_mulh(pair_low,five);
    aie_vint16_t scaled_high=_aie128_mulh(pair_high,five);
    l = _aie128_subh(l,scaled_low);
    h = _aie128_subh(h,scaled_high);
    a = _aie128_lavb((void *)(src + 2), 0);
    b = _aie128_lavb((void *)(src + 3), 0);
    *center=x_offset ? b:a;
    alow=_aie128_extubl(a); ahigh=_aie128_extubh(a);
    blow=_aie128_extubl(b); bhigh=_aie128_extubh(b);
    pair_low=_aie128_addh((aie_vint16_t)alow,(aie_vint16_t)blow);
    pair_high=_aie128_addh((aie_vint16_t)ahigh,(aie_vint16_t)bhigh);
    scaled_low=_aie128_mulh(pair_low,twenty);
    scaled_high=_aie128_mulh(pair_high,twenty);
    *lo = _aie128_addh(l,scaled_low);
    *hi = _aie128_addh(h,scaled_high);
#endif
}

static inline void filter6_u8x16_legacy(const uint8_t *src,
    aie_vint16_t *lo, aie_vint16_t *hi)
{
    aie_vuint8_t unused;
    filter6_u8x16_raw(src,lo,hi,&unused,0);
}

static inline void filter6_u8x16(const uint8_t *src,
    aie_vint16_t *lo, aie_vint16_t *hi)
{
#if IM_SIMD_MINIH264_AIE128_FILTER_PAIRS
    if (!minih264_aie128_filter_pairs_enabled) {
        filter6_u8x16_legacy(src,lo,hi);
        return;
    }
    const aie_vint16_t five={5,5,5,5,5,5,5,5};
    const aie_vint16_t twenty={20,20,20,20,20,20,20,20};
    aie_vuint8_t a=_aie128_lavb((void *)src,0);
    aie_vuint8_t b=_aie128_lavb((void *)(src+5),0);
    /* WADDUB widens the second byte operand while adding it to the
     * halfword first operand. Each symmetric pair is in [0,510]. */
    aie_vuint16_t alow=_aie128_extubl(a);
    aie_vuint16_t ahigh=_aie128_extubh(a);
    aie_vint16_t l=(aie_vint16_t)_aie128_waddubl(alow,b);
    aie_vint16_t h=(aie_vint16_t)_aie128_waddubh(ahigh,b);
    a=_aie128_lavb((void *)(src+1),0); b=_aie128_lavb((void *)(src+4),0);
    alow=_aie128_extubl(a); ahigh=_aie128_extubh(a);
    aie_vint16_t pair_low=(aie_vint16_t)_aie128_waddubl(alow,b);
    aie_vint16_t pair_high=(aie_vint16_t)_aie128_waddubh(ahigh,b);
    aie_vint16_t scaled_low=_aie128_mulh(pair_low,five);
    aie_vint16_t scaled_high=_aie128_mulh(pair_high,five);
    l=_aie128_subh(l,scaled_low);
    h=_aie128_subh(h,scaled_high);
    a=_aie128_lavb((void *)(src+2),0); b=_aie128_lavb((void *)(src+3),0);
    alow=_aie128_extubl(a); ahigh=_aie128_extubh(a);
    pair_low=(aie_vint16_t)_aie128_waddubl(alow,b);
    pair_high=(aie_vint16_t)_aie128_waddubh(ahigh,b);
    scaled_low=_aie128_mulh(pair_low,twenty);
    scaled_high=_aie128_mulh(pair_high,twenty);
    *lo=_aie128_addh(l,scaled_low);
    *hi=_aie128_addh(h,scaled_high);
#else
    /* r28's per-row runtime dispatch expanded every live-window filter.
     * Keep the measured r27 implementation until paired arithmetic wins
     * a separate target A/B; do not retain branches in the default loop. */
    filter6_u8x16_legacy(src,lo,hi);
#endif
}

/* Adjacent FIR rows frequently repeat on UI content, even when the full
 * 21x21 axis proof fails (text boundaries and horizontal bands). Scalar
 * probes can only reject. Acceptance compares every one of the 21 source
 * bytes, including both halo ends, before reusing unrounded signed values.
 * The previous row is already a live member of the sliding FIR window. */
static inline __attribute__((always_inline)) int filter6_next_row(
    const uint8_t *row, int stride, aie_vint16_t previous_lo,
    aie_vint16_t previous_hi, aie_vint16_t *lo, aie_vint16_t *hi)
{
#if IM_SIMD_MINIH264_AIE128_FILTER_REPEAT
    const uint8_t *previous=row-stride;
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_r43_counts[0]++;
#endif
    if (row[0]==previous[0] && row[10]==previous[10] && row[20]==previous[20]) {
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
        minih264_aie128_r43_counts[1]++;
#endif
        aie_vuint8_t row0=_aie128_lavb((void *)row,0);
        aie_vuint8_t previous0=_aie128_lavb((void *)previous,0);
        aie_vuint8_t row5=_aie128_lavb((void *)(row+5),0);
        aie_vuint8_t previous5=_aie128_lavb((void *)(previous+5),0);
        aie_vuint8_t diff0=_aie128_xorb(row0,previous0);
        aie_vuint8_t diff5=_aie128_xorb(row5,previous5);
        aie_vuint8_t any=_aie128_orb(diff0,diff5);
        uint32_t bits[4] __attribute__((aligned(16)));
        _aie128_savw((aie_vuint32_t)any,bits,0);
        if (!(bits[0]|bits[1]|bits[2]|bits[3])) {
            *lo=previous_lo; *hi=previous_hi;
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
            minih264_aie128_r43_counts[2]++;
#endif
            return 1;
        }
    }
#else
    (void)stride; (void)previous_lo; (void)previous_hi;
#endif
    filter6_u8x16(row,lo,hi);
    return 0;
}

void minih264_aie128_frame_hpel_build(minih264_aie128_frame_hpel *cache,
    const uint8_t *reference, int stride, int width, int height)
{
    cache->valid=0;
    if (!cache->rows || width<=0 || height<=0 || (width&15) ||
        stride<width+32 || !minih264_aie128_widen_enabled) return;
    cache->origin=reference-16*stride-8;
    cache->stride=stride; cache->pitch=width+16; cache->height=height+32;
    for (int y=0;y<cache->height;y++) {
        const uint8_t *src=cache->origin+y*stride-2;
        int16_t *dst=cache->rows+y*cache->pitch;
        for (int x=0;x<cache->pitch;x+=16) {
            aie_vint16_t lo,hi;
            filter6_u8x16(src+x,&lo,&hi);
            _aie128_savh((aie_vuint16_t)lo,dst+x,0);
            _aie128_savh((aie_vuint16_t)hi,dst+x+8,0);
        }
    }
    cache->valid=1;
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_frame_counts[0]++;
    minih264_aie128_frame_counts[1]+=(unsigned long)cache->pitch*cache->height;
#endif
}

/* Integer address arithmetic permits a cheap miss for unrelated references.
 * Each accepted 16-pixel row and ALL requested support rows must fit. */
static inline const int16_t *frame_hpel_lookup(
    const minih264_aie128_frame_hpel *cache, const uint8_t *src,
    int stride, int rows)
{
    if (!cache->valid || cache->stride!=stride) return 0;
    uintptr_t delta=(uintptr_t)src-(uintptr_t)cache->origin;
    if (delta>=(uintptr_t)(cache->height-rows+1)*(unsigned)stride) return 0;
    unsigned x=delta%(unsigned)stride, y=delta/(unsigned)stride;
    if (x>(unsigned)(cache->pitch-16)) return 0;
    return cache->rows+y*cache->pitch+x;
}

static inline aie_vint32_t filter6_word(aie_vint32_t a, aie_vint32_t b,
                                       aie_vint32_t c, aie_vint32_t d,
                                       aie_vint32_t e, aie_vint32_t f)
{
    const aie_vint32_t five = (aie_vint32_t){5,5,5,5};
    const aie_vint32_t twenty = (aie_vint32_t){20,20,20,20};
    aie_vint32_t outer=_aie128_addw(a,f);
    aie_vint32_t inner=_aie128_addw(b,e);
    aie_vint32_t center=_aie128_addw(c,d);
    aie_vint32_t inner_scaled=_aie128_mulw(inner,five);
    aie_vint32_t center_scaled=_aie128_mulw(center,twenty);
    aie_vint32_t outer_minus_inner=_aie128_subw(outer,inner_scaled);
    return _aie128_addw(outer_minus_inner,center_scaled);
}

static inline void store_u8x8(aie_vint16_t value, uint8_t *dst)
{
    aie_vuint8_t saturated=(aie_vuint8_t)_aie128_satsuhb(value);
    aie_vuint8_t gathered = _aie128_gtb(saturated);
    aie_vuint32_t gathered_words=(aie_vuint32_t)gathered;
    aie_vuint32_t packed = _aie128_gt2w(gathered_words, 0,
                                         gathered_words, 0);
    /* SAD stores exactly the selected eight-byte half, including for
     * unaligned destinations. Never use a full 16-byte store here. */
    _aie128_sad((aie_vuint64_t)packed, 0, (unsigned long long *)dst, 0);
}

static inline aie_vint16_t mask_half(aie_vint16_t a, aie_vint16_t b)
{
    return (aie_vint16_t)_aie128_andh((aie_vuint16_t)a, (aie_vuint16_t)b);
}

static inline aie_vint16_t transpose_column(aie_vint16_t a, aie_vint16_t b,
    aie_vint16_t c, aie_vint16_t d, unsigned col);
static inline void transpose_pair_words(aie_vint16_t a, aie_vint16_t b,
    aie_vint16_t c, aie_vint16_t d, aie_vint16_t *x0,
    aie_vint16_t *x1, aie_vint16_t *x2, aie_vint16_t *x3);

/* Gather each word's low halfword, then concatenate the two even-word
 * groups. Preserve truncation, including negative and overflowing values. */
static inline aie_vint16_t pack_word_halves(aie_vuint32_t lo, aie_vuint32_t hi)
{
    if (IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_half_pack_enabled)) {
        aie_vuint32_t packed=_aie128_gt2w((aie_vuint32_t){0},0,
            (aie_vuint32_t)_aie128_gth((aie_vuint16_t)lo),0);
        return (aie_vint16_t)_aie128_gt2w(packed,1,
            (aie_vuint32_t)_aie128_gth((aie_vuint16_t)hi),0);
    }
    const aie_vuint8_t l={0,1,4,5,8,9,12,13,128,128,128,128,128,128,128,128};
    const aie_vuint8_t h={128,128,128,128,128,128,128,128,0,1,4,5,8,9,12,13};
    return (aie_vint16_t)_aie128_orb(
        shuffle_bytes(l,(aie_vuint8_t)lo),
        shuffle_bytes(h,(aie_vuint8_t)hi));
}

/* Only the low eight bytes are consumed by the exact SAD store. GTH
 * gathers word-low halfwords within each doubleword; GT2W joins them.
 * The upper half is irrelevant, so retain it instead of clearing it. */
static inline aie_vuint8_t pack_low_halves(aie_vint32_t value)
{
#if IM_SIMD_MINIH264_AIE128_GATHER_PACK
    aie_vuint32_t gathered=(aie_vuint32_t)_aie128_gth((aie_vuint16_t)value);
    return (aie_vuint8_t)_aie128_gt2w(gathered,0,gathered,0);
#else
    const aie_vuint8_t halves={0,1,4,5,8,9,12,13,128,128,128,128,128,128,128,128};
    return shuffle_bytes(halves,(aie_vuint8_t)value);
#endif
}


/* Preserve the first-pass int16 truncation before the second word-precision
 * inverse pass. Residual writeback and prediction/clipping share its vectors. */
static inline __attribute__((always_inline)) void reconstruct4x4_core(uint8_t *out, int stride,
    const uint8_t *pred, int16_t *dq, int mirror)
{
#if !IM_SIMD_MINIH264_AIE128_RECON_HALF
    const aie_vuint8_t halves = (aie_vuint8_t){0,1,4,5,8,9,12,13,128,128,128,128,128,128,128,128};
#endif
    const aie_vuint8_t bytes = (aie_vuint8_t){0,4,8,12,128,128,128,128,128,128,128,128,128,128,128,128};
    aie_vint16_t top = load_s16x8(dq), bottom = load_s16x8(dq + 8);
#if IM_SIMD_MINIH264_AIE128_RECON_HALF
    /* The scalar first pass truncates each result to int16. All additions
     * before that truncation can therefore wrap modulo 65536; the only
     * shifts operate on the original signed d1/d3, not on a wrapped sum.
     * The second pass must still widen before its final rounding shift. */
    const aie_vuint32_t swap={2,3,0,1};
    aie_vint32_t zero={0};
    aie_vint16_t d1=(aie_vint16_t)_aie128_gshufw((aie_vuint32_t)zero,
        swap,(aie_vuint32_t)top,0);
    aie_vint16_t d3=(aie_vint16_t)_aie128_gshufw((aie_vuint32_t)zero,
        swap,(aie_vuint32_t)bottom,0);
    aie_vint16_t e0=_aie128_addh(top,bottom);
    aie_vint16_t e1=_aie128_subh(top,bottom);
    aie_vint16_t d1_half=_aie128_sraih(d1,1);
    aie_vint16_t e2=_aie128_subh(d1_half,d3);
    aie_vint16_t d3_half=_aie128_sraih(d3,1);
    aie_vint16_t e3=_aie128_addh(d1,d3_half);
    aie_vint16_t t0=_aie128_addh(e0,e3);
    aie_vint16_t t1=_aie128_addh(e1,e2);
    aie_vint16_t t2=_aie128_subh(e1,e2);
    aie_vint16_t t3=_aie128_subh(e0,e3);
#else
    aie_vint32_t d0 = _aie128_extshl(top);
    aie_vint32_t d1 = _aie128_extshh(top);
    aie_vint32_t d2 = _aie128_extshl(bottom);
    aie_vint32_t d3 = _aie128_extshh(bottom);
    aie_vint32_t e0 = _aie128_addw(d0,d2);
    aie_vint32_t e1 = _aie128_subw(d0,d2);
    aie_vint32_t d1_half=_aie128_sraiw(d1,1);
    aie_vint32_t e2 = _aie128_subw(d1_half,d3);
    aie_vint32_t d3_half=_aie128_sraiw(d3,1);
    aie_vint32_t e3 = _aie128_addw(d1,d3_half);
#define NARROW(v) (aie_vint16_t)shuffle_bytes(halves,(aie_vuint8_t)(v))
    aie_vint16_t t0 = NARROW(_aie128_addw(e0,e3));
    aie_vint16_t t1 = NARROW(_aie128_addw(e1,e2));
    aie_vint16_t t2 = NARROW(_aie128_subw(e1,e2));
    aie_vint16_t t3 = NARROW(_aie128_subw(e0,e3));
#undef NARROW
#endif
    aie_vint16_t x0,x1,x2,x3;
    if (IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_word_shuffle_enabled))
        transpose_pair_words(t0,t1,t2,t3,&x0,&x1,&x2,&x3);
    else {
        x0=transpose_column(t0,t1,t2,t3,0); x1=transpose_column(t0,t1,t2,t3,2);
        x2=transpose_column(t0,t1,t2,t3,4); x3=transpose_column(t0,t1,t2,t3,6);
    }
    aie_vint32_t a = _aie128_extshl(x0);
    aie_vint32_t b = _aie128_extshl(x1);
    aie_vint32_t c = _aie128_extshl(x2);
    aie_vint32_t d = _aie128_extshl(x3);
    aie_vint32_t g0 = _aie128_addw(a,c);
    aie_vint32_t g1 = _aie128_subw(a,c);
    aie_vint32_t b_half=_aie128_sraiw(b,1);
    aie_vint32_t g2 = _aie128_subw(b_half,d);
    aie_vint32_t d_half=_aie128_sraiw(d,1);
    aie_vint32_t g3 = _aie128_addw(b,d_half);
    /* Prediction is four-byte aligned by h264e_transform_add's contract.
     * Broadcast one exact word without constructing a vector on the stack. */
#define RECON_ROW(expr,n) do { \
        aie_vint32_t value = rounded_word((expr),6); \
        aie_vuint8_t packed = pack_low_halves(value); \
        _aie128_sad((aie_vuint64_t)packed,0,(unsigned long long *)(dq+(n)*4),0); \
        aie_vuint8_t pixel = (aie_vuint8_t)_aie128_mfcpuw(*(const int32_t *)(pred+(n)*16)); \
        aie_vint16_t pbytes=(aie_vint16_t)_aie128_extubl(pixel); \
        aie_vint32_t pv = _aie128_extshl(pbytes); \
        value = _aie128_addw(value,pv); \
        packed = shuffle_bytes(bytes,(aie_vuint8_t)_aie128_satsuwb(value)); \
        _aie128_saw((aie_vuint32_t)packed,0,(unsigned int *)(out+(n)*stride),0); \
        if (mirror && (mirror==1 || (n)==3)) \
            _aie128_saw((aie_vuint32_t)packed,0,(unsigned int *)(pred+(n)*16),0); \
    } while (0)
    RECON_ROW(_aie128_addw(g0,g3),0);
    RECON_ROW(_aie128_addw(g1,g2),1);
    RECON_ROW(_aie128_subw(g1,g2),2);
    RECON_ROW(_aie128_subw(g0,g3),3);
#undef RECON_ROW
}

void minih264_aie128_reconstruct4x4(uint8_t *out, int stride,
    const uint8_t *pred, int16_t *dq)
{
    reconstruct4x4_core(out,stride,pred,dq,0);
}

void minih264_aie128_reconstruct4x4_edges(uint8_t *out, int stride,
    uint8_t *pred, int16_t *dq, int right)
{
    reconstruct4x4_core(out,stride,pred,dq,right ? 1:2);
}

/* The Hadamard/dequantizer has already produced each block's dq[0].
 * With AC absent the first inverse pass replicates that signed int16 DC,
 * and the second pass is exactly (DC+32)>>6 for all sixteen pixels.
 * The caller owns the live contract: dead dq AC need not be zero-filled
 * or transformed merely to be discarded after reconstruction. */
void minih264_aie128_chroma_dc8x8(uint8_t *out,int stride,uint8_t *pred,
    const int16_t *qv,int mirror)
{
    for (int half=0;half<2;half++) {
        int a=((int)qv[16+half*64]+32)>>6;
        int b=((int)qv[48+half*64]+32)>>6;
        aie_vuint32_t lo=(aie_vuint32_t)_aie128_mfcpuw((int32_t)((uint32_t)(uint16_t)a*0x00010001u));
        aie_vuint32_t hi=(aie_vuint32_t)_aie128_mfcpuw((int32_t)((uint32_t)(uint16_t)b*0x00010001u));
        aie_vint16_t offset=(aie_vint16_t)_aie128_gt2w(lo,1,hi,0);
        for (int y=0;y<4;y++) {
            uint8_t *p=pred+(half*4+y)*16;
            aie_vint16_t value=_aie128_addh(load_exact_u8x8(p),offset);
            aie_vuint8_t saturated=(aie_vuint8_t)_aie128_satsuhb(value);
            aie_vuint8_t packed=_aie128_gtb(saturated);
            aie_vuint32_t words=(aie_vuint32_t)packed;
            aie_vuint32_t row=_aie128_gt2w(words,0,words,0);
            _aie128_sad((aie_vuint64_t)row,0,(unsigned long long *)(out+(half*4+y)*stride),0);
            if (mirror) {
                if (half==1 && y==3)
                    _aie128_sad((aie_vuint64_t)row,0,(unsigned long long *)p,0);
                else _aie128_saw(row,1,(unsigned int *)(p+4),0);
            }
        }
    }
}

static inline aie_vint16_t clip_half(aie_vint16_t value, aie_vint16_t limit)
{
    const aie_vint16_t zero={0};
    aie_vint16_t upper=_aie128_minsh(value,limit);
    aie_vint16_t lower=_aie128_subh(zero,limit);
    return _aie128_maxsh(upper,lower);
}

/* Replicate four byte parameters as four pairs of halfwords, without
 * constructing eight individual halfwords through the scalar stack. */
static inline aie_vint16_t deblock_parameters(const uint8_t *p)
{
    uint32_t packed=(uint32_t)p[0]|((uint32_t)p[1]<<8)|
        ((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
    const aie_vuint8_t mask={0,128,0,128,1,128,1,128,2,128,2,128,3,128,3,128};
    aie_vint32_t broadcast=_aie128_mfcpuw((int32_t)packed);
    aie_vuint8_t source=(aie_vuint8_t)broadcast;
    return (aie_vint16_t)shuffle_bytes(mask,source);
}

static inline aie_vint16_t deblock_parameters2(const uint8_t *p)
{
    unsigned packed=(unsigned)p[0]|((unsigned)p[1]<<8);
    const aie_vuint8_t mask={0,128,0,128,0,128,0,128,1,128,1,128,1,128,1,128};
    aie_vint32_t broadcast=_aie128_mfcpuw((int32_t)packed);
    aie_vuint8_t source=(aie_vuint8_t)broadcast;
    return (aie_vint16_t)shuffle_bytes(mask,source);
}

/* Transpose a 4x4 byte tile, gathered from four rows stored two per vector.
 * GT2W gathers words 0/2 (or 1/3) without reading any additional pixels. */
static inline aie_vuint32_t transpose_tile4(aie_vuint8_t a,
    aie_vuint8_t b, int half)
{
    const aie_vuint8_t mask={0,4,8,12,1,5,9,13,2,6,10,14,3,7,11,15};
    aie_vuint32_t words=(aie_vuint32_t)a;
    aie_vuint32_t tile=_aie128_gt2w(words,0,words,half);
    aie_vuint32_t other=(aie_vuint32_t)b;
    tile=_aie128_gt2w(tile,1,other,half);
    aie_vuint8_t bytes=(aie_vuint8_t)tile;
    return (aie_vuint32_t)shuffle_bytes(mask,bytes);
}

/* Two tiles contain four complete columns apiece. Retained words are
 * explicit (0xc0), so the second shuffle only replaces the odd words. */
static inline aie_vuint8_t tile_columns2(aie_vuint32_t top,
    aie_vuint32_t bottom, int first, int second)
{
    aie_vuint32_t lo={first,0,second,0},hi={0xc0,first,0xc0,second};
    aie_vuint32_t upper=_aie128_gshufw(top,lo,top,0);
    return (aie_vuint8_t)_aie128_gshufw(upper,hi,bottom,0);
}

/* Eight rows packed two per vector. Transpose is its own inverse. This
 * uses the byte shuffle already validated on S10, never ILVE/ILVO. */
static inline void transpose_bytes8(aie_vuint8_t a, aie_vuint8_t b,
    aie_vuint8_t c, aie_vuint8_t d, aie_vuint8_t *v0,
    aie_vuint8_t *v1, aie_vuint8_t *v2, aie_vuint8_t *v3)
{
    if (IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_deblock_words_enabled)) {
        aie_vuint32_t tl=transpose_tile4(a,b,0),tr=transpose_tile4(a,b,1);
        aie_vuint32_t bl=transpose_tile4(c,d,0),br=transpose_tile4(c,d,1);
        *v0=tile_columns2(tl,bl,0,1); *v1=tile_columns2(tl,bl,2,3);
        *v2=tile_columns2(tr,br,0,1); *v3=tile_columns2(tr,br,2,3);
        return;
    }
    const aie_vuint8_t m0={0,8,128,128,128,128,128,128,1,9,128,128,128,128,128,128};
    const aie_vuint8_t m1={128,128,0,8,128,128,128,128,128,128,1,9,128,128,128,128};
    const aie_vuint8_t m2={128,128,128,128,0,8,128,128,128,128,128,128,1,9,128,128};
    const aie_vuint8_t m3={128,128,128,128,128,128,0,8,128,128,128,128,128,128,1,9};
#define COLUMN_PAIR(n) ({ \
    aie_vuint8_t offset={n,n,n,n,n,n,n,n,n,n,n,n,n,n,n,n}; \
    aie_vuint8_t sa=shuffle_bytes(m0+offset,a); \
    aie_vuint8_t sb=shuffle_bytes(m1+offset,b); \
    aie_vuint8_t sc=shuffle_bytes(m2+offset,c); \
    aie_vuint8_t sd=shuffle_bytes(m3+offset,d); \
    aie_vuint8_t ab=_aie128_orb(sa,sb); \
    aie_vuint8_t cd=_aie128_orb(sc,sd); \
    _aie128_orb(ab,cd); })
    *v0=COLUMN_PAIR(0); *v1=COLUMN_PAIR(2);
    *v2=COLUMN_PAIR(4); *v3=COLUMN_PAIR(6);
#undef COLUMN_PAIR
}

/* Weak luma needs columns 1..6 only. Omit both outer columns rather than
 * carrying their vectors across the filter just to preserve their bytes. */
static inline __attribute__((always_inline)) void transpose_edge6_words(
    aie_vuint8_t a,aie_vuint8_t b,aie_vuint8_t c,aie_vuint8_t d,
    aie_vuint8_t *v0,aie_vuint8_t *v1,aie_vuint8_t *v2)
{
    aie_vuint32_t tl=transpose_tile4(a,b,0),tr=transpose_tile4(a,b,1);
    aie_vuint32_t bl=transpose_tile4(c,d,0),br=transpose_tile4(c,d,1);
    aie_vuint32_t middle=_aie128_gshufw(tl,(aie_vuint32_t){3,0,0,0},tl,0);
    middle=_aie128_gshufw(middle,(aie_vuint32_t){0xc0,3,0xc0,0xc0},bl,0);
    middle=_aie128_gshufw(middle,(aie_vuint32_t){0xc0,0xc0,0,0xc0},tr,0);
    middle=_aie128_gshufw(middle,(aie_vuint32_t){0xc0,0xc0,0xc0,0},br,0);
    *v0=tile_columns2(tl,bl,1,2);*v1=(aie_vuint8_t)middle;
    *v2=tile_columns2(tr,br,1,2);
}

static inline void transpose_edge6(aie_vuint8_t a, aie_vuint8_t b,
    aie_vuint8_t c, aie_vuint8_t d, aie_vuint8_t *v0,
    aie_vuint8_t *v1, aie_vuint8_t *v2)
{
    if (IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_deblock_words_enabled)) {
        transpose_edge6_words(a,b,c,d,v0,v1,v2);
        return;
    }
    const aie_vuint8_t m0={0,8,128,128,128,128,128,128,1,9,128,128,128,128,128,128};
    const aie_vuint8_t m1={128,128,0,8,128,128,128,128,128,128,1,9,128,128,128,128};
    const aie_vuint8_t m2={128,128,128,128,0,8,128,128,128,128,128,128,1,9,128,128};
    const aie_vuint8_t m3={128,128,128,128,128,128,0,8,128,128,128,128,128,128,1,9};
#define COLUMN_PAIR(n) ({ \
    aie_vuint8_t offset={n,n,n,n,n,n,n,n,n,n,n,n,n,n,n,n}; \
    aie_vuint8_t sa=shuffle_bytes(m0+offset,a); \
    aie_vuint8_t sb=shuffle_bytes(m1+offset,b); \
    aie_vuint8_t sc=shuffle_bytes(m2+offset,c); \
    aie_vuint8_t sd=shuffle_bytes(m3+offset,d); \
    aie_vuint8_t ab=_aie128_orb(sa,sb); \
    aie_vuint8_t cd=_aie128_orb(sc,sd); \
    _aie128_orb(ab,cd); })
    *v0=COLUMN_PAIR(1); *v1=COLUMN_PAIR(3); *v2=COLUMN_PAIR(5);
#undef COLUMN_PAIR
}

static inline __attribute__((always_inline)) int deblock_weak8_active(aie_vint16_t p2, aie_vint16_t *p1,
    aie_vint16_t *p0, aie_vint16_t *q0, aie_vint16_t *q1,
    aie_vint16_t q2, aie_vint16_t tc, aie_vint16_t active,
    aie_vint16_t bv, unsigned category)
{
    aie_vint16_t p_left=_aie128_subh(p2,*p0);
    aie_vint16_t p_abs=_aie128_absh(p_left);
    aie_vint16_t p_limit=_aie128_subh(p_abs,bv);
    aie_vint16_t ap=_aie128_sraih(p_limit,15);
    aie_vint16_t q_right=_aie128_subh(q2,*q0);
    aie_vint16_t q_abs=_aie128_absh(q_right);
    aie_vint16_t q_limit=_aie128_subh(q_abs,bv);
    aie_vint16_t aq=_aie128_sraih(q_limit,15);
    aie_vint16_t avg=rounded_half(_aie128_addh(*p0,*q0),1);
    aie_vint16_t p_tap=_aie128_addh(p2,avg);
    aie_vint16_t p_half=_aie128_sraih(p_tap,1);
    aie_vint16_t dp=_aie128_subh(p_half,*p1);
    aie_vint16_t q_tap=_aie128_addh(q2,avg);
    aie_vint16_t q_half=_aie128_sraih(q_tap,1);
    aie_vint16_t dq=_aie128_subh(q_half,*q1);
    dp=mask_half(clip_half(mask_half(dp,ap),tc),active);
    dq=mask_half(clip_half(mask_half(dq,aq),tc),active);
    aie_vint16_t center=_aie128_subh(*q0,*p0);
    aie_vint16_t scaled=_aie128_sllih(center,2);
    aie_vint16_t edge=_aie128_subh(*p1,*q1);
    aie_vint16_t delta_sum=_aie128_addh(scaled,edge);
    aie_vint16_t delta=rounded_half(delta_sum,3);
    aie_vint16_t bound=_aie128_subh(tc,ap);
    bound=_aie128_subh(bound,aq);
    delta=clip_half(delta,bound);
    delta=mask_half(delta,active);
    if (!deblock_updates(dp,dq,delta,category)) return 0;
    *p1=_aie128_addh(*p1,dp); *q1=_aie128_addh(*q1,dq);
    *p0=_aie128_addh(*p0,delta); *q0=_aie128_subh(*q0,delta);
    return 1;
}

static inline __attribute__((always_inline)) int deblock_weak8(aie_vint16_t p2, aie_vint16_t *p1,
    aie_vint16_t *p0, aie_vint16_t *q0, aie_vint16_t *q1,
    aie_vint16_t q2, aie_vint16_t tc, aie_vint16_t enabled,
    aie_vint16_t av, aie_vint16_t bv, unsigned category)
{
    aie_vint16_t center=_aie128_subh(*p0,*q0);
    aie_vint16_t center_abs=_aie128_absh(center);
    aie_vint16_t center_limit=_aie128_subh(center_abs,av);
    aie_vint16_t active=mask_half(enabled,_aie128_sraih(center_limit,15));
    aie_vint16_t left=_aie128_subh(*p1,*p0);
    aie_vint16_t left_abs=_aie128_absh(left);
    aie_vint16_t left_limit=_aie128_subh(left_abs,bv);
    active=mask_half(active,_aie128_sraih(left_limit,15));
    aie_vint16_t right=_aie128_subh(*q1,*q0);
    aie_vint16_t right_abs=_aie128_absh(right);
    aie_vint16_t right_limit=_aie128_subh(right_abs,bv);
    active=mask_half(active,_aie128_sraih(right_limit,15));
    if (IM_SIMD_MINIH264_AIE128_DEBLOCK_PREFLIGHT &&
        preflight_zero((aie_vuint32_t)active,category)) return 0;
    return deblock_weak8_active(p2,p1,p0,q0,q1,q2,tc,active,bv,category);
}

static inline aie_vuint8_t pack_byte_columns(aie_vint16_t lo, aie_vint16_t hi)
{
#if IM_SIMD_MINIH264_AIE128_GATHER_PACK
    aie_vuint8_t saturated_lo=(aie_vuint8_t)_aie128_satsuhb(lo);
    aie_vuint8_t saturated_hi=(aie_vuint8_t)_aie128_satsuhb(hi);
    aie_vuint8_t gathered_lo=_aie128_gtb(saturated_lo);
    aie_vuint8_t gathered_hi=_aie128_gtb(saturated_hi);
    aie_vuint32_t l=(aie_vuint32_t)gathered_lo;
    aie_vuint32_t h=(aie_vuint32_t)gathered_hi;
    aie_vuint32_t packed=_aie128_gt2w(l,0,l,0);
    return (aie_vuint8_t)_aie128_gt2w(packed,1,h,0);
#else
    const aie_vuint8_t ml={0,2,4,6,8,10,12,14,128,128,128,128,128,128,128,128};
    const aie_vuint8_t mh={128,128,128,128,128,128,128,128,0,2,4,6,8,10,12,14};
    return _aie128_orb(
        shuffle_bytes(ml,(aie_vuint8_t)_aie128_satsuhb(lo)),
        shuffle_bytes(mh,(aie_vuint8_t)_aie128_satsuhb(hi)));
#endif
}

/* Full byte lanes are sufficient for the weak edge tests and p1/q1
 * moves. A clipped move TOWARDS an unsigned-byte mean cannot overflow,
 * even when its signed difference would not fit in a byte. Only the
 * central 4*(q0-p0)+(p1-q1) expression needs signed halfwords. */
static inline __attribute__((always_inline)) aie_vuint8_t byte_absdiff(
    aie_vuint8_t a,aie_vuint8_t b)
{
    aie_vuint8_t hi=_aie128_maxub(a,b);
    aie_vuint8_t lo=_aie128_minub(a,b);
    return (aie_vuint8_t)_aie128_subb((aie_vint8_t)hi,(aie_vint8_t)lo);
}

static inline __attribute__((always_inline)) aie_vuint8_t byte_mean(
    aie_vuint8_t a,aie_vuint8_t b,int round_up)
{
    aie_vuint8_t changed=_aie128_xorb(a,b);
    aie_vuint8_t half=_aie128_srlib(changed,1);
    if (round_up) {
        aie_vuint8_t sum=_aie128_orb(a,b);
        return (aie_vuint8_t)_aie128_subb((aie_vint8_t)sum,
            (aie_vint8_t)half);
    }
    aie_vuint8_t common=_aie128_andb(a,b);
    return (aie_vuint8_t)_aie128_addb((aie_vint8_t)common,
        (aie_vint8_t)half);
}

static inline __attribute__((always_inline)) aie_vuint8_t byte_move_towards(
    aie_vuint8_t value,aie_vuint8_t mean,aie_vuint8_t limit)
{
    aie_vuint8_t magnitude=_aie128_minub(byte_absdiff(value,mean),limit);
    aie_vuint8_t negative=_aie128_cltub(mean,value);
    aie_vuint8_t directed=_aie128_xorb(magnitude,negative);
    aie_vuint8_t delta=(aie_vuint8_t)_aie128_subb(
        (aie_vint8_t)directed,(aie_vint8_t)negative);
    return (aie_vuint8_t)_aie128_addb((aie_vint8_t)value,
        (aie_vint8_t)delta);
}

static inline __attribute__((always_inline)) aie_vint16_t byte_delta8(
    aie_vint16_t p1,aie_vint16_t p0,aie_vint16_t q0,aie_vint16_t q1,
    aie_vint16_t tc,aie_vint16_t active)
{
    aie_vint16_t center=_aie128_subh(q0,p0);
    aie_vint16_t edge=_aie128_subh(p1,q1);
    aie_vint16_t scaled=_aie128_sllih(center,2);
    aie_vint16_t sum=_aie128_addh(scaled,edge);
    aie_vint16_t delta=rounded_half(sum,3);
    return mask_half(clip_half(delta,tc),active);
}

/* Returns byte masks of the original strict tests, not a heuristic. */
static inline __attribute__((always_inline)) aie_vuint8_t byte_edge_active(
    aie_vuint8_t p1,aie_vuint8_t p0,aie_vuint8_t q0,aie_vuint8_t q1,
    aie_vuint8_t alpha,aie_vuint8_t beta,aie_vuint8_t enabled)
{
    aie_vuint8_t center_diff=byte_absdiff(p0,q0);
    aie_vuint8_t center_ok=_aie128_cltub(center_diff,alpha);
    aie_vuint8_t left_diff=byte_absdiff(p1,p0);
    aie_vuint8_t left_ok=_aie128_cltub(left_diff,beta);
    aie_vuint8_t right_diff=byte_absdiff(q1,q0);
    aie_vuint8_t right_ok=_aie128_cltub(right_diff,beta);
    aie_vuint8_t side_ok=_aie128_andb(left_ok,right_ok);
    aie_vuint8_t center_side=_aie128_andb(center_ok,side_ok);
    return _aie128_andb(enabled,center_side);
}

static inline __attribute__((always_inline)) int deblock_weak16_bytes(
    aie_vuint8_t p2,aie_vuint8_t *p1,aie_vuint8_t *p0,
    aie_vuint8_t *q0,aie_vuint8_t *q1,aie_vuint8_t q2,
    aie_vuint8_t tc,aie_vuint8_t active,aie_vuint8_t beta,
    int always_store)
{
    aie_vuint8_t p_distance=byte_absdiff(p2,*p0);
    aie_vuint8_t ap=_aie128_cltub(p_distance,beta);
    aie_vuint8_t q_distance=byte_absdiff(q2,*q0);
    aie_vuint8_t aq=_aie128_cltub(q_distance,beta);
    aie_vuint8_t avg=byte_mean(*p0,*q0,1);
    aie_vuint8_t p_mask=_aie128_andb(active,ap);
    aie_vuint8_t p_limit=_aie128_andb(tc,p_mask);
    aie_vuint8_t p_mean=byte_mean(p2,avg,0);
    aie_vuint8_t np1=byte_move_towards(*p1,p_mean,p_limit);
    aie_vuint8_t q_mask=_aie128_andb(active,aq);
    aie_vuint8_t q_limit=_aie128_andb(tc,q_mask);
    aie_vuint8_t q_mean=byte_mean(q2,avg,0);
    aie_vuint8_t nq1=byte_move_towards(*q1,q_mean,q_limit);
    /* True masks are 255, so byte subtraction adds one for each tap.
     * tc0<=25 for H.264 QP<=51, hence tc0+ap+aq fits in a byte. */
    aie_vuint8_t bound=(aie_vuint8_t)_aie128_subb(
        (aie_vint8_t)tc,(aie_vint8_t)ap);
    bound=(aie_vuint8_t)_aie128_subb((aie_vint8_t)bound,(aie_vint8_t)aq);
#define BYTE_HALF(v,high) ((aie_vint16_t)((high) ? _aie128_extubh(v):_aie128_extubl(v)))
    aie_vint16_t lp0=BYTE_HALF(*p0,0);
    aie_vint16_t lq0=BYTE_HALF(*q0,0);
    aie_vint16_t hp0=BYTE_HALF(*p0,1);
    aie_vint16_t hq0=BYTE_HALF(*q0,1);
    aie_vint16_t dl=byte_delta8(BYTE_HALF(*p1,0),lp0,lq0,BYTE_HALF(*q1,0),
        BYTE_HALF(bound,0),_aie128_extsbl((aie_vint8_t)active));
    aie_vint16_t dh=byte_delta8(BYTE_HALF(*p1,1),hp0,hq0,BYTE_HALF(*q1,1),
        BYTE_HALF(bound,1),_aie128_extsbh((aie_vint8_t)active));
#undef BYTE_HALF
    if (!always_store) {
        aie_vuint8_t p1_change=_aie128_xorb(np1,*p1);
        aie_vuint8_t q1_change=_aie128_xorb(nq1,*q1);
        aie_vuint8_t change=_aie128_orb(p1_change,q1_change);
        if (!deblock_updates(dl,dh,(aie_vint16_t)change,1)) return 0;
    }
    *p1=np1;*q1=nq1;
    aie_vint16_t p0_lo=_aie128_addh(lp0,dl);
    aie_vint16_t p0_hi=_aie128_addh(hp0,dh);
    aie_vint16_t q0_lo=_aie128_subh(lq0,dl);
    aie_vint16_t q0_hi=_aie128_subh(hq0,dh);
    *p0=pack_byte_columns(p0_lo,p0_hi);
    *q0=pack_byte_columns(q0_lo,q0_hi);
    return 1;
}

/* Full-width predictor rows have no live upper-byte tail to preserve. */
static inline __attribute__((always_inline)) void store_hpel16(
    aie_vint16_t lo, aie_vint16_t hi, uint8_t *dst)
{
    lo=rounded_half(lo,5);
    hi=rounded_half(hi,5);
#if IM_SIMD_MINIH264_AIE128_HPEL_PACK
    aie_vuint8_t packed=pack_byte_columns(lo,hi);
    _aie128_savb(packed,dst,0);
#else
    store_u8x8(lo,dst); store_u8x8(hi,dst+8);
#endif
}

/* Only the middle four bytes change on a weak vertical edge. Build four
 * complete rows per vector and store selected words, without reconstructing
 * or writing the surrounding p3/p2/q2/q3 columns. */
static inline __attribute__((always_inline)) void store_columns4(uint8_t *row, int stride,
    aie_vint16_t p1, aie_vint16_t p0, aie_vint16_t q0, aie_vint16_t q1)
{
    if (IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_deblock_words_enabled)) {
        aie_vuint8_t a=pack_byte_columns(p1,p0),b=pack_byte_columns(q0,q1);
        aie_vuint32_t lo=transpose_tile4(a,b,0),hi=transpose_tile4(a,b,1);
#define STORE_TILE(v,n) do { \
        _aie128_saw(v,0,(unsigned int *)(row+((n)+0)*stride),0); \
        _aie128_saw(v,1,(unsigned int *)(row+((n)+1)*stride),0); \
        _aie128_saw(v,2,(unsigned int *)(row+((n)+2)*stride),0); \
        _aie128_saw(v,3,(unsigned int *)(row+((n)+3)*stride),0); \
    } while (0)
        STORE_TILE(lo,0); STORE_TILE(hi,4);
#undef STORE_TILE
        return;
    }
    const aie_vuint8_t m0={0,128,128,128,2,128,128,128,4,128,128,128,6,128,128,128};
    const aie_vuint8_t m1={128,0,128,128,128,2,128,128,128,4,128,128,128,6,128,128};
    const aie_vuint8_t m2={128,128,0,128,128,128,2,128,128,128,4,128,128,128,6,128};
    const aie_vuint8_t m3={128,128,128,0,128,128,128,2,128,128,128,4,128,128,128,6};
    aie_vuint8_t a=(aie_vuint8_t)_aie128_satsuhb(p1);
    aie_vuint8_t b=(aie_vuint8_t)_aie128_satsuhb(p0);
    aie_vuint8_t c=(aie_vuint8_t)_aie128_satsuhb(q0);
    aie_vuint8_t d=(aie_vuint8_t)_aie128_satsuhb(q1);
#define ROWS4(n) ({ \
    aie_vuint8_t offset={n,n,n,n,n,n,n,n,n,n,n,n,n,n,n,n}; \
    aie_vuint8_t sa=shuffle_bytes(m0+offset,a); \
    aie_vuint8_t sb=shuffle_bytes(m1+offset,b); \
    aie_vuint8_t sc=shuffle_bytes(m2+offset,c); \
    aie_vuint8_t sd=shuffle_bytes(m3+offset,d); \
    aie_vuint8_t ab=_aie128_orb(sa,sb); \
    aie_vuint8_t cd=_aie128_orb(sc,sd); \
    _aie128_orb(ab,cd); })
#define STORE_ROWS(v,n) do { \
    _aie128_saw((aie_vuint32_t)(v),0,(unsigned int *)(row+((n)+0)*stride),0); \
    _aie128_saw((aie_vuint32_t)(v),1,(unsigned int *)(row+((n)+1)*stride),0); \
    _aie128_saw((aie_vuint32_t)(v),2,(unsigned int *)(row+((n)+2)*stride),0); \
    _aie128_saw((aie_vuint32_t)(v),3,(unsigned int *)(row+((n)+3)*stride),0); \
} while (0)
    aie_vuint8_t rows=ROWS4(0); STORE_ROWS(rows,0);
    rows=ROWS4(8); STORE_ROWS(rows,4);
#undef STORE_ROWS
#undef ROWS4
}

static inline __attribute__((always_inline)) aie_vuint8_t gather_column16(
    aie_vuint32_t a,aie_vuint32_t b,aie_vuint32_t c,aie_vuint32_t d,int column)
{
    a=_aie128_gshufw(a,(aie_vuint32_t){column,column,column,column},a,0);
    a=_aie128_gshufw(a,(aie_vuint32_t){0xc0,column,0xc0,0xc0},b,0);
    a=_aie128_gshufw(a,(aie_vuint32_t){0xc0,0xc0,column,0xc0},c,0);
    return (aie_vuint8_t)_aie128_gshufw(a,
        (aie_vuint32_t){0xc0,0xc0,0xc0,column},d,0);
}

static inline __attribute__((always_inline)) void store_byte_columns16(
    uint8_t *row,int stride,aie_vuint8_t p1,aie_vuint8_t p0,
    aie_vuint8_t q0,aie_vuint8_t q1)
{
    const aie_vuint8_t transpose={0,4,8,12,1,5,9,13,2,6,10,14,3,7,11,15};
#define STORE_BYTE_TILE(n) do { \
    aie_vuint32_t v=_aie128_gshufw((aie_vuint32_t)p1, \
        (aie_vuint32_t){n,n,n,n},(aie_vuint32_t)p1,0); \
    v=_aie128_gshufw(v,(aie_vuint32_t){0xc0,n,0xc0,0xc0},(aie_vuint32_t)p0,0); \
    v=_aie128_gshufw(v,(aie_vuint32_t){0xc0,0xc0,n,0xc0},(aie_vuint32_t)q0,0); \
    v=_aie128_gshufw(v,(aie_vuint32_t){0xc0,0xc0,0xc0,n},(aie_vuint32_t)q1,0); \
    v=(aie_vuint32_t)shuffle_bytes(transpose,(aie_vuint8_t)v); \
    _aie128_saw(v,0,(unsigned int *)(row+((n)*4+0)*stride),0); \
    _aie128_saw(v,1,(unsigned int *)(row+((n)*4+1)*stride),0); \
    _aie128_saw(v,2,(unsigned int *)(row+((n)*4+2)*stride),0); \
    _aie128_saw(v,3,(unsigned int *)(row+((n)*4+3)*stride),0); \
} while (0)
    STORE_BYTE_TILE(0);STORE_BYTE_TILE(1);STORE_BYTE_TILE(2);STORE_BYTE_TILE(3);
#undef STORE_BYTE_TILE
}

/* Transpose exact 8-byte rows into 4x4 tiles, then gather each column
 * directly across all sixteen rows. Avoid an intermediate 8x6 transpose
 * and column join. Run the weak arithmetic/no-op reduction once. Sparse half-edges
 * retain their old eight-row path and do not fetch the disabled half. */
__attribute__((noinline,noclone,visibility("hidden"),optimize("no-schedule-insns")))
void minih264_aie128_deblock_luma_v16(
    uint8_t *pix,int stride,int alpha,int beta,const uint8_t *thr,
    const uint8_t *strength)
{
    aie_vuint32_t left[4],right[4];
#define LOAD_VPAIR(row,n) (aie_vuint8_t)_aie128_lad( \
    _aie128_lad((aie_vuint64_t){0},0,(unsigned long long *)((row)+(n)*stride-4),0), \
    1,(unsigned long long *)((row)+((n)+1)*stride-4),0)
#define GET_VHALF(row,n) do { \
    aie_vuint8_t a=LOAD_VPAIR(row,0),b=LOAD_VPAIR(row,2); \
    aie_vuint8_t c=LOAD_VPAIR(row,4),d=LOAD_VPAIR(row,6); \
    left[n]=transpose_tile4(a,b,0);right[n]=transpose_tile4(a,b,1); \
    left[(n)+1]=transpose_tile4(c,d,0);right[(n)+1]=transpose_tile4(c,d,1); \
} while (0)
    GET_VHALF(pix,0);GET_VHALF(pix+8*stride,2);
#undef GET_VHALF
#undef LOAD_VPAIR
    aie_vuint8_t p2=gather_column16(left[0],left[1],left[2],left[3],1);
    aie_vuint8_t p1=gather_column16(left[0],left[1],left[2],left[3],2);
    aie_vuint8_t p0=gather_column16(left[0],left[1],left[2],left[3],3);
    aie_vuint8_t q0=gather_column16(right[0],right[1],right[2],right[3],0);
    aie_vuint8_t q1=gather_column16(right[0],right[1],right[2],right[3],1);
    aie_vuint8_t q2=gather_column16(right[0],right[1],right[2],right[3],2);
    const aie_vuint8_t repeat4={0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3};
    aie_vuint8_t enabled=shuffle_bytes(repeat4,
        (aie_vuint8_t)_aie128_mfcpuw(*(const int32_t *)strength));
    aie_vuint8_t av=(aie_vuint8_t)_aie128_mfcpuw((int32_t)((unsigned)alpha*0x01010101u));
    aie_vuint8_t bv=(aie_vuint8_t)_aie128_mfcpuw((int32_t)((unsigned)beta*0x01010101u));
    aie_vuint8_t active=byte_edge_active(p1,p0,q0,q1,av,bv,
        _aie128_cltub((aie_vuint8_t){0},enabled));
    if (preflight_zero((aie_vuint32_t)active,0)) return;
    aie_vuint8_t tc=shuffle_bytes(repeat4,
        (aie_vuint8_t)_aie128_mfcpuw(*(const int32_t *)thr));
    if (!deblock_weak16_bytes(p2,&p1,&p0,&q0,&q1,q2,tc,active,bv,0)) return;
    store_byte_columns16(pix-2,stride,p1,p0,q0,q1);
}

void minih264_aie128_deblock_luma_v(uint8_t *pix, int stride,
    int alpha, int beta, const uint8_t *thr, const uint8_t *strength)
{
#if IM_SIMD_MINIH264_AIE128_DEBLOCK_BYTE_CORE
    if (IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_deblock_words_enabled) &&
        (strength[0]|strength[1]) && (strength[2]|strength[3])) {
        minih264_aie128_deblock_luma_v16(pix,stride,alpha,beta,thr,strength);
        return;
    }
#endif
    const aie_vint16_t av={alpha,alpha,alpha,alpha,alpha,alpha,alpha,alpha};
    const aie_vint16_t bv={beta,beta,beta,beta,beta,beta,beta,beta};
    for (int y=0;y<16;y+=8) {
        int group=y>>2;
        int m0=strength[group]?-1:0,m1=strength[group+1]?-1:0;
        if (!(m0|m1)) continue;
        aie_vint16_t tc=deblock_parameters2(thr+group);
        aie_vint16_t strength_param=deblock_parameters2(strength+group);
        aie_vint16_t strength_negative=_aie128_subh(
            (aie_vint16_t){0},strength_param);
        aie_vint16_t enabled=_aie128_sraih(strength_negative,15);
        uint8_t *row=pix+y*stride-4;
        aie_vuint8_t a,b,c,d;
        /* Exact eight-byte row loads; the surrounding p3/q3 are preserved. */
#define LOAD_PAIR(n) (aie_vuint8_t)_aie128_lad( \
    _aie128_lad((aie_vuint64_t){0},0,(unsigned long long *)(row+(n)*stride),0), \
    1,(unsigned long long *)(row+((n)+1)*stride),0)
        a=LOAD_PAIR(0); b=LOAD_PAIR(2); c=LOAD_PAIR(4); d=LOAD_PAIR(6);
#undef LOAD_PAIR
#if IM_SIMD_MINIH264_AIE128_DEBLOCK_VFLAT
        /* Rows are independent. Rotate bytes within each eight-column
         * half so adjacent equality never crosses the two-row boundary.
         * If all eight loaded columns match on every row, all six columns
         * read by the weak filter are identical and every update is zero. */
        {
            const aie_vuint8_t rotate={1,2,3,4,5,6,7,0,9,10,11,12,13,14,15,8};
            aie_vuint8_t rotated_a=shuffle_bytes(rotate,a);
            aie_vuint8_t rotated_b=shuffle_bytes(rotate,b);
            aie_vuint8_t rotated_c=shuffle_bytes(rotate,c);
            aie_vuint8_t rotated_d=shuffle_bytes(rotate,d);
            aie_vuint8_t diff_a=_aie128_xorb(a,rotated_a);
            aie_vuint8_t diff_b=_aie128_xorb(b,rotated_b);
            aie_vuint8_t diff_c=_aie128_xorb(c,rotated_c);
            aie_vuint8_t diff_d=_aie128_xorb(d,rotated_d);
            aie_vuint8_t diff_ab=_aie128_orb(diff_a,diff_b);
            aie_vuint8_t diff_cd=_aie128_orb(diff_c,diff_d);
            aie_vuint8_t diff=_aie128_orb(diff_ab,diff_cd);
            int flat=preflight_zero((aie_vuint32_t)diff,2);
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
            minih264_aie128_flat_counts[2]++;
            minih264_aie128_flat_counts[3]+=flat;
#endif
            if (flat) continue;
        }
#endif
        transpose_edge6(a,b,c,d,&a,&b,&c);
        aie_vint16_t p2=(aie_vint16_t)_aie128_extubl(a);
        aie_vint16_t p1=(aie_vint16_t)_aie128_extubh(a);
        aie_vint16_t p0=(aie_vint16_t)_aie128_extubl(b);
        aie_vint16_t q0=(aie_vint16_t)_aie128_extubh(b);
        aie_vint16_t q1=(aie_vint16_t)_aie128_extubl(c);
        aie_vint16_t q2=(aie_vint16_t)_aie128_extubh(c);
        if (deblock_weak8(p2,&p1,&p0,&q0,&q1,q2,tc,enabled,av,bv,0))
            store_columns4(row+2,stride,p1,p0,q0,q1);
    }
}

/* Six full row loads serve both halves. Prove a flat edge before expanding
 * any bytes or constructing parameters. This is an identity, not a texture
 * threshold: every dp, dq and delta is exactly zero for every alpha/tc. */
__attribute__((noinline,noclone,visibility("hidden"),optimize("no-schedule-insns")))
void minih264_aie128_deblock_luma_h16(uint8_t *pix, int stride, int alpha, int beta,
    const uint8_t *thr, const uint8_t *strength)
{
#if IM_SIMD_MINIH264_AIE128_DEBLOCK_BYTE_PREFLIGHT
    /* All inputs to the three strict edge tests are unsigned bytes.
     * Test sixteen columns before widening or fetching the outer taps.
     * This replaces a flatness probe plus two half-width active probes. */
    aie_vuint8_t bp1=_aie128_lavb(pix-2*stride,0);
    aie_vuint8_t bp0=_aie128_lavb(pix-stride,0);
    aie_vuint8_t bq0=_aie128_lavb(pix,0);
    aie_vuint8_t bq1=_aie128_lavb(pix+stride,0);
    aie_vuint8_t ab=(aie_vuint8_t)_aie128_mfcpuw((int32_t)((unsigned)alpha*0x01010101u));
    aie_vuint8_t bb=(aie_vuint8_t)_aie128_mfcpuw((int32_t)((unsigned)beta*0x01010101u));
#define BYTE_DIFF(a,b) ({ \
    aie_vuint8_t hi=_aie128_maxub(a,b); \
    aie_vuint8_t lo=_aie128_minub(a,b); \
    (aie_vuint8_t)_aie128_subb((aie_vint8_t)hi,(aie_vint8_t)lo); })
    aie_vuint8_t center_diff=BYTE_DIFF(bp0,bq0);
    aie_vuint8_t left_diff=BYTE_DIFF(bp1,bp0);
    aie_vuint8_t right_diff=BYTE_DIFF(bq1,bq0);
    aie_vuint8_t center_ok=_aie128_cltub(center_diff,ab);
    aie_vuint8_t left_ok=_aie128_cltub(left_diff,bb);
    aie_vuint8_t right_ok=_aie128_cltub(right_diff,bb);
    aie_vuint8_t side_ok=_aie128_andb(left_ok,right_ok);
    aie_vuint8_t active=_aie128_andb(center_ok,side_ok);
#undef BYTE_DIFF
    const aie_vuint8_t repeat4={0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3};
    aie_vuint8_t enabled=shuffle_bytes(repeat4,
        (aie_vuint8_t)_aie128_mfcpuw(*(const int32_t *)strength));
    aie_vuint8_t enabled_mask=_aie128_cltub((aie_vuint8_t){0},enabled);
    active=_aie128_andb(active,enabled_mask);
    if (preflight_zero((aie_vuint32_t)active,1)) return;
    aie_vuint8_t bp2=_aie128_lavb(pix-3*stride,0);
    aie_vuint8_t bq2=_aie128_lavb(pix+2*stride,0);
#if IM_SIMD_MINIH264_AIE128_DEBLOCK_BYTE_CORE
    aie_vuint8_t tc=shuffle_bytes(repeat4,
        (aie_vuint8_t)_aie128_mfcpuw(*(const int32_t *)thr));
    if (deblock_weak16_bytes(bp2,&bp1,&bp0,&bq0,&bq1,bq2,tc,active,bb,1)) {
        _aie128_savb(bp1,pix-2*stride,0);
        _aie128_savb(bp0,pix-stride,0);
        _aie128_savb(bq0,pix,0);
        _aie128_savb(bq1,pix+stride,0);
    }
    return;
#endif
    const aie_vint16_t bv={beta,beta,beta,beta,beta,beta,beta,beta};
#else
    aie_vuint8_t bp2=_aie128_lavb(pix-3*stride,0);
    aie_vuint8_t bp1=_aie128_lavb(pix-2*stride,0);
    aie_vuint8_t bp0=_aie128_lavb(pix-stride,0);
    aie_vuint8_t bq0=_aie128_lavb(pix,0);
    aie_vuint8_t bq1=_aie128_lavb(pix+stride,0);
    aie_vuint8_t bq2=_aie128_lavb(pix+2*stride,0);
    aie_vuint8_t diff_02=_aie128_xorb(bp0,bp2);
    aie_vuint8_t diff_01=_aie128_xorb(bp0,bp1);
    aie_vuint8_t diff_0q0=_aie128_xorb(bp0,bq0);
    aie_vuint8_t diff_0q1=_aie128_xorb(bp0,bq1);
    aie_vuint8_t diff_0q2=_aie128_xorb(bp0,bq2);
    aie_vuint8_t diff_probe=_aie128_orb(diff_02,diff_01);
    aie_vuint8_t diff=_aie128_orb(diff_probe,diff_0q0);
    diff=_aie128_orb(diff,diff_0q1);
    diff=_aie128_orb(diff,diff_0q2);
    int flat=preflight_zero((aie_vuint32_t)diff,4);
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_flat_counts[0]++;
    minih264_aie128_flat_counts[1]+=flat;
#endif
    if (flat) return;
    const aie_vint16_t av={alpha,alpha,alpha,alpha,alpha,alpha,alpha,alpha};
    const aie_vint16_t bv={beta,beta,beta,beta,beta,beta,beta,beta};
#endif
    aie_vint16_t lp1=(aie_vint16_t)_aie128_extubl(bp1);
    aie_vint16_t lp0=(aie_vint16_t)_aie128_extubl(bp0);
    aie_vint16_t lq0=(aie_vint16_t)_aie128_extubl(bq0);
    aie_vint16_t lq1=(aie_vint16_t)_aie128_extubl(bq1);
    int changed=0;
    if (strength[0]|strength[1]) {
#if IM_SIMD_MINIH264_AIE128_DEBLOCK_BYTE_PREFLIGHT
        changed=deblock_weak8_active((aie_vint16_t)_aie128_extubl(bp2),&lp1,&lp0,&lq0,&lq1,
            (aie_vint16_t)_aie128_extubl(bq2),deblock_parameters2(thr),
            _aie128_extsbl((aie_vint8_t)active),bv,1);
#else
        aie_vint16_t strength_param=deblock_parameters2(strength);
        aie_vint16_t strength_negative=_aie128_subh(
            (aie_vint16_t){0},strength_param);
        aie_vint16_t enabled=_aie128_sraih(strength_negative,15);
        changed=deblock_weak8((aie_vint16_t)_aie128_extubl(bp2),&lp1,&lp0,&lq0,&lq1,
            (aie_vint16_t)_aie128_extubl(bq2),deblock_parameters2(thr),enabled,av,bv,1);
#endif
    }
    aie_vint16_t hp1=(aie_vint16_t)_aie128_extubh(bp1);
    aie_vint16_t hp0=(aie_vint16_t)_aie128_extubh(bp0);
    aie_vint16_t hq0=(aie_vint16_t)_aie128_extubh(bq0);
    aie_vint16_t hq1=(aie_vint16_t)_aie128_extubh(bq1);
    if (strength[2]|strength[3]) {
#if IM_SIMD_MINIH264_AIE128_DEBLOCK_BYTE_PREFLIGHT
        changed|=deblock_weak8_active((aie_vint16_t)_aie128_extubh(bp2),&hp1,&hp0,&hq0,&hq1,
            (aie_vint16_t)_aie128_extubh(bq2),deblock_parameters2(thr+2),
            _aie128_extsbh((aie_vint8_t)active),bv,1);
#else
        aie_vint16_t strength_param=deblock_parameters2(strength+2);
        aie_vint16_t strength_negative=_aie128_subh(
            (aie_vint16_t){0},strength_param);
        aie_vint16_t enabled=_aie128_sraih(strength_negative,15);
        changed|=deblock_weak8((aie_vint16_t)_aie128_extubh(bp2),&hp1,&hp0,&hq0,&hq1,
            (aie_vint16_t)_aie128_extubh(bq2),deblock_parameters2(thr+2),enabled,av,bv,1);
#endif
    }
    if (!changed) return;
    _aie128_savb(pack_byte_columns(lp1,hp1),pix-2*stride,0);
    _aie128_savb(pack_byte_columns(lp0,hp0),pix-stride,0);
    _aie128_savb(pack_byte_columns(lq0,hq0),pix,0);
    _aie128_savb(pack_byte_columns(lq1,hq1),pix+stride,0);
}

/* Weak horizontal luma edge: independent columns, original halfword-safe
 * arithmetic and strict thresholds. Strength four stays in the scalar path. */
void minih264_aie128_deblock_luma_h(uint8_t *pix, int stride,
    int alpha, int beta, const uint8_t *thr, const uint8_t *strength)
{
    if (IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_deblock_flat_enabled)) {
        minih264_aie128_deblock_luma_h16(pix,stride,alpha,beta,thr,strength);
        return;
    }
    const aie_vint16_t av = (aie_vint16_t){alpha,alpha,alpha,alpha,alpha,alpha,alpha,alpha};
    const aie_vint16_t bv = (aie_vint16_t){beta,beta,beta,beta,beta,beta,beta,beta};
    int x;
    for (x = 0; x < 16; x += 8) {
        int s = x >> 2;
        int m0 = strength[s] ? -1 : 0, m1 = strength[s + 1] ? -1 : 0;
        aie_vint16_t tc=deblock_parameters2(thr+s);
        aie_vint16_t strength_param=deblock_parameters2(strength+s);
        aie_vint16_t strength_negative=_aie128_subh(
            (aie_vint16_t){0},strength_param);
        aie_vint16_t enabled=_aie128_sraih(strength_negative,15);
        aie_vint16_t p0, p1, p2, q0, q1, q2, active, ap, aq, avg, dp, dq, delta;
        if (!(m0 | m1)) continue;
        p1 = load_u8_lo(pix + x - 2*stride);
        p0 = load_u8_lo(pix + x - stride);
        q0 = load_u8_lo(pix + x);
        q1 = load_u8_lo(pix + x + stride);
        aie_vint16_t center_diff=_aie128_subh(p0,q0);
        aie_vint16_t center_abs=_aie128_absh(center_diff);
        aie_vint16_t center_limit=_aie128_subh(center_abs,av);
        active=mask_half(enabled,_aie128_sraih(center_limit,15));
        aie_vint16_t left_diff=_aie128_subh(p1,p0);
        aie_vint16_t left_abs=_aie128_absh(left_diff);
        aie_vint16_t left_limit=_aie128_subh(left_abs,bv);
        active=mask_half(active,_aie128_sraih(left_limit,15));
        aie_vint16_t right_diff=_aie128_subh(q1,q0);
        aie_vint16_t right_abs=_aie128_absh(right_diff);
        aie_vint16_t right_limit=_aie128_subh(right_abs,bv);
        active=mask_half(active,_aie128_sraih(right_limit,15));
        p2 = load_u8_lo(pix + x - 3*stride);
        q2 = load_u8_lo(pix + x + 2*stride);
        aie_vint16_t p2_diff=_aie128_subh(p2,p0);
        aie_vint16_t p2_abs=_aie128_absh(p2_diff);
        aie_vint16_t p2_limit=_aie128_subh(p2_abs,bv);
        ap=_aie128_sraih(p2_limit,15);
        aie_vint16_t q2_diff=_aie128_subh(q2,q0);
        aie_vint16_t q2_abs=_aie128_absh(q2_diff);
        aie_vint16_t q2_limit=_aie128_subh(q2_abs,bv);
        aq=_aie128_sraih(q2_limit,15);
        aie_vint16_t center_sum=_aie128_addh(p0,q0);
        avg=rounded_half(center_sum,1);
        aie_vint16_t p_tap=_aie128_addh(p2,avg);
        aie_vint16_t p_half=_aie128_sraih(p_tap,1);
        dp=_aie128_subh(p_half,p1);
        aie_vint16_t q_tap=_aie128_addh(q2,avg);
        aie_vint16_t q_half=_aie128_sraih(q_tap,1);
        dq=_aie128_subh(q_half,q1);
        dp = mask_half(clip_half(mask_half(dp, ap), tc), active);
        dq = mask_half(clip_half(mask_half(dq, aq), tc), active);
        aie_vint16_t delta_center=_aie128_subh(q0,p0);
        aie_vint16_t delta_scaled=_aie128_sllih(delta_center,2);
        aie_vint16_t delta_edge=_aie128_subh(p1,q1);
        aie_vint16_t delta_sum=_aie128_addh(delta_scaled,delta_edge);
        delta=rounded_half(delta_sum,3);
        aie_vint16_t delta_limit=_aie128_subh(tc,ap);
        delta_limit=_aie128_subh(delta_limit,aq);
        delta=mask_half(clip_half(delta,delta_limit),active);
        if (!deblock_updates(dp,dq,delta,1)) continue;
        aie_vint16_t next_p1=_aie128_addh(p1,dp);
        aie_vint16_t next_q1=_aie128_addh(q1,dq);
        aie_vint16_t next_p0=_aie128_addh(p0,delta);
        aie_vint16_t next_q0=_aie128_subh(q0,delta);
        store_u8x8(next_p1,pix+x-2*stride);
        store_u8x8(next_q1,pix+x+stride);
        store_u8x8(next_p0,pix+x-stride);
        store_u8x8(next_q0,pix+x);
    }
}

static inline aie_vint16_t deblock_active8(aie_vint16_t p1,
    aie_vint16_t p0, aie_vint16_t q0, aie_vint16_t q1,
    aie_vint16_t av, aie_vint16_t bv)
{
    aie_vint16_t center;
    aie_vint16_t center_abs;
    aie_vint16_t center_limit;
    aie_vint16_t left;
    aie_vint16_t left_abs;
    aie_vint16_t left_limit;
    aie_vint16_t right;
    aie_vint16_t right_abs;
    aie_vint16_t right_limit;
    aie_vint16_t active;
    center=_aie128_subh(p0,q0);
    center_abs=_aie128_absh(center);
    center_limit=_aie128_subh(center_abs,av);
    active=_aie128_sraih(center_limit,15);
    left=_aie128_subh(p1,p0);
    left_abs=_aie128_absh(left);
    left_limit=_aie128_subh(left_abs,bv);
    active=mask_half(active,_aie128_sraih(left_limit,15));
    right=_aie128_subh(q1,q0);
    right_abs=_aie128_absh(right);
    right_limit=_aie128_subh(right_abs,bv);
    return mask_half(active,_aie128_sraih(right_limit,15));
}

static inline aie_vint16_t select_half(aie_vint16_t old,
    aie_vint16_t value, aie_vint16_t mask)
{
    aie_vint16_t delta=_aie128_subh(value,old);
    aie_vint16_t selected=mask_half(delta,mask);
    return _aie128_addh(old,selected);
}

/* Strength-four arithmetic is bounded by 2044, so all eight lanes can use
 * halfwords. Both sides use the original p0/q0/p1/q1 values, including when
 * just one side satisfies the stronger beta test. */
static inline __attribute__((always_inline)) int deblock_strong8(aie_vint16_t p3, aie_vint16_t *p2,
    aie_vint16_t *p1, aie_vint16_t *p0, aie_vint16_t *q0,
    aie_vint16_t *q1, aie_vint16_t *q2, aie_vint16_t q3,
    aie_vint16_t av, aie_vint16_t bv, aie_vint16_t strong_limit)
{
    const aie_vint16_t two={2,2,2,2,2,2,2,2};
    aie_vint16_t active=deblock_active8(*p1,*p0,*q0,*q1,av,bv);
    if (preflight_zero((aie_vuint32_t)active,2)) return 0;
    aie_vint16_t center_diff=_aie128_subh(*p0,*q0);
    aie_vint16_t center_abs=_aie128_absh(center_diff);
    aie_vint16_t center_limit=_aie128_subh(center_abs,strong_limit);
    aie_vint16_t close=mask_half(
        active,_aie128_sraih(center_limit,15));
    aie_vint16_t p2_diff=_aie128_subh(*p2,*p0);
    aie_vint16_t p2_abs=_aie128_absh(p2_diff);
    aie_vint16_t p2_limit=_aie128_subh(p2_abs,bv);
    aie_vint16_t ap=mask_half(close,_aie128_sraih(p2_limit,15));
    aie_vint16_t q2_diff=_aie128_subh(*q2,*q0);
    aie_vint16_t q2_abs=_aie128_absh(q2_diff);
    aie_vint16_t q2_limit=_aie128_subh(q2_abs,bv);
    aie_vint16_t aq=mask_half(close,_aie128_sraih(q2_limit,15));
    aie_vint16_t pq=_aie128_addh(*p0,*q0);
    aie_vint16_t sum=_aie128_addh(pq,two);
    aie_vint16_t p21=_aie128_addh(*p2,*p1);
    aie_vint16_t tp=_aie128_addh(p21,sum);
    aie_vint16_t q21=_aie128_addh(*q2,*q1);
    aie_vint16_t tq=_aie128_addh(q21,sum);
    aie_vint16_t p1_twice=_aie128_sllih(*p1,1);
    aie_vint16_t q1_twice=_aie128_sllih(*q1,1);
    aie_vint16_t q1_two=_aie128_addh(*q1,two);
    aie_vint16_t p1_two=_aie128_addh(*p1,two);
    aie_vint16_t p1_p0=_aie128_addh(p1_twice,*p0);
    aie_vint16_t q1_q0=_aie128_addh(q1_twice,*q0);
    aie_vint16_t sp=_aie128_addh(p1_p0,q1_two);
    aie_vint16_t sq=_aie128_addh(q1_q0,p1_two);
    aie_vint16_t sp_half=_aie128_sraih(sp,2);
    aie_vint16_t tp_p1=_aie128_subh(tp,*p1);
    aie_vint16_t op_extra=_aie128_addh(tp_p1,*q0);
    aie_vint16_t op_full=_aie128_addh(sp,op_extra);
    aie_vint16_t op=select_half(sp_half,_aie128_sraih(op_full,3),ap);
    aie_vint16_t sq_half=_aie128_sraih(sq,2);
    aie_vint16_t tq_q1=_aie128_subh(tq,*q1);
    aie_vint16_t oq_extra=_aie128_addh(tq_q1,*p0);
    aie_vint16_t oq_full=_aie128_addh(sq,oq_extra);
    aie_vint16_t oq=select_half(sq_half,_aie128_sraih(oq_full,3),aq);
    aie_vint16_t p3_p2=_aie128_addh(p3,*p2);
    aie_vint16_t p3_p2_twice=_aie128_sllih(p3_p2,1);
    aie_vint16_t tp_two=_aie128_addh(tp,two);
    aie_vint16_t p2_sum=_aie128_addh(p3_p2_twice,tp_two);
    aie_vint16_t q3_q2=_aie128_addh(q3,*q2);
    aie_vint16_t q3_q2_twice=_aie128_sllih(q3_q2,1);
    aie_vint16_t tq_two=_aie128_addh(tq,two);
    aie_vint16_t q2_sum=_aie128_addh(q3_q2_twice,tq_two);
    aie_vint16_t tp_half=_aie128_sraih(tp,2);
    aie_vint16_t tq_half=_aie128_sraih(tq,2);
    aie_vint16_t p2_half3=_aie128_sraih(p2_sum,3);
    aie_vint16_t q2_half3=_aie128_sraih(q2_sum,3);
    *p2=select_half(*p2,p2_half3,ap);
    *q2=select_half(*q2,q2_half3,aq);
    *p1=select_half(*p1,tp_half,ap);
    *q1=select_half(*q1,tq_half,aq);
    *p0=select_half(*p0,op,active);
    *q0=select_half(*q0,oq,active);
    return 1;
}

void minih264_aie128_deblock_luma_s4(uint8_t *pix, int stride,
    int alpha, int beta, int vertical)
{
    const aie_vint16_t av={alpha,alpha,alpha,alpha,alpha,alpha,alpha,alpha};
    const aie_vint16_t bv={beta,beta,beta,beta,beta,beta,beta,beta};
    int limit=(alpha>>2)+2;
    const aie_vint16_t sv={limit,limit,limit,limit,limit,limit,limit,limit};
    for (int i=0;i<16;i+=8) {
        aie_vint16_t p3,p2,p1,p0,q0,q1,q2,q3;
        uint8_t *row=pix+i*(vertical?stride:1);
        if (vertical) {
            aie_vuint8_t a,b,c,d;
#define LOAD_PAIR(n) (aie_vuint8_t)_aie128_lad( \
    _aie128_lad((aie_vuint64_t){0},0,(unsigned long long *)(row+(n)*stride-4),0), \
    1,(unsigned long long *)(row+((n)+1)*stride-4),0)
            a=LOAD_PAIR(0); b=LOAD_PAIR(2); c=LOAD_PAIR(4); d=LOAD_PAIR(6);
#undef LOAD_PAIR
#if IM_SIMD_MINIH264_AIE128_DEBLOCK_VFLAT
            const aie_vuint8_t rotate={1,2,3,4,5,6,7,0,9,10,11,12,13,14,15,8};
            aie_vuint8_t rotated_a=shuffle_bytes(rotate,a);
            aie_vuint8_t rotated_b=shuffle_bytes(rotate,b);
            aie_vuint8_t rotated_c=shuffle_bytes(rotate,c);
            aie_vuint8_t rotated_d=shuffle_bytes(rotate,d);
            aie_vuint8_t diff_a=_aie128_xorb(a,rotated_a);
            aie_vuint8_t diff_b=_aie128_xorb(b,rotated_b);
            aie_vuint8_t diff_c=_aie128_xorb(c,rotated_c);
            aie_vuint8_t diff_d=_aie128_xorb(d,rotated_d);
            aie_vuint8_t diff_ab=_aie128_orb(diff_a,diff_b);
            aie_vuint8_t diff_cd=_aie128_orb(diff_c,diff_d);
            aie_vuint8_t diff=_aie128_orb(diff_ab,diff_cd);
            if (preflight_zero((aie_vuint32_t)diff,2)) continue;
#endif
            transpose_bytes8(a,b,c,d,&a,&b,&c,&d);
            p3=(aie_vint16_t)_aie128_extubl(a); p2=(aie_vint16_t)_aie128_extubh(a);
            p1=(aie_vint16_t)_aie128_extubl(b); p0=(aie_vint16_t)_aie128_extubh(b);
            q0=(aie_vint16_t)_aie128_extubl(c); q1=(aie_vint16_t)_aie128_extubh(c);
            q2=(aie_vint16_t)_aie128_extubl(d); q3=(aie_vint16_t)_aie128_extubh(d);
            if (deblock_strong8(p3,&p2,&p1,&p0,&q0,&q1,&q2,q3,av,bv,sv)) {
                a=pack_byte_columns(p3,p2); b=pack_byte_columns(p1,p0);
                c=pack_byte_columns(q0,q1); d=pack_byte_columns(q2,q3);
                transpose_bytes8(a,b,c,d,&a,&b,&c,&d);
#define STORE_PAIR(v,n) do { \
    _aie128_sad((aie_vuint64_t)(v),0,(unsigned long long *)(row+(n)*stride-4),0); \
    _aie128_sad((aie_vuint64_t)(v),1,(unsigned long long *)(row+((n)+1)*stride-4),0); \
} while (0)
                STORE_PAIR(a,0); STORE_PAIR(b,2); STORE_PAIR(c,4); STORE_PAIR(d,6);
#undef STORE_PAIR
            }
        } else {
            p3=load_exact_u8x8(row-4*stride); p2=load_exact_u8x8(row-3*stride);
            p1=load_exact_u8x8(row-2*stride); p0=load_exact_u8x8(row-stride);
            q0=load_exact_u8x8(row); q1=load_exact_u8x8(row+stride);
            q2=load_exact_u8x8(row+2*stride); q3=load_exact_u8x8(row+3*stride);
            if (deblock_strong8(p3,&p2,&p1,&p0,&q0,&q1,&q2,q3,av,bv,sv)) {
                store_u8x8(p2,row-3*stride); store_u8x8(p1,row-2*stride);
                store_u8x8(p0,row-stride); store_u8x8(q0,row);
                store_u8x8(q1,row+stride); store_u8x8(q2,row+2*stride);
            }
        }
    }
}

/* Chroma has four independent strengths, each repeated over two pixels.
 * Weak/strong edges share loads, strict tests and final stores. */
void minih264_aie128_deblock_chroma(uint8_t *pix, int stride,
    int alpha, int beta, const uint8_t *thr, const uint8_t *strength,
    int vertical)
{
    const aie_vint16_t av={alpha,alpha,alpha,alpha,alpha,alpha,alpha,alpha};
    const aie_vint16_t bv={beta,beta,beta,beta,beta,beta,beta,beta};
    const aie_vint16_t one={1,1,1,1,1,1,1,1};
    const aie_vint16_t three={3,3,3,3,3,3,3,3};
    aie_vint16_t p1,p0,q0,q1;
    if (vertical) {
        aie_vuint32_t a={0},b={0};
#define LOAD_ROW(v,n,k) (v)=_aie128_law((v),(k),(unsigned int *)(pix+(n)*stride-2),0)
        LOAD_ROW(a,0,0); LOAD_ROW(a,1,1); LOAD_ROW(a,2,2); LOAD_ROW(a,3,3);
        LOAD_ROW(b,4,0); LOAD_ROW(b,5,1); LOAD_ROW(b,6,2); LOAD_ROW(b,7,3);
#undef LOAD_ROW
        if (IM_SIMD_MINIH264_AIE128_DEBLOCK_PREFLIGHT) {
            const aie_vuint32_t mask={0xffffff,0xffffff,0xffffff,0xffffff};
            aie_vuint32_t a_shifted=_aie128_srliw(a,8);
            aie_vuint32_t b_shifted=_aie128_srliw(b,8);
            aie_vuint32_t a_diff=_aie128_xorw(a,a_shifted);
            aie_vuint32_t b_diff=_aie128_xorw(b,b_shifted);
            aie_vuint32_t diff=_aie128_orw(a_diff,b_diff);
            /* Each word is one p1,p0,q0,q1 row. Adjacent-byte equality
             * proves both strong and weak chroma formulas leave it alone. */
            if (preflight_zero(_aie128_andw(diff,mask),3)) return;
        }
        const aie_vuint8_t ml={0,128,4,128,8,128,12,128,128,128,128,128,128,128,128,128};
        const aie_vuint8_t mh={128,128,128,128,128,128,128,128,0,128,4,128,8,128,12,128};
#define COLUMN(n) (aie_vint16_t)_aie128_orb( \
    shuffle_bytes(ml+(aie_vuint8_t){n,n,n,n,n,n,n,n,n,n,n,n,n,n,n,n},(aie_vuint8_t)a), \
    shuffle_bytes(mh+(aie_vuint8_t){n,n,n,n,n,n,n,n,n,n,n,n,n,n,n,n},(aie_vuint8_t)b))
        p1=COLUMN(0);
        p0=COLUMN(1);
        q0=COLUMN(2);
        q1=COLUMN(3);
#undef COLUMN
    } else {
        p1=load_exact_u8x8(pix-2*stride);
        p0=load_exact_u8x8(pix-stride);
        q0=load_exact_u8x8(pix);
        q1=load_exact_u8x8(pix+stride);
        aie_vuint32_t p1p0_diff=_aie128_xorw(
            (aie_vuint32_t)p1,(aie_vuint32_t)p0);
        aie_vuint32_t q0p0_diff=_aie128_xorw(
            (aie_vuint32_t)q0,(aie_vuint32_t)p0);
        aie_vuint32_t q1p0_diff=_aie128_xorw(
            (aie_vuint32_t)q1,(aie_vuint32_t)p0);
        aie_vuint32_t first_diff=_aie128_orw(p1p0_diff,q0p0_diff);
        aie_vuint32_t any_diff=_aie128_orw(first_diff,q1p0_diff);
        if (IM_SIMD_MINIH264_AIE128_DEBLOCK_PREFLIGHT &&
            preflight_zero(any_diff,4)) return;
    }
    aie_vint16_t str=deblock_parameters(strength);
    aie_vint16_t str_negative=_aie128_subh((aie_vint16_t){0},str);
    aie_vint16_t enabled=_aie128_sraih(str_negative,15);
    aie_vint16_t active=mask_half(enabled,deblock_active8(p1,p0,q0,q1,av,bv));
    /* Alpha/beta are strict filters. A completely inactive vector is an
     * identity for both weak and strong formulas; prove it before building
     * either arithmetic path. This is especially common for chroma. */
    if (IM_SIMD_MINIH264_AIE128_DEBLOCK_PREFLIGHT &&
        preflight_zero((aie_vuint32_t)active,2)) return;
    unsigned packed=(unsigned)strength[0]|((unsigned)strength[1]<<8)|
        ((unsigned)strength[2]<<16)|((unsigned)strength[3]<<24);
    aie_vint16_t np,nq,wp={0},wq={0};
    /* Normal encoder edges are either all strong or all weak. Do not
     * evaluate the other formula speculatively. Mixed strengths, including
     * disabled lanes, retain the original per-lane selection. */
    if (!IM_SIMD_MINIH264_AIE128_DEBLOCK_SPECIALIZE || packed!=0x04040404u) {
        aie_vint16_t tc=_aie128_addh(deblock_parameters(thr),one);
        aie_vint16_t center=_aie128_subh(q0,p0);
        aie_vint16_t scaled=_aie128_sllih(center,2);
        aie_vint16_t edge=_aie128_subh(p1,q1);
        aie_vint16_t delta_sum=_aie128_addh(scaled,edge);
        aie_vint16_t delta=clip_half(rounded_half(delta_sum,3),tc);
        const aie_vint16_t maxbyte={255,255,255,255,255,255,255,255};
        const aie_vint16_t zero={0};
        aie_vint16_t p_upper=_aie128_addh(p0,delta);
        aie_vint16_t q_upper=_aie128_subh(q0,delta);
        aie_vint16_t p_clipped=_aie128_minsh(p_upper,maxbyte);
        aie_vint16_t q_clipped=_aie128_minsh(q_upper,maxbyte);
        wp=_aie128_maxsh(zero,p_clipped);
        wq=_aie128_maxsh(zero,q_clipped);
    }
    if (!IM_SIMD_MINIH264_AIE128_DEBLOCK_SPECIALIZE || (packed&0x04040404u)) {
        aie_vint16_t p_twice=_aie128_sllih(p1,1);
        aie_vint16_t p_sum=_aie128_addh(p_twice,p0);
        p_sum=_aie128_addh(p_sum,q1);
        np=rounded_half(p_sum,2);
        aie_vint16_t q_twice=_aie128_sllih(q1,1);
        aie_vint16_t q_sum=_aie128_addh(q_twice,q0);
        q_sum=_aie128_addh(q_sum,p1);
        nq=rounded_half(q_sum,2);
        if (!IM_SIMD_MINIH264_AIE128_DEBLOCK_SPECIALIZE || packed!=0x04040404u) {
            aie_vint16_t strength_diff=_aie128_subh(three,str);
            aie_vint16_t strong=_aie128_sraih(strength_diff,15);
            np=select_half(wp,np,strong);
            nq=select_half(wq,nq,strong);
        }
    } else { np=wp; nq=wq; }
    np=select_half(p0,np,active);
    nq=select_half(q0,nq,active);
    aie_vint16_t p0_change=_aie128_subh(np,p0);
    aie_vint16_t q0_change=_aie128_subh(nq,q0);
    if (!deblock_updates(p0_change,q0_change,(aie_vint16_t){0},2)) return;
    p0=np; q0=nq;
    if (vertical) store_columns4(pix-2,stride,p1,p0,q0,q1);
    else {
        store_u8x8(p0,pix-stride);
        store_u8x8(q0,pix);
    }
}

/* Full-width byte preflight is shared by two INDEPENDENT planes. Neither
 * plane's filtering reads or writes the other, so interleaving equal edges
 * preserves the original vertical-before-horizontal order in each plane. */
static inline __attribute__((always_inline)) aie_vuint8_t chroma_load_pair(
    const uint8_t *u,const uint8_t *v)
{
    return (aie_vuint8_t)_aie128_lad(_aie128_lad((aie_vuint64_t){0},0,
        (unsigned long long *)u,0),1,(unsigned long long *)v,0);
}

static inline __attribute__((always_inline)) void chroma_filter_pair8(
    aie_vint16_t p1,aie_vint16_t p0,aie_vint16_t q0,aie_vint16_t q1,
    aie_vint16_t tc,aie_vint16_t str,aie_vint16_t active,unsigned packed,
    aie_vint16_t *np,aie_vint16_t *nq)
{
    const aie_vint16_t one={1,1,1,1,1,1,1,1};
    const aie_vint16_t three={3,3,3,3,3,3,3,3};
    aie_vint16_t wp={0},wq={0};
    if (packed!=0x04040404u) {
        aie_vint16_t center=_aie128_subh(q0,p0);
        aie_vint16_t scaled=_aie128_sllih(center,2);
        aie_vint16_t edge=_aie128_subh(p1,q1);
        aie_vint16_t delta_sum=_aie128_addh(scaled,edge);
        aie_vint16_t limit=_aie128_addh(tc,one);
        aie_vint16_t delta=clip_half(rounded_half(delta_sum,3),limit);
        /* Saturation is delayed to byte packing, after lane selection. */
        wp=_aie128_addh(p0,delta);
        wq=_aie128_subh(q0,delta);
    }
    if (packed&0x04040404u) {
        aie_vint16_t p_twice=_aie128_sllih(p1,1);
        aie_vint16_t p_sum=_aie128_addh(p_twice,p0);
        p_sum=_aie128_addh(p_sum,q1);
        *np=rounded_half(p_sum,2);
        aie_vint16_t q_twice=_aie128_sllih(q1,1);
        aie_vint16_t q_sum=_aie128_addh(q_twice,q0);
        q_sum=_aie128_addh(q_sum,p1);
        *nq=rounded_half(q_sum,2);
        if (packed!=0x04040404u) {
            aie_vint16_t strength_diff=_aie128_subh(three,str);
            aie_vint16_t strong=_aie128_sraih(strength_diff,15);
            *np=select_half(wp,*np,strong);
            *nq=select_half(wq,*nq,strong);
        }
    } else {*np=wp;*nq=wq;}
    *np=select_half(p0,*np,active);
    *nq=select_half(q0,*nq,active);
}

__attribute__((noinline,noclone,optimize("no-schedule-insns")))
void minih264_aie128_deblock_chroma_pair(uint8_t *u,int us,uint8_t *v,int vs,
    int alpha,int beta,const uint8_t *thr,const uint8_t *strength,int vertical)
{
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_r48_pair[0]++;
#endif
    aie_vuint8_t p1,p0,q0,q1;
    if (vertical) {
        aie_vuint32_t a={0},b={0},c={0},d={0};
#define CHROMA_ROWS(dst,p,s,n) do { \
    dst=_aie128_law(dst,0,(unsigned int *)((p)+((n)+0)*(s)-2),0); \
    dst=_aie128_law(dst,1,(unsigned int *)((p)+((n)+1)*(s)-2),0); \
    dst=_aie128_law(dst,2,(unsigned int *)((p)+((n)+2)*(s)-2),0); \
    dst=_aie128_law(dst,3,(unsigned int *)((p)+((n)+3)*(s)-2),0); \
} while (0)
        CHROMA_ROWS(a,u,us,0);CHROMA_ROWS(b,u,us,4);
        CHROMA_ROWS(c,v,vs,0);CHROMA_ROWS(d,v,vs,4);
#undef CHROMA_ROWS
        const aie_vuint32_t mask={0xffffff,0xffffff,0xffffff,0xffffff};
        aie_vuint32_t a_shift=_aie128_srliw(a,8);
        aie_vuint32_t b_shift=_aie128_srliw(b,8);
        aie_vuint32_t c_shift=_aie128_srliw(c,8);
        aie_vuint32_t d_shift=_aie128_srliw(d,8);
        aie_vuint32_t a_diff=_aie128_xorw(a,a_shift);
        aie_vuint32_t b_diff=_aie128_xorw(b,b_shift);
        aie_vuint32_t c_diff=_aie128_xorw(c,c_shift);
        aie_vuint32_t d_diff=_aie128_xorw(d,d_shift);
        aie_vuint32_t ab_diff=_aie128_orw(a_diff,b_diff);
        aie_vuint32_t cd_diff=_aie128_orw(c_diff,d_diff);
        aie_vuint32_t any=_aie128_orw(ab_diff,cd_diff);
        if (preflight_zero(_aie128_andw(any,mask),3)) {
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
            minih264_aie128_r48_pair[2]++;
#endif
            return;
        }
        const aie_vuint8_t t={0,4,8,12,1,5,9,13,2,6,10,14,3,7,11,15};
        a=(aie_vuint32_t)shuffle_bytes(t,(aie_vuint8_t)a);
        b=(aie_vuint32_t)shuffle_bytes(t,(aie_vuint8_t)b);
        c=(aie_vuint32_t)shuffle_bytes(t,(aie_vuint8_t)c);
        d=(aie_vuint32_t)shuffle_bytes(t,(aie_vuint8_t)d);
        p1=gather_column16(a,b,c,d,0);
        p0=gather_column16(a,b,c,d,1);
        q0=gather_column16(a,b,c,d,2);
        q1=gather_column16(a,b,c,d,3);
    } else {
        p1=chroma_load_pair(u-2*us,v-2*vs);
        p0=chroma_load_pair(u-us,v-vs);
        q0=chroma_load_pair(u,v);
        q1=chroma_load_pair(u+us,v+vs);
        aie_vuint8_t p1_diff=_aie128_xorb(p1,p0);
        aie_vuint8_t q0_diff=_aie128_xorb(q0,p0);
        aie_vuint8_t q1_diff=_aie128_xorb(q1,p0);
        aie_vuint8_t first_diff=_aie128_orb(p1_diff,q0_diff);
        aie_vuint8_t any=_aie128_orb(first_diff,q1_diff);
        if (preflight_zero((aie_vuint32_t)any,4)) {
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
            minih264_aie128_r48_pair[1]++;
#endif
            return;
        }
    }
    const aie_vuint8_t repeat={0,0,1,1,2,2,3,3,0,0,1,1,2,2,3,3};
    unsigned packed=(unsigned)strength[0]|((unsigned)strength[1]<<8)|
        ((unsigned)strength[2]<<16)|((unsigned)strength[3]<<24);
    aie_vuint8_t str=shuffle_bytes(repeat,(aie_vuint8_t)_aie128_mfcpuw(packed));
    aie_vuint8_t av=(aie_vuint8_t)_aie128_mfcpuw((unsigned)alpha*0x01010101u);
    aie_vuint8_t bv=(aie_vuint8_t)_aie128_mfcpuw((unsigned)beta*0x01010101u);
    const aie_vuint8_t zero_bytes={0};
    aie_vuint8_t enabled=_aie128_cltub(zero_bytes,str);
    aie_vuint8_t active=byte_edge_active(p1,p0,q0,q1,av,bv,enabled);
    if (preflight_zero((aie_vuint32_t)active,2)) {
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
        minih264_aie128_r48_pair[3]++;
#endif
        return;
    }
    unsigned threshold=(unsigned)thr[0]|((unsigned)thr[1]<<8)|
        ((unsigned)thr[2]<<16)|((unsigned)thr[3]<<24);
    aie_vuint8_t tc=shuffle_bytes(
        repeat,(aie_vuint8_t)_aie128_mfcpuw(threshold));
    aie_vint16_t p1_lo=(aie_vint16_t)_aie128_extubl(p1);
    aie_vint16_t p0_lo=(aie_vint16_t)_aie128_extubl(p0);
    aie_vint16_t q0_lo=(aie_vint16_t)_aie128_extubl(q0);
    aie_vint16_t q1_lo=(aie_vint16_t)_aie128_extubl(q1);
    aie_vint16_t tc_lo=(aie_vint16_t)_aie128_extubl(tc);
    aie_vint16_t str_lo=(aie_vint16_t)_aie128_extubl(str);
    aie_vint16_t active_lo=_aie128_extsbl((aie_vint8_t)active);
    aie_vint16_t pl,ql,ph,qh;
    chroma_filter_pair8(p1_lo,p0_lo,q0_lo,q1_lo,tc_lo,str_lo,
        active_lo,packed,&pl,&ql);
    aie_vint16_t p1_hi=(aie_vint16_t)_aie128_extubh(p1);
    aie_vint16_t p0_hi=(aie_vint16_t)_aie128_extubh(p0);
    aie_vint16_t q0_hi=(aie_vint16_t)_aie128_extubh(q0);
    aie_vint16_t q1_hi=(aie_vint16_t)_aie128_extubh(q1);
    aie_vint16_t tc_hi=(aie_vint16_t)_aie128_extubh(tc);
    aie_vint16_t str_hi=(aie_vint16_t)_aie128_extubh(str);
    aie_vint16_t active_hi=_aie128_extsbh((aie_vint8_t)active);
    chroma_filter_pair8(p1_hi,p0_hi,q0_hi,q1_hi,tc_hi,str_hi,
        active_hi,packed,&ph,&qh);
    aie_vuint8_t np=pack_byte_columns(pl,ph),nq=pack_byte_columns(ql,qh);
    aie_vuint8_t p0_change=_aie128_xorb(np,p0);
    aie_vuint8_t q0_change=_aie128_xorb(nq,q0);
    aie_vuint8_t any_change=_aie128_orb(p0_change,q0_change);
    if (preflight_zero((aie_vuint32_t)any_change,5)) return;
    if (vertical) {
        const aie_vuint8_t t={0,4,8,12,1,5,9,13,2,6,10,14,3,7,11,15};
#define CHROMA_STORE(p,s,n) do { \
    aie_vuint32_t tile=_aie128_gshufw((aie_vuint32_t)p1, \
        (aie_vuint32_t){n,n,n,n},(aie_vuint32_t)p1,0); \
    tile=_aie128_gshufw(tile,(aie_vuint32_t){0xc0,n,0xc0,0xc0},(aie_vuint32_t)np,0); \
    tile=_aie128_gshufw(tile,(aie_vuint32_t){0xc0,0xc0,n,0xc0},(aie_vuint32_t)nq,0); \
    tile=_aie128_gshufw(tile,(aie_vuint32_t){0xc0,0xc0,0xc0,n},(aie_vuint32_t)q1,0); \
    tile=(aie_vuint32_t)shuffle_bytes(t,(aie_vuint8_t)tile); \
    _aie128_saw(tile,0,(unsigned int *)((p)+0*(s)-2),0); \
    _aie128_saw(tile,1,(unsigned int *)((p)+1*(s)-2),0); \
    _aie128_saw(tile,2,(unsigned int *)((p)+2*(s)-2),0); \
    _aie128_saw(tile,3,(unsigned int *)((p)+3*(s)-2),0); \
} while (0)
        CHROMA_STORE(u,us,0);
        CHROMA_STORE(u+4*us,us,1);
        CHROMA_STORE(v,vs,2);
        CHROMA_STORE(v+4*vs,vs,3);
#undef CHROMA_STORE
    } else {
        _aie128_sad((aie_vuint64_t)np,0,(unsigned long long *)(u-us),0);
        _aie128_sad((aie_vuint64_t)nq,0,(unsigned long long *)u,0);
        _aie128_sad((aie_vuint64_t)np,1,(unsigned long long *)(v-vs),0);
        _aie128_sad((aie_vuint64_t)nq,1,(unsigned long long *)v,0);
    }
}

static inline __attribute__((always_inline)) int quantize_core(
    int16_t *qv, const uint16_t *qdat, int blocks, int skip_dc,
    unsigned zmask, int prepared, int magnitude)
{
    aie_vint32_t qm0, qm1;
    aie_vint16_t dm;
    if (prepared) {
        aie_vint16_t scale = load_s16x8((const int16_t *)(qdat + 26));
        const aie_vuint32_t low16 = (aie_vuint32_t){65535,65535,65535,65535};
        aie_vint32_t scale_even=_aie128_extshl(scale);
        aie_vint32_t scale_odd=_aie128_extshh(scale);
        qm0=(aie_vint32_t)_aie128_andw(
            (aie_vuint32_t)scale_even,low16);
        qm1=(aie_vint32_t)_aie128_andw(
            (aie_vuint32_t)scale_odd,low16);
        dm = load_s16x8((const int16_t *)(qdat + 34));
    } else {
        qm0 = (aie_vint32_t){qdat[0],qdat[2],qdat[0],qdat[2]};
        qm1 = (aie_vint32_t){qdat[2],qdat[4],qdat[2],qdat[4]};
        dm = (aie_vint16_t){qdat[1],qdat[3],qdat[1],qdat[3],qdat[3],qdat[5],qdat[3],qdat[5]};
    }
    const aie_vint32_t round = (aie_vint32_t){qdat[6],qdat[6],qdat[6],qdat[6]};
    const aie_vuint32_t mask = (aie_vuint32_t){65535,65535,65535,65535};
    int nz = 0, block;
    for (block = 0; block < blocks; block++, qv += 32, zmask >>= 1) {
        aie_vint32_t any = (aie_vint32_t){0};
        int16_t *dq = qv + 16;
        uint16_t saved_q = 0, saved_dq = 0;
        int row;
        if (zmask & 1) {
            _aie128_savh((aie_vuint16_t){0}, qv, 0);
            _aie128_savh((aie_vuint16_t){0}, qv + 8, 0);
            nz <<= 1;
            continue;
        }
        if (skip_dc) {
            saved_q=(uint16_t)qv[0]; saved_dq=(uint16_t)dq[0];
        }
#pragma GCC unroll 2
        for (row = 0; row < 4; row += 2) {
            aie_vint16_t input = load_s16x8(dq + row*4);
            aie_vint32_t lo,hi;
            if (magnitude) {
                /* floor((-a*q + 65535-r)/65536) is exactly
                 * -floor((a*q+r)/65536). Unsigned widening preserves
                 * abs(-32768)==32768, and a logical shift avoids overflow
                 * at the unsigned product's signed-32 boundary. */
                aie_vuint16_t absolute=(aie_vuint16_t)_aie128_absh(input);
                aie_vint32_t low_product=(aie_vint32_t)_aie128_wumulhl(
                    (aie_vuint32_t)qm0,absolute);
                aie_vint32_t low_rounded=_aie128_addw(low_product,round);
                lo=(aie_vint32_t)_aie128_srliw(
                    (aie_vuint32_t)low_rounded,16);
                aie_vint32_t high_product=(aie_vint32_t)_aie128_wumulhh(
                    (aie_vuint32_t)qm1,absolute);
                aie_vint32_t high_rounded=_aie128_addw(high_product,round);
                hi=(aie_vint32_t)_aie128_srliw(
                    (aie_vuint32_t)high_rounded,16);
            } else {
            lo = _aie128_extshl(input);
            hi = _aie128_extshh(input);
            aie_vuint32_t lo_sign=(aie_vuint32_t)_aie128_sraiw(lo,31);
            aie_vuint32_t hi_sign=(aie_vuint32_t)_aie128_sraiw(hi,31);
            aie_vuint32_t lo_mask=_aie128_andw(lo_sign,mask);
            aie_vuint32_t hi_mask=_aie128_andw(hi_sign,mask);
            aie_vint32_t rl=(aie_vint32_t)_aie128_xorw(
                (aie_vuint32_t)round,lo_mask);
            aie_vint32_t rh=(aie_vint32_t)_aie128_xorw(
                (aie_vuint32_t)round,hi_mask);
            aie_vint32_t lo_product=_aie128_mulw(lo,qm0);
            aie_vint32_t hi_product=_aie128_mulw(hi,qm1);
            aie_vint32_t lo_rounded=_aie128_addw(lo_product,rl);
            aie_vint32_t hi_rounded=_aie128_addw(hi_product,rh);
            lo=_aie128_sraiw(lo_rounded,16);
            hi=_aie128_sraiw(hi_rounded,16);
            }
            aie_vint16_t packed = pack_word_halves((aie_vuint32_t)lo,(aie_vuint32_t)hi);
            if (magnitude) {
                aie_vint16_t sign=_aie128_sraih(input,15);
                aie_vuint32_t sign_bits=(aie_vuint32_t)sign;
                aie_vuint32_t signed_packed=_aie128_xorw(
                    (aie_vuint32_t)packed,sign_bits);
                packed=_aie128_subh(
                    (aie_vint16_t)signed_packed,sign);
            }
            /* Dequantization deliberately keeps the low sixteen bits. A
             * halfword product is therefore exactly the original word
             * product followed by int16_t conversion, including wraparound. */
            _aie128_savh((aie_vuint16_t)packed, qv + row*4, 0);
            aie_vint16_t dequantized=_aie128_mulh(packed,dm);
            _aie128_savh((aie_vuint16_t)dequantized,dq+row*4,0);
            if (skip_dc && row == 0)
                packed = mask_half(packed, (aie_vint16_t){0,-1,-1,-1,-1,-1,-1,-1});
            any = (aie_vint32_t)_aie128_orw((aie_vuint32_t)any,
                (aie_vuint32_t)packed);
        }
        if (skip_dc) {
            qv[0]=(int16_t)saved_q; dq[0]=(int16_t)saved_dq;
        }
        {
            uint32_t lane[4] __attribute__((aligned(IM_SIMD_MINIH264_AIE_ALIGN)));
            _aie128_savw((aie_vuint32_t)any, lane, 0);
            nz = (nz << 1) | !!(lane[0] | lane[1] | lane[2] | lane[3]);
        }
    }
    return nz;
}

int minih264_aie128_quantize(int16_t *qv, const uint16_t *qdat,
    int blocks, int skip_dc, unsigned zmask)
{
    if (IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_widen_enabled))
        return quantize_core(qv,qdat,blocks,skip_dc,zmask,0,1);
    return quantize_core(qv, qdat, blocks, skip_dc, zmask, 0,0);
}

int minih264_aie128_quantize_prepared(int16_t *qv, const uint16_t *qdat,
    int blocks, int skip_dc, unsigned zmask)
{
    /* rc_set_qp already maintains these coefficient patterns once per QP.
     * Reuse them instead of rebuilding vectors through scalar stack stores
     * for every macroblock/chroma/intra4 quantization call. */
    /* Specialize DC preservation once per call, rather than branching for
     * every pair of coefficient rows. INTER and INTRA4 never preserve DC. */
    if (IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_widen_enabled)) {
        if (skip_dc)
            return quantize_core(qv,qdat,blocks,1,zmask,1,1);
        return quantize_core(qv,qdat,blocks,0,zmask,1,1);
    }
    if (skip_dc)
        return quantize_core(qv, qdat, blocks, 1, zmask, 1,0);
    return quantize_core(qv, qdat, blocks, 0, zmask, 1,0);
}

static inline void fwd_butterfly(aie_vint16_t a, aie_vint16_t b,
                                  aie_vint16_t c, aie_vint16_t d,
                                  aie_vint16_t *v0, aie_vint16_t *v1,
                                  aie_vint16_t *v2, aie_vint16_t *v3)
{
    aie_vint16_t t0 = _aie128_addh(a, d);
    aie_vint16_t t1 = _aie128_subh(a, d);
    aie_vint16_t t2 = _aie128_addh(b, c);
    aie_vint16_t t3 = _aie128_subh(b, c);
    *v0 = _aie128_addh(t0, t2);
    aie_vint16_t t1_twice=_aie128_addh(t1,t1);
    *v1 = _aie128_addh(t1_twice,t3);
    *v2 = _aie128_subh(t0, t2);
    aie_vint16_t t3_twice=_aie128_addh(t3,t3);
    *v3 = _aie128_subh(t1,t3_twice);
}

/* Transpose two four-column blocks without scalar loads or stack scratch. */
static inline aie_vint16_t transpose_column(aie_vint16_t a, aie_vint16_t b,
    aie_vint16_t c, aie_vint16_t d, unsigned col)
{
    const aie_vuint8_t i0 = (aie_vuint8_t){0,1,128,128,128,128,128,128,8,9,128,128,128,128,128,128};
    const aie_vuint8_t i1 = (aie_vuint8_t){128,128,0,1,128,128,128,128,128,128,8,9,128,128,128,128};
    const aie_vuint8_t i2 = (aie_vuint8_t){128,128,128,128,0,1,128,128,128,128,128,128,8,9,128,128};
    const aie_vuint8_t i3 = (aie_vuint8_t){128,128,128,128,128,128,0,1,128,128,128,128,128,128,8,9};
    aie_vuint8_t offset = (aie_vuint8_t){col,col,col,col,col,col,col,col,col,col,col,col,col,col,col,col};
    aie_vuint8_t x = shuffle_bytes( i0 + offset, (aie_vuint8_t)a);
    aie_vuint8_t y = shuffle_bytes( i1 + offset, (aie_vuint8_t)b);
    aie_vuint8_t z = shuffle_bytes( i2 + offset, (aie_vuint8_t)c);
    aie_vuint8_t w = shuffle_bytes( i3 + offset, (aie_vuint8_t)d);
    aie_vuint8_t xy=_aie128_orb(x,y);
    aie_vuint8_t zw=_aie128_orb(z,w);
    return (aie_vint16_t)_aie128_orb(xy,zw);
}

/* Two stages reuse eight shuffle masks instead of sixteen, and need eight
 * ORs instead of twelve. First interleave pairs of rows within each 4x4
 * block, then merge their two-halfword groups. All selections still use
 * the S10-validated byte shuffle/zero-fill operations. Do not substitute
 * the r15 ILVE/ILVO sequence: it failed the target's transform selftests. */
static inline void transpose_pair_bytes(aie_vint16_t a, aie_vint16_t b,
    aie_vint16_t c, aie_vint16_t d, aie_vint16_t *x0,
    aie_vint16_t *x1, aie_vint16_t *x2, aie_vint16_t *x3)
{
    const aie_vuint8_t p0={0,1,128,128,2,3,128,128,8,9,128,128,10,11,128,128};
    const aie_vuint8_t p1={128,128,0,1,128,128,2,3,128,128,8,9,128,128,10,11};
    const aie_vuint8_t q0={0,1,2,3,128,128,128,128,8,9,10,11,128,128,128,128};
    const aie_vuint8_t q1={128,128,128,128,0,1,2,3,128,128,128,128,8,9,10,11};
    const aie_vuint8_t four={4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4};
#define MERGE_ROWS(u,v,i,j) (aie_vint16_t)_aie128_orb( \
        shuffle_bytes((i),(aie_vuint8_t)(u)), \
        shuffle_bytes((j),(aie_vuint8_t)(v)))
    aie_vint16_t ab0=MERGE_ROWS(a,b,p0,p1);
    aie_vint16_t ab1=MERGE_ROWS(a,b,p0+four,p1+four);
    aie_vint16_t cd0=MERGE_ROWS(c,d,p0,p1);
    aie_vint16_t cd1=MERGE_ROWS(c,d,p0+four,p1+four);
    *x0=MERGE_ROWS(ab0,cd0,q0,q1);
    *x1=MERGE_ROWS(ab0,cd0,q0+four,q1+four);
    *x2=MERGE_ROWS(ab1,cd1,q0,q1);
    *x3=MERGE_ROWS(ab1,cd1,q0+four,q1+four);
#undef MERGE_ROWS
}

/* The first stage selects halfwords within words; the second stage moves
 * complete words. Keep the byte-shuffle implementation as a hardware
 * fallback: neither word operation is assumed correct until selftest. */
static inline void transpose_pair_words(aie_vint16_t a, aie_vint16_t b,
    aie_vint16_t c, aie_vint16_t d, aie_vint16_t *x0,
    aie_vint16_t *x1, aie_vint16_t *x2, aie_vint16_t *x3)
{
    const aie_vuint32_t low={0x04c0,0x0ec0,0x04c2,0x0ec2};
    const aie_vuint32_t high={0x4030,0xe030,0x4032,0xe032};
    const aie_vuint32_t low2={0x04c1,0x0ec1,0x04c3,0x0ec3};
    const aie_vuint32_t high2={0x4031,0xe031,0x4033,0xe033};
    const aie_vuint32_t p0={0,128,2,128},q0={1,128,3,128};
#if IM_SIMD_MINIH264_AIE128_SHUFFLE_DEST
    const aie_vuint32_t p1={192,0,192,2},q1={192,1,192,3};
#else
    const aie_vuint32_t p1={128,0,128,2},q1={128,1,128,3};
#endif
#define HALF_ROWS(l,h,u,v) _aie128_orw( \
    (aie_vuint32_t)shuffle_word_bytes(l,(aie_vuint8_t)(u),0), \
    (aie_vuint32_t)shuffle_word_bytes(h,(aie_vuint8_t)(v),0))
    aie_vuint32_t ab0=HALF_ROWS(low,high,a,b), ab1=HALF_ROWS(low2,high2,a,b);
    aie_vuint32_t cd0=HALF_ROWS(low,high,c,d), cd1=HALF_ROWS(low2,high2,c,d);
#if IM_SIMD_MINIH264_AIE128_SHUFFLE_DEST
    /* GSHUFW control 0xc0 retains the corresponding old word. Merge the
     * second input directly, instead of zero-fill + a third OR instruction. */
#define WHOLE_ROWS(u,v,l,h) (aie_vint16_t)_aie128_gshufw( \
    _aie128_gshufw((u),l,(u),0),h,(v),0)
#else
#define WHOLE_ROWS(u,v,l,h) (aie_vint16_t)_aie128_orw( \
    _aie128_gshufw((aie_vuint32_t){0},l,u,0), \
    _aie128_gshufw((aie_vuint32_t){0},h,v,0))
#endif
    *x0=WHOLE_ROWS(ab0,cd0,p0,p1);
    *x1=WHOLE_ROWS(ab0,cd0,q0,q1);
    *x2=WHOLE_ROWS(ab1,cd1,p0,p1);
    *x3=WHOLE_ROWS(ab1,cd1,q0,q1);
#undef WHOLE_ROWS
#undef HALF_ROWS
}

static inline void transpose_pair(aie_vint16_t a, aie_vint16_t b,
    aie_vint16_t c, aie_vint16_t d, aie_vint16_t *x0,
    aie_vint16_t *x1, aie_vint16_t *x2, aie_vint16_t *x3)
{
    if (IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_word_shuffle_enabled))
        transpose_pair_words(a,b,c,d,x0,x1,x2,x3);
    else
        transpose_pair_bytes(a,b,c,d,x0,x1,x2,x3);
}

/* Forward-transform coefficients are bounded by 36*255=9180, so signed
 * halfword absolute values and differences against capped thresholds are
 * exact. Thresholds above 32767 accept every possible coefficient. */
static inline aie_vint16_t threshold_cap(const uint16_t *p)
{
    aie_vint16_t v = load_s16x8((const int16_t *)p);
    aie_vint16_t sign=_aie128_sraih(v,15);
    aie_vuint32_t spread=_aie128_orw((aie_vuint32_t)v,(aie_vuint32_t)sign);
    aie_vuint32_t limit={0x7fff7fff,0x7fff7fff,0x7fff7fff,0x7fff7fff};
    return (aie_vint16_t)_aie128_andw(spread,limit);
}

static inline unsigned threshold_mask(aie_vint16_t even, aie_vint16_t odd,
    aie_vint16_t threshold, int half)
{
    const aie_vuint8_t il = (aie_vuint8_t){0,1,2,3,4,5,6,7,0,1,2,3,4,5,6,7};
    const aie_vuint8_t ih = (aie_vuint8_t){8,9,10,11,12,13,14,15,8,9,10,11,12,13,14,15};
    aie_vint16_t te,to;
    if (IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_word_shuffle_enabled)) {
        te=(aie_vint16_t)_aie128_gshufw((aie_vuint32_t){0},
            (aie_vuint32_t){0,1,0,1},(aie_vuint32_t)threshold,0);
        to=(aie_vint16_t)_aie128_gshufw((aie_vuint32_t){0},
            (aie_vuint32_t){2,3,2,3},(aie_vuint32_t)threshold,0);
    } else {
        te=(aie_vint16_t)shuffle_bytes(il,(aie_vuint8_t)threshold);
        to=(aie_vint16_t)shuffle_bytes(ih,(aie_vuint8_t)threshold);
    }
    aie_vint16_t even_excess=_aie128_subh(even,te);
    aie_vint16_t odd_excess=_aie128_subh(odd,to);
    aie_vint16_t excess=_aie128_maxsh(even_excess,odd_excess);
    excess=_aie128_maxsh(excess,(aie_vint16_t){0});
    uint32_t lane[4] __attribute__((aligned(IM_SIMD_MINIH264_AIE_ALIGN)));
    _aie128_savw((aie_vuint32_t)excess, lane, 0);
    return ((unsigned)!(lane[0] | lane[1]) | ((unsigned)!(lane[2] | lane[3]) << 1)) << (half*2);
}

/* Keep the other half's eight raw pixel vectors out of this kernel's live
 * set. A call boundary prevents GCC from hoisting both halves and spilling
 * them alongside the transpose masks. Every load retains its original
 * 16-byte footprint; high selects extubh instead of loading at src+8. */
static __attribute__((noinline,noclone)) unsigned transform_half_core(
    const uint8_t *inp, const uint8_t *pred, int stride, int16_t *qv,
    const uint16_t *qdat, int high)
{
    unsigned zmask = 0;
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_half_calls++;
#endif
#define LOAD_HALF(p) (high ? (aie_vint16_t)_aie128_extubh(_aie128_lavb((void *)(p),0)) : load_u8_lo(p))
        aie_vint16_t r0 = _aie128_subh(LOAD_HALF(inp),LOAD_HALF(pred));
        aie_vint16_t r1 = _aie128_subh(LOAD_HALF(inp+stride),LOAD_HALF(pred+16));
        aie_vint16_t r2 = _aie128_subh(LOAD_HALF(inp+2*stride),LOAD_HALF(pred+32));
        aie_vint16_t r3 = _aie128_subh(LOAD_HALF(inp+3*stride),LOAD_HALF(pred+48));
#undef LOAD_HALF
        aie_vint16_t x0,x1,x2,x3;
        int16_t *out0 = qv + 16;
        int16_t *out1 = out0 + 32;
        {
            aie_vuint32_t any=_aie128_orw(
                _aie128_orw((aie_vuint32_t)r0,(aie_vuint32_t)r1),
                _aie128_orw((aie_vuint32_t)r2,(aie_vuint32_t)r3));
            uint32_t lane[4] __attribute__((aligned(IM_SIMD_MINIH264_AIE_ALIGN)));
            _aie128_savw(any,lane,0);
            if (!(lane[0]|lane[1]|lane[2]|lane[3])) {
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
                minih264_aie128_zero_hits++;
#endif
                /* Exactly equal predictors imply every transform coefficient
                 * is zero. Preserve dq side effects and both threshold masks;
                 * qv is still owned by the following quantization pass. */
                _aie128_savh((aie_vuint16_t){0},out0,0);
                _aie128_savh((aie_vuint16_t){0},out0+8,0);
                _aie128_savh((aie_vuint16_t){0},out1,0);
                _aie128_savh((aie_vuint16_t){0},out1+8,0);
                return qdat ? 0x33 : 0;
            }
        }
        fwd_butterfly(r0,r1,r2,r3,&r0,&r1,&r2,&r3);
        transpose_pair(r0,r1,r2,r3,&x0,&x1,&x2,&x3);
        fwd_butterfly(x0,x1,x2,x3,&r0,&r1,&r2,&r3);
#define STORE_ROW(v,n) do { \
        _aie128_sad((aie_vuint64_t)(v),0,(unsigned long long *)(out0+(n)*4),0); \
        _aie128_sad((aie_vuint64_t)(v),1,(unsigned long long *)(out1+(n)*4),0); \
    } while (0)
        STORE_ROW(r0,0); STORE_ROW(r1,1); STORE_ROW(r2,2); STORE_ROW(r3,3);
#undef STORE_ROW
        if (qdat) {
            aie_vint16_t abs_r0=_aie128_absh(r0);
            aie_vint16_t abs_r2=_aie128_absh(r2);
            aie_vint16_t abs_r1=_aie128_absh(r1);
            aie_vint16_t abs_r3=_aie128_absh(r3);
            aie_vint16_t even = _aie128_maxsh(abs_r0,abs_r2);
            aie_vint16_t odd = _aie128_maxsh(abs_r1,abs_r3);
            zmask |= threshold_mask(even, odd, threshold_cap(qdat + 10), 0);
            zmask |= threshold_mask(even, odd, threshold_cap(qdat + 18), 0) << 4;
        }
    return zmask;
}

void minih264_aie128_transform16x4(const uint8_t *inp, const uint8_t *pred,
    int stride, int16_t *qv)
{
    (void)transform_half_core(inp,pred,stride,qv,NULL,0);
    (void)transform_half_core(inp,pred,stride,qv+64,NULL,1);
}

unsigned minih264_aie128_transform16x4_mask(const uint8_t *inp, const uint8_t *pred,
    int stride, int16_t *qv, const uint16_t *qdat)
{
    unsigned low=transform_half_core(inp,pred,stride,qv,qdat,0);
    return low | (transform_half_core(inp,pred,stride,qv+64,qdat,1)<<2);
}

static inline __attribute__((always_inline)) void transform_pair_values(
    aie_vint16_t a, aie_vint16_t b, aie_vint16_t c, aie_vint16_t d,
    aie_vint16_t *r0, aie_vint16_t *r1, aie_vint16_t *r2, aie_vint16_t *r3)
{
    {
        uint32_t lanes[4] __attribute__((aligned(16)));
        aie_vuint32_t ab=_aie128_orw((aie_vuint32_t)a,(aie_vuint32_t)b);
        aie_vuint32_t cd=_aie128_orw((aie_vuint32_t)c,(aie_vuint32_t)d);
        aie_vuint32_t any=_aie128_orw(ab,cd);
        _aie128_savw(any,lanes,0);
        if (!(lanes[0]|lanes[1]|lanes[2]|lanes[3])) {
            *r0=a; *r1=b; *r2=c; *r3=d;
            return;
        }
    }
    fwd_butterfly(a,b,c,d,&a,&b,&c,&d);
    transpose_pair(a,b,c,d,r0,r1,r2,r3);
    fwd_butterfly(*r0,*r1,*r2,*r3,r0,r1,r2,r3);
}

static inline __attribute__((always_inline)) void transform_pair_registers(const uint8_t *inp,
    const uint8_t *pred, int stride, aie_vint16_t *r0, aie_vint16_t *r1,
    aie_vint16_t *r2, aie_vint16_t *r3)
{
    aie_vint16_t value0=residual_u8x8(inp,pred);
    aie_vint16_t value1=residual_u8x8(inp+stride,pred+16);
    aie_vint16_t value2=residual_u8x8(inp+2*stride,pred+32);
    aie_vint16_t value3=residual_u8x8(inp+3*stride,pred+48);
    transform_pair_values(value0,value1,value2,value3,r0,r1,r2,r3);
}

static inline void store_transform_pair(aie_vint16_t value, int16_t *qv,
    int row)
{
    _aie128_sad((aie_vuint64_t)value,0,(unsigned long long *)(qv+16+row*4),0);
    _aie128_sad((aie_vuint64_t)value,1,(unsigned long long *)(qv+48+row*4),0);
}

static inline __attribute__((always_inline)) aie_vint16_t quantize_pair_row(
    aie_vint16_t raw, aie_vint32_t qm, aie_vint16_t dm,
    aie_vint32_t round, aie_vint16_t active, int16_t *qv, int row, int live_only)
{
    aie_vuint16_t absolute=(aie_vuint16_t)_aie128_absh(raw);
    aie_vint32_t low_product=(aie_vint32_t)_aie128_wumulhl(
        (aie_vuint32_t)qm,absolute);
    aie_vint32_t low_rounded=_aie128_addw(low_product,round);
    aie_vuint32_t l=_aie128_srliw((aie_vuint32_t)low_rounded,16);
    aie_vint32_t high_product=(aie_vint32_t)_aie128_wumulhh(
        (aie_vuint32_t)qm,absolute);
    aie_vint32_t high_rounded=_aie128_addw(high_product,round);
    aie_vuint32_t h=_aie128_srliw((aie_vuint32_t)high_rounded,16);
    aie_vint16_t sign=_aie128_sraih(raw,15);
    aie_vint16_t packed=pack_word_halves(l,h);
    aie_vuint32_t signed_bits=_aie128_xorw(
        (aie_vuint32_t)packed,(aie_vuint32_t)sign);
    packed=_aie128_subh((aie_vint16_t)signed_bits,sign);
    aie_vint16_t dq=_aie128_mulh(packed,dm);
    /* Generic APIs preserve raw dq for threshold-rejected blocks. The
     * live contract's nz_mask prevents every read of those dead dq slots;
     * omit the three-instruction raw/dq merge only for that contract. */
    if (!IM_SIMD_MINIH264_AIE128_QUANT_LIVE_DQ || !live_only) {
        aie_vuint32_t difference=_aie128_xorw(
            (aie_vuint32_t)raw,(aie_vuint32_t)dq);
        aie_vuint32_t selected=_aie128_andw(
            difference,(aie_vuint32_t)active);
        dq=(aie_vint16_t)_aie128_xorw((aie_vuint32_t)raw,selected);
    }
    packed=mask_half(packed,active);
    _aie128_sad((aie_vuint64_t)packed,0,(unsigned long long *)(qv+row*4),0);
    _aie128_sad((aie_vuint64_t)packed,1,(unsigned long long *)(qv+32+row*4),0);
    store_transform_pair(dq,qv,row);
    return packed;
}

/* Four blocks at offsets 0,1,4,5. Keep both 8x4 transform results live until
 * their shared 8x8 threshold is known, then quantize directly from registers.
 * Return bits 3,2,1,0 for those blocks, matching quantize's reverse order. */
static inline __attribute__((always_inline)) unsigned inter8x8_finish(
    aie_vint16_t a, aie_vint16_t b, aie_vint16_t c, aie_vint16_t d,
    aie_vint16_t e, aie_vint16_t f, aie_vint16_t g, aie_vint16_t h,
    int16_t *qv, const uint16_t *qdat, int live_only)
{
    unsigned first,zmask;
    aie_vint16_t abs_a=_aie128_absh(a);
    aie_vint16_t abs_c=_aie128_absh(c);
    aie_vint16_t abs_b=_aie128_absh(b);
    aie_vint16_t abs_d=_aie128_absh(d);
    aie_vint16_t even=_aie128_maxsh(abs_a,abs_c);
    aie_vint16_t odd=_aie128_maxsh(abs_b,abs_d);
    first=threshold_mask(even,odd,threshold_cap(qdat+10),0);
    aie_vint16_t top_even=even,top_odd=odd;
    aie_vint16_t abs_e=_aie128_absh(e);
    aie_vint16_t abs_g=_aie128_absh(g);
    even=_aie128_maxsh(abs_e,abs_g);
    aie_vint16_t abs_f=_aie128_absh(f);
    aie_vint16_t abs_h=_aie128_absh(h);
    odd=_aie128_maxsh(abs_f,abs_h);
    first|=threshold_mask(even,odd,threshold_cap(qdat+10),1);
    zmask=first;
    /* The group threshold only matters if the individual thresholds leave
     * a block active. Both row-pairs use the same thresholds, so comparing
     * their maximum once is equivalent to ANDing their acceptance bits. */
    aie_vint16_t group_even=_aie128_maxsh(top_even,even);
    aie_vint16_t group_odd=_aie128_maxsh(top_odd,odd);
    if (first!=15 && threshold_mask(group_even,group_odd,
        threshold_cap(qdat+18),0)==3)
        zmask=15;
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_zmask_counts[zmask]++;
#endif
    if (zmask==15) {
        if (live_only) return 0;
        const aie_vuint16_t zero={0};
        store_transform_pair(a,qv,0); store_transform_pair(b,qv,1);
        store_transform_pair(c,qv,2); store_transform_pair(d,qv,3);
        store_transform_pair(e,qv+128,0); store_transform_pair(f,qv+128,1);
        store_transform_pair(g,qv+128,2); store_transform_pair(h,qv+128,3);
        _aie128_savh(zero,qv,0); _aie128_savh(zero,qv+8,0);
        _aie128_savh(zero,qv+32,0); _aie128_savh(zero,qv+40,0);
        _aie128_savh(zero,qv+128,0); _aie128_savh(zero,qv+136,0);
        _aie128_savh(zero,qv+160,0); _aie128_savh(zero,qv+168,0);
        return 0;
    }
    {
        static const int16_t masks[4][8] __attribute__((aligned(16)))={
            {-1,-1,-1,-1,-1,-1,-1,-1},{0,0,0,0,-1,-1,-1,-1},
            {-1,-1,-1,-1,0,0,0,0},{0,0,0,0,0,0,0,0}};
        const aie_vuint32_t low16={65535,65535,65535,65535};
#if !IM_SIMD_MINIH264_AIE128_GATHER_PACK
        const aie_vuint8_t ml={0,1,2,3,4,5,6,7,0,1,2,3,4,5,6,7};
        const aie_vuint8_t mh={8,9,10,11,12,13,14,15,8,9,10,11,12,13,14,15};
#endif
        aie_vint16_t scale=load_s16x8((const int16_t *)(qdat+26));
        aie_vint32_t qe=(aie_vint32_t)_aie128_andw(
            (aie_vuint32_t)_aie128_extshl(scale),low16);
        aie_vint32_t qo=(aie_vint32_t)_aie128_andw(
            (aie_vuint32_t)_aie128_extshh(scale),low16);
        scale=load_s16x8((const int16_t *)(qdat+34));
#if IM_SIMD_MINIH264_AIE128_GATHER_PACK
        aie_vint16_t de=(aie_vint16_t)_aie128_gshufw((aie_vuint32_t)scale,
            (aie_vuint32_t){0,1,0,1},(aie_vuint32_t)scale,0);
        aie_vint16_t do_=(aie_vint16_t)_aie128_gshufw((aie_vuint32_t)scale,
            (aie_vuint32_t){2,3,2,3},(aie_vuint32_t)scale,0);
#else
        aie_vint16_t de=(aie_vint16_t)shuffle_bytes(ml,(aie_vuint8_t)scale);
        aie_vint16_t do_=(aie_vint16_t)shuffle_bytes(mh,(aie_vuint8_t)scale);
#endif
        aie_vint32_t round={qdat[6],qdat[6],qdat[6],qdat[6]};
        unsigned nz=0;
        /* Dead coefficient storage is unobservable in mb_write: nz_mask
         * suppresses reconstruction and zero-CAVLC never reads it. Avoid
         * quantizing/storing a fully rejected 8x4 half of a live 8x8. The
         * generic API still materializes its original qv/dq side effects. */
        if (!IM_SIMD_MINIH264_AIE128_QUANT_LIVE_PAIRS || !live_only || (zmask&3)!=3) {
        aie_vint16_t active=load_s16x8(masks[zmask&3]);
        aie_vint16_t top=quantize_pair_row(a,qe,de,round,active,qv,0,live_only);
        top=(aie_vint16_t)_aie128_orw((aie_vuint32_t)top,(aie_vuint32_t)
            quantize_pair_row(b,qo,do_,round,active,qv,1,live_only));
        top=(aie_vint16_t)_aie128_orw((aie_vuint32_t)top,(aie_vuint32_t)
            quantize_pair_row(c,qe,de,round,active,qv,2,live_only));
        top=(aie_vint16_t)_aie128_orw((aie_vuint32_t)top,(aie_vuint32_t)
            quantize_pair_row(d,qo,do_,round,active,qv,3,live_only));
        uint32_t lanes[4] __attribute__((aligned(16)));
        _aie128_savw((aie_vuint32_t)top,lanes,0);
        nz=((unsigned)!!(lanes[0]|lanes[1])<<3) |
                     ((unsigned)!!(lanes[2]|lanes[3])<<2);
        }
        if (IM_SIMD_MINIH264_AIE128_QUANT_LIVE_PAIRS && live_only && (zmask>>2)==3)
            return nz;
        aie_vint16_t active=load_s16x8(masks[zmask>>2]);
        aie_vint16_t bottom=quantize_pair_row(e,qe,de,round,active,qv+128,0,live_only);
        bottom=(aie_vint16_t)_aie128_orw((aie_vuint32_t)bottom,(aie_vuint32_t)
            quantize_pair_row(f,qo,do_,round,active,qv+128,1,live_only));
        bottom=(aie_vint16_t)_aie128_orw((aie_vuint32_t)bottom,(aie_vuint32_t)
            quantize_pair_row(g,qe,de,round,active,qv+128,2,live_only));
        bottom=(aie_vint16_t)_aie128_orw((aie_vuint32_t)bottom,(aie_vuint32_t)
            quantize_pair_row(h,qo,do_,round,active,qv+128,3,live_only));
        uint32_t lanes[4] __attribute__((aligned(16)));
        _aie128_savw((aie_vuint32_t)bottom,lanes,0);
        return nz | ((unsigned)!!(lanes[0]|lanes[1])<<1) |
                    (unsigned)!!(lanes[2]|lanes[3]);
    }
}

static inline __attribute__((always_inline)) unsigned inter8x8_core(
    const uint8_t *inp, const uint8_t *pred,
    int stride, int16_t *qv, const uint16_t *qdat, int live_only)
{
    aie_vint16_t a,b,c,d,e,f,g,h;
    transform_pair_registers(inp,pred,stride,&a,&b,&c,&d);
    transform_pair_registers(inp+4*stride,pred+64,stride,&e,&f,&g,&h);
    return inter8x8_finish(a,b,c,d,e,f,g,h,qv,qdat,live_only);
}

unsigned minih264_aie128_inter8x8(const uint8_t *inp, const uint8_t *pred,
    int stride, int16_t *qv, const uint16_t *qdat)
{
    return inter8x8_core(inp,pred,stride,qv,qdat,0);
}

unsigned minih264_aie128_inter8x8_live(const uint8_t *inp, const uint8_t *pred,
    int stride, int16_t *qv, const uint16_t *qdat)
{
    return inter8x8_core(inp,pred,stride,qv,qdat,1);
}

/* A byte lane holds the exact absolute residual for one pixel. One 16-byte
 * scan proves two independent 8x8 groups, instead of widening/scanning each
 * group separately. Only live-coefficient callers may omit dead stores.
 * Failed proofs go straight to the transform, without a second proof. */
unsigned minih264_aie128_inter16x8_bound(const uint8_t *inp,
    const uint8_t *pred, int stride, int16_t *qv,
    const uint16_t *qdat, unsigned limit)
{
    unsigned rejected=0;
    if (IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_residual_bound_enabled)) {
        unsigned probes=0;
        for (int x=0;x<16;x+=8) {
            if ((unsigned)(inp[x]-pred[x]+(int)limit)<=2*limit &&
                (unsigned)(inp[x+7]-pred[x+7]+(int)limit)<=2*limit &&
                (unsigned)(inp[7*stride+x]-pred[112+x]+(int)limit)<=2*limit &&
                (unsigned)(inp[7*stride+x+7]-pred[119+x]+(int)limit)<=2*limit)
                probes|=1u<<(x>>3);
        }
        if (probes) {
            aie_vuint8_t maximum={0};
            for (int y=0;y<8;y++) {
                aie_vuint8_t row_diff=abs_diff_bytes(
                    inp+y*stride,pred+y*16);
                maximum=_aie128_maxub(maximum,row_diff);
            }
            unsigned cap=limit<255 ? limit:255;
            aie_vuint8_t bound={cap,cap,cap,cap,cap,cap,cap,cap,
                               cap,cap,cap,cap,cap,cap,cap,cap};
            aie_vuint8_t excess=(aie_vuint8_t)_aie128_subb(
                (aie_vint8_t)_aie128_maxub(maximum,bound),(aie_vint8_t)bound);
            uint32_t words[4] __attribute__((aligned(16)));
            _aie128_savw((aie_vuint32_t)excess,words,0);
            rejected=((unsigned)!(words[0]|words[1]) |
                ((unsigned)!(words[2]|words[3])<<1)) & probes;
        }
    }
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_r44_counts[6]++;
    minih264_aie128_r44_counts[7]+=(rejected&1)+((rejected>>1)&1);
#endif
    unsigned left=(rejected&1) ? 0:inter8x8_core(inp,pred,stride,qv,qdat,1);
    unsigned right=(rejected&2) ? 0:inter8x8_core(inp+8,pred+8,stride,qv+64,qdat,1);
    return ((left&12)<<12) | ((left&3)<<10) |
           ((right&12)<<10) | ((right&3)<<8);
}

/* Prove all four 8x8 groups of a 16x16 residual in one call. This is the
 * exact union of the two 16x8 bound calls formerly made by mb_write. */
unsigned minih264_aie128_inter16x16_bound(const uint8_t *inp,
    const uint8_t *pred, int stride, int16_t *qv,
    const uint16_t *qdat, unsigned limit)
{
#if IM_SIMD_MINIH264_AIE128_ASSUME_SELFTEST
    return minih264_aie128_inter16x8_bound(inp,pred,stride,qv,qdat,limit) |
        (minih264_aie128_inter16x8_bound(inp+8*stride,pred+128,stride,
            qv+256,qdat,limit)>>8);
#else
    unsigned rejected=0;
    if (IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_residual_bound_enabled)) {
        unsigned probes=0;
        for (int x=0;x<16;x+=8) {
            for (int block=0;block<2;block++) {
                int y=block*8;
                if ((unsigned)(inp[y*stride+x]-pred[y*16+x]+(int)limit)<=2*limit &&
                    (unsigned)(inp[y*stride+x+7]-pred[y*16+x+7]+(int)limit)<=2*limit &&
                    (unsigned)(inp[(y+7)*stride+x]-pred[(y+7)*16+x]+(int)limit)<=2*limit &&
                    (unsigned)(inp[(y+7)*stride+x+7]-pred[(y+7)*16+x+7]+(int)limit)<=2*limit)
                    probes|=1u << (block*2+(x>>3));
            }
        }
        unsigned cap=limit<255 ? limit:255;
        aie_vuint8_t bound={cap,cap,cap,cap,cap,cap,cap,cap,
                           cap,cap,cap,cap,cap,cap,cap,cap};
        if (probes&3) {
            aie_vuint8_t maximum={0};
            for (int y=0;y<8;y++) {
                aie_vuint8_t row_diff=abs_diff_bytes(
                    inp+y*stride,pred+y*16);
                maximum=_aie128_maxub(maximum,row_diff);
            }
            aie_vuint8_t excess=(aie_vuint8_t)_aie128_subb(
                (aie_vint8_t)_aie128_maxub(maximum,bound),(aie_vint8_t)bound);
            uint32_t words[4] __attribute__((aligned(16)));
            _aie128_savw((aie_vuint32_t)excess,words,0);
            rejected |= ((unsigned)(!(words[0]|words[1])) |
                ((unsigned)(!(words[2]|words[3]))<<1)) & (probes&3);
        }
        if (probes&12) {
            aie_vuint8_t maximum={0};
            for (int y=0;y<8;y++) {
                aie_vuint8_t row_diff=abs_diff_bytes(
                    inp+(y+8)*stride,pred+128+y*16);
                maximum=_aie128_maxub(maximum,row_diff);
            }
            aie_vuint8_t excess=(aie_vuint8_t)_aie128_subb(
                (aie_vint8_t)_aie128_maxub(maximum,bound),(aie_vint8_t)bound);
            uint32_t words[4] __attribute__((aligned(16)));
            _aie128_savw((aie_vuint32_t)excess,words,0);
            rejected |= (((unsigned)(!(words[0]|words[1])) |
                ((unsigned)(!(words[2]|words[3]))<<1)) & (probes>>2)) << 2;
        }
    }
    unsigned left=(rejected&1) ? 0:inter8x8_core(
        inp,pred,stride,qv,qdat,1);
    unsigned right=(rejected&2) ? 0:inter8x8_core(
        inp+8,pred+8,stride,qv+64,qdat,1);
    unsigned lower_left=(rejected&4) ? 0:inter8x8_core(
        inp+8*stride,pred+128,stride,qv+256,qdat,1);
    unsigned lower_right=(rejected&8) ? 0:inter8x8_core(
        inp+8*stride+8,pred+136,stride,qv+320,qdat,1);
    return ((left&12)<<12) | ((left&3)<<10) |
           ((right&12)<<10) | ((right&3)<<8) |
           ((lower_left&12)<<4) | ((lower_left&3)<<2) |
           ((lower_right&12)<<2) | (lower_right&3);
#endif
}

unsigned minih264_aie128_residual_limit(const uint16_t *qdat)
{
    /* The 1-D integer transform rows have L1 norms 4,6,4,6. Their
     * tensor-product bounds are 16,24,24,36 times max(abs(residual)).
     * Threshold tables repeat after eight coefficients. Check every slot,
     * including nonstandard tables used by the scalar conformance tests. */
    static const unsigned norm[8]={16,24,16,24,24,36,24,36};
    unsigned limit=0;
    for (int group=0;group<2;group++) {
        unsigned bound=255;
        for (int n=0;n<8;n++) {
            unsigned v=qdat[10+8*group+n]/norm[n];
            if (v<bound) bound=v;
        }
        if (bound>limit) limit=bound;
    }
    return limit;
}

/* Independent full-support proof, not approximate quantization. Only a
 * whole rejected 8x8 group may retain its old scratch coefficients. Quick
 * samples reject cheaply; acceptance always inspects all 64 residuals. */
unsigned minih264_aie128_inter8x8_bound(const uint8_t *inp, const uint8_t *pred,
    int stride, int16_t *qv, const uint16_t *qdat, unsigned limit)
{
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_bound_counts[0]++;
#endif
    if (!IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_residual_bound_enabled)) goto full;
    if ((unsigned)(inp[0]-pred[0]+(int)limit)>2*limit ||
        (unsigned)(inp[7]-pred[7]+(int)limit)>2*limit ||
        (unsigned)(inp[7*stride]-pred[112]+(int)limit)>2*limit ||
        (unsigned)(inp[7*stride+7]-pred[119]+(int)limit)>2*limit) goto full;
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_bound_counts[1]++;
#endif
    {
        aie_vint16_t maximum={0};
#if IM_SIMD_MINIH264_AIE128_RESIDUAL_REUSE
        /* Keep the complete residual support used by the proof. A failed
         * proof used to reload and widen all 128 input/predictor bytes.
         * Retain signed residuals (not their magnitudes) for the exact
         * transform, including the pair-zero fast path. */
#define RESIDUAL_ROW(n) aie_vint16_t r##n=residual_u8x8(inp+(n)*stride,pred+(n)*16); \
        aie_vint16_t abs_r##n=_aie128_absh(r##n); \
        maximum=_aie128_maxsh(maximum,abs_r##n)
        RESIDUAL_ROW(0); RESIDUAL_ROW(1); RESIDUAL_ROW(2); RESIDUAL_ROW(3);
        RESIDUAL_ROW(4); RESIDUAL_ROW(5); RESIDUAL_ROW(6); RESIDUAL_ROW(7);
#undef RESIDUAL_ROW
#else
        for (int y=0;y<8;y++) {
            aie_vint16_t r=_aie128_absh(residual_u8x8(inp+y*stride,pred+y*16));
            maximum=_aie128_maxsh(maximum,r);
        }
#endif
        aie_vint16_t bound={limit,limit,limit,limit,limit,limit,limit,limit};
        aie_vint16_t excess_value=_aie128_subh(maximum,bound);
        aie_vint16_t excess=_aie128_maxsh(excess_value,(aie_vint16_t){0});
        if (preflight_zero((aie_vuint32_t)excess,5)) {
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
            minih264_aie128_bound_counts[2]++;
#endif
            return 0;
        }
#if IM_SIMD_MINIH264_AIE128_RESIDUAL_REUSE
        transform_pair_values(r0,r1,r2,r3,&r0,&r1,&r2,&r3);
        transform_pair_values(r4,r5,r6,r7,&r4,&r5,&r6,&r7);
        return inter8x8_finish(r0,r1,r2,r3,r4,r5,r6,r7,qv,qdat,1);
#endif
    }
full:
    return minih264_aie128_inter8x8_live(inp,pred,stride,qv,qdat);
}

static inline __attribute__((always_inline)) unsigned chroma8x4_core(const uint8_t *inp, const uint8_t *pred,
    int stride, int16_t *qv, const uint16_t *qdat, int16_t *dc, int live_only,
    int span_mode,unsigned span)
{
    aie_vint16_t a,b,c,d;
    const aie_vint16_t ac={0,-1,-1,-1,0,-1,-1,-1};
    static const int16_t masks[4][8] __attribute__((aligned(16)))={
        {-1,-1,-1,-1,-1,-1,-1,-1},{0,0,0,0,-1,-1,-1,-1},
        {-1,-1,-1,-1,0,0,0,0},{0,0,0,0,0,0,0,0}};
    int16_t raw_dc[8] __attribute__((aligned(16)));
    int16_t old0=qv[0],old1=qv[32];
    if (live_only) {
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
        minih264_aie128_r45_chroma[0]++;
        {
            const unsigned norms[8]={16,24,16,24,24,36,24,36};
            unsigned cap=510;
            for (int k=0;k<8;k++) {
                unsigned v=2u*qdat[10+k]/norms[k];
                if (v<cap) cap=v;
            }
            int accept=0;
            for (int block=0;block<2;block++) {
                int lo=255,hi=-255;
                for (int y=0;y<4;y++) for (int x=0;x<4;x++) {
                    int r=(int)inp[y*stride+block*4+x]-pred[y*16+block*4+x];
                    if (r<lo) lo=r;
                    if (r>hi) hi=r;
                }
                accept+=(unsigned)(hi-lo)<=cap;
            }
            minih264_aie128_r45_span[0]++;
            minih264_aie128_r45_span[1]+=accept;
            minih264_aie128_r45_span[2]+=accept==2;
        }
#endif
        a=residual_u8x8(inp,pred);b=residual_u8x8(inp+stride,pred+16);
        c=residual_u8x8(inp+2*stride,pred+32);d=residual_u8x8(inp+3*stride,pred+48);
        if (span_mode) {
            /* Every AC row has zero coefficient sum. For ANY center C,
             * max(abs(2*r-C))<=span proves |AC|<=L1*span/2.
             * Use the sum of opposite-corner residuals as twice-center;
             * corner samples choose a center but NEVER accept a proof.
             * Check all 32 residuals with per-lane arithmetic, with no
             * cross-lane SIMD reduction or SUM/predicate dependency. */
            const aie_vuint8_t first={0,1,0,1,0,1,0,1,8,9,8,9,8,9,8,9};
            const aie_vuint8_t last={6,7,6,7,6,7,6,7,14,15,14,15,14,15,14,15};
            aie_vint16_t center=_aie128_addh(
                (aie_vint16_t)shuffle_bytes(first,(aie_vuint8_t)a),
                (aie_vint16_t)shuffle_bytes(last,(aie_vuint8_t)d));
#define CENTER_DISTANCE(r) ({ \
    aie_vint16_t doubled=_aie128_sllih(r,1); \
    aie_vint16_t diff=_aie128_subh(doubled,center); \
    _aie128_absh(diff); })
            aie_vint16_t distance_ab=_aie128_maxsh(
                CENTER_DISTANCE(a),CENTER_DISTANCE(b));
            aie_vint16_t distance_cd=_aie128_maxsh(
                CENTER_DISTANCE(c),CENTER_DISTANCE(d));
            aie_vint16_t distance=_aie128_maxsh(distance_ab,distance_cd);
#undef CENTER_DISTANCE
            aie_vint16_t limit={span,span,span,span,span,span,span,span};
            aie_vint16_t distance_excess=_aie128_subh(distance,limit);
            const aie_vint16_t distance_zero={0};
            aie_vint16_t excess=_aie128_maxsh(
                distance_excess,distance_zero);
            if (preflight_zero((aie_vuint32_t)excess,5)) {
                aie_vint16_t ab_sum=_aie128_addh(a,b);
                aie_vint16_t cd_sum=_aie128_addh(c,d);
                aie_vint16_t sum=_aie128_addh(ab_sum,cd_sum);
                _aie128_savh((aie_vuint16_t)sum,raw_dc,0);
                dc[0]=raw_dc[0]+raw_dc[1]+raw_dc[2]+raw_dc[3];
                dc[1]=raw_dc[4]+raw_dc[5]+raw_dc[6]+raw_dc[7];
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
                minih264_aie128_r45_chroma[1]++;
#endif
                return 0;
            }
        } else {
        /* Each four-lane half is one 4x4 block. A constant residual has
         * only DC, even when the two blocks have different constants.
         * Inspect all 32 residuals; no sampling/texture approximation. */
        const aie_vuint8_t repeat={0,1,0,1,0,1,0,1,8,9,8,9,8,9,8,9};
        aie_vuint32_t base=(aie_vuint32_t)shuffle_bytes(repeat,(aie_vuint8_t)a);
        aie_vuint32_t a_diff=_aie128_xorw((aie_vuint32_t)a,base);
        aie_vuint32_t b_diff=_aie128_xorw((aie_vuint32_t)b,base);
        aie_vuint32_t c_diff=_aie128_xorw((aie_vuint32_t)c,base);
        aie_vuint32_t d_diff=_aie128_xorw((aie_vuint32_t)d,base);
        aie_vuint32_t ab_diff=_aie128_orw(a_diff,b_diff);
        aie_vuint32_t cd_diff=_aie128_orw(c_diff,d_diff);
        aie_vuint32_t any=_aie128_orw(ab_diff,cd_diff);
        if (preflight_zero(any,5)) {
            dc[0]=16*((int)inp[0]-pred[0]);dc[1]=16*((int)inp[4]-pred[4]);
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
            minih264_aie128_r45_chroma[1]++;
#endif
            return 0;
        }
        }
        fwd_butterfly(a,b,c,d,&a,&b,&c,&d);
        transpose_pair(a,b,c,d,&a,&b,&c,&d);
        fwd_butterfly(a,b,c,d,&a,&b,&c,&d);
    } else transform_pair_registers(inp,pred,stride,&a,&b,&c,&d);
    _aie128_savh((aie_vuint16_t)a,raw_dc,0);
    dc[0]=raw_dc[0]; dc[1]=raw_dc[4];
    aie_vint16_t ac0=mask_half(a,ac);
    aie_vint16_t abs_ac0=_aie128_absh(ac0);
    aie_vint16_t abs_c=_aie128_absh(c);
    aie_vint16_t abs_b=_aie128_absh(b);
    aie_vint16_t abs_d=_aie128_absh(d);
    aie_vint16_t even=_aie128_maxsh(abs_ac0,abs_c);
    aie_vint16_t odd=_aie128_maxsh(abs_b,abs_d);
    unsigned zmask=threshold_mask(even,odd,threshold_cap(qdat+10),0);
    if (zmask==3) {
        if (live_only) {
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
            minih264_aie128_r45_chroma[2]++;
#endif
            return 0;
        }
        const aie_vuint16_t zero={0};
        store_transform_pair(a,qv,0); store_transform_pair(b,qv,1);
        store_transform_pair(c,qv,2); store_transform_pair(d,qv,3);
        _aie128_savh(zero,qv,0); _aie128_savh(zero,qv+8,0);
        _aie128_savh(zero,qv+32,0); _aie128_savh(zero,qv+40,0);
        return 0;
    }
    const aie_vuint32_t low16={65535,65535,65535,65535};
    const aie_vuint8_t ml={0,1,2,3,4,5,6,7,0,1,2,3,4,5,6,7};
    const aie_vuint8_t mh={8,9,10,11,12,13,14,15,8,9,10,11,12,13,14,15};
    aie_vint16_t scale=load_s16x8((const int16_t *)(qdat+26));
    aie_vint32_t scale_even=_aie128_extshl(scale);
    aie_vint32_t scale_odd=_aie128_extshh(scale);
    aie_vint32_t qe=(aie_vint32_t)_aie128_andw(
        (aie_vuint32_t)scale_even,low16);
    aie_vint32_t qo=(aie_vint32_t)_aie128_andw(
        (aie_vuint32_t)scale_odd,low16);
    scale=load_s16x8((const int16_t *)(qdat+34));
    aie_vint16_t de=(aie_vint16_t)shuffle_bytes(ml,(aie_vuint8_t)scale);
    aie_vint16_t do_=(aie_vint16_t)shuffle_bytes(mh,(aie_vuint8_t)scale);
    aie_vint32_t round={qdat[6],qdat[6],qdat[6],qdat[6]};
    aie_vint16_t active=load_s16x8(masks[zmask]);
    aie_vint16_t nz=quantize_pair_row(
        ac0,qe,de,round,active,qv,0,live_only);
    aie_vint16_t nz_b=quantize_pair_row(
        b,qo,do_,round,active,qv,1,live_only);
    nz=(aie_vint16_t)_aie128_orw(
        (aie_vuint32_t)nz,(aie_vuint32_t)nz_b);
    nz=(aie_vint16_t)_aie128_orw((aie_vuint32_t)nz,(aie_vuint32_t)
        quantize_pair_row(c,qe,de,round,active,qv,2,live_only));
    nz=(aie_vint16_t)_aie128_orw((aie_vuint32_t)nz,(aie_vuint32_t)
        quantize_pair_row(d,qo,do_,round,active,qv,3,live_only));
    /* skip_dc preserves old qv DC only for active blocks; dq DC is always
     * the original transform, even when every AC coefficient is rejected. */
    qv[16]=dc[0]; qv[48]=dc[1];
    if (!(zmask&1)) qv[0]=old0;
    if (!(zmask&2)) qv[32]=old1;
    uint32_t lanes[4] __attribute__((aligned(16)));
    _aie128_savw((aie_vuint32_t)nz,lanes,0);
    return ((unsigned)!!(lanes[0]|lanes[1])<<1) | (unsigned)!!(lanes[2]|lanes[3]);
}

unsigned minih264_aie128_chroma8x4_quant(const uint8_t *inp,const uint8_t *pred,
    int stride,int16_t *qv,const uint16_t *qdat,int16_t *dc)
{
    return chroma8x4_core(inp,pred,stride,qv,qdat,dc,0,0,0);
}

unsigned minih264_aie128_chroma8x4_live(const uint8_t *inp,const uint8_t *pred,
    int stride,int16_t *qv,const uint16_t *qdat,int16_t *dc)
{
    return chroma8x4_core(inp,pred,stride,qv,qdat,dc,1,0,0);
}

unsigned minih264_aie128_chroma_span_limit(const uint16_t *qdat)
{
    static const unsigned norms[8]={16,24,16,24,24,36,24,36};
    unsigned cap=510;
    for (int k=0;k<8;k++) {
        unsigned v=2u*qdat[10+k]/norms[k];
        if (v<cap) cap=v;
    }
    return cap;
}

unsigned minih264_aie128_chroma8x4_span(const uint8_t *inp,const uint8_t *pred,
    int stride,int16_t *qv,const uint16_t *qdat,int16_t *dc,unsigned span)
{
    return chroma8x4_core(inp,pred,stride,qv,qdat,dc,1,1,span);
}

void minih264_aie128_transform8x4(const uint8_t *inp, const uint8_t *pred,
                                  int stride, int16_t *out0, int16_t *out1)
{
    /* Cropped chroma input may end at the eighth pixel of the last row. */
    aie_vint16_t r0 = residual_u8x8(inp,pred);
    aie_vint16_t r1 = residual_u8x8(inp + stride,pred + 16);
    aie_vint16_t r2 = residual_u8x8(inp + 2*stride,pred + 32);
    aie_vint16_t r3 = residual_u8x8(inp + 3*stride,pred + 48);
    int16_t columns[4][8] __attribute__((aligned(IM_SIMD_MINIH264_AIE_ALIGN)));
    int16_t rows[4][8] __attribute__((aligned(IM_SIMD_MINIH264_AIE_ALIGN)));
    aie_vint16_t x0, x1, x2, x3;
    int i, j;
    fwd_butterfly(r0, r1, r2, r3, &r0, &r1, &r2, &r3);
    /* Keep lane rearrangement explicit until the target's ILVE/ILVO and
     * selected-half load/store paths have independent hardware validation. */
    _aie128_savh((aie_vuint16_t)r0, columns[0], 0);
    _aie128_savh((aie_vuint16_t)r1, columns[1], 0);
    _aie128_savh((aie_vuint16_t)r2, columns[2], 0);
    _aie128_savh((aie_vuint16_t)r3, columns[3], 0);
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) {
        rows[i][j] = columns[j][i];
        rows[i][j + 4] = columns[j][i + 4];
    }
    x0 = load_s16x8(rows[0]); x1 = load_s16x8(rows[1]);
    x2 = load_s16x8(rows[2]); x3 = load_s16x8(rows[3]);
    fwd_butterfly(x0, x1, x2, x3, &r0, &r1, &r2, &r3);
    _aie128_savh((aie_vuint16_t)r0, rows[0], 0);
    _aie128_savh((aie_vuint16_t)r1, rows[1], 0);
    _aie128_savh((aie_vuint16_t)r2, rows[2], 0);
    _aie128_savh((aie_vuint16_t)r3, rows[3], 0);
    for (i = 0; i < 4; i++) {
        memcpy(out0 + i*4, rows[i], 8);
        memcpy(out1 + i*4, rows[i] + 4, 8);
    }
}

void minih264_aie128_transform8x4_packed(const uint8_t *inp, const uint8_t *pred,
    int stride, int16_t *qv)
{
    /* Earlier rows may read into the next row. The last row reads exactly
     * eight bytes, including for tightly allocated cropped chroma. */
    aie_vint16_t r0 = _aie128_subh(load_u8_lo(inp), load_u8_lo(pred));
    aie_vint16_t r1 = _aie128_subh(load_u8_lo(inp+stride), load_u8_lo(pred+16));
    aie_vint16_t r2 = _aie128_subh(load_u8_lo(inp+2*stride), load_u8_lo(pred+32));
    aie_vint16_t r3 = residual_u8x8(inp+3*stride,pred+48);
    aie_vint16_t x0,x1,x2,x3;
    fwd_butterfly(r0,r1,r2,r3,&r0,&r1,&r2,&r3);
    transpose_pair(r0,r1,r2,r3,&x0,&x1,&x2,&x3);
    fwd_butterfly(x0,x1,x2,x3,&r0,&r1,&r2,&r3);
#define STORE_PAIR(v,n) do { \
    _aie128_sad((aie_vuint64_t)(v),0,(unsigned long long *)(qv+16+(n)*4),0); \
    _aie128_sad((aie_vuint64_t)(v),1,(unsigned long long *)(qv+48+(n)*4),0); \
} while (0)
    STORE_PAIR(r0,0); STORE_PAIR(r1,1); STORE_PAIR(r2,2); STORE_PAIR(r3,3);
#undef STORE_PAIR
}

static inline int scalar_hpel_lpf(const uint8_t *p, int stride)
{
    return p[0] - 5 * p[stride] + 20 * p[2 * stride] +
           20 * p[3 * stride] - 5 * p[4 * stride] + p[5 * stride];
}

static void scalar_qpel_luma(const uint8_t *src, int src_stride, uint8_t *dst,
                             int width, int height, int dx, int dy)
{
    uint8_t scratch[16 * 16];
    int pos = 1 << (dx + 4 * dy);
    int dstused = 0;
    int x, y;

    if (pos == 1) {
        for (y = 0; y < height; y++) {
            memcpy(dst + y * 16, src + y * src_stride, width);
        }
        return;
    }

    if (pos & 0xe0ee) {
        uint8_t *out = dstused ? scratch : dst;
        const uint8_t *base = src + ((pos & 0xe000) ? src_stride : 0);
        for (y = 0; y < height; y++)
            for (x = 0; x < width; x++)
                out[y * 16 + x] = (uint8_t)clip_u8(
                    (scalar_hpel_lpf(base + y * src_stride + x - 2, 1) + 16) >> 5);
        dstused++;
    }
    if (pos & 0xbbb0) {
        uint8_t *out = dstused ? scratch : dst;
        const uint8_t *base = src + ((pos & 0x8880) ? 1 : 0);
        for (y = 0; y < height; y++)
            for (x = 0; x < width; x++)
                out[y * 16 + x] = (uint8_t)clip_u8(
                    (scalar_hpel_lpf(base + (y - 2) * src_stride + x,
                                     src_stride) + 16) >> 5);
        dstused++;
    }
    if (pos & 0x4e40) {
        uint8_t *out = dstused ? scratch : dst;
        int16_t tmp[21 * 16];
        for (y = 0; y < height + 5; y++)
            for (x = 0; x < width; x++)
                tmp[y * 16 + x] = (int16_t)scalar_hpel_lpf(
                    src + (y - 2) * src_stride + x - 2, 1);
        for (y = 0; y < height; y++)
            for (x = 0; x < width; x++) {
                int pos = y * 16 + x;
                int value = tmp[pos] - 5 * tmp[pos + 16] +
                            20 * tmp[pos + 32] + 20 * tmp[pos + 48] -
                            5 * tmp[pos + 64] + tmp[pos + 80];
                out[y * 16 + x] = (uint8_t)clip_u8((value + 512) >> 10);
            }
        dstused++;
    }
    if (pos & 0xfafa) {
        if (dstused == 2) {
            for (y = 0; y < height; y++)
                for (x = 0; x < width; x++)
                    dst[y * 16 + x] = (uint8_t)((dst[y * 16 + x] +
                                                 scratch[y * 16 + x] + 1) >> 1);
        } else {
            const uint8_t *full = src +
                ((dx + 1) >> 2) + ((dy + 1) >> 2) * src_stride;
            for (y = 0; y < height; y++)
                for (x = 0; x < width; x++)
                    dst[y * 16 + x] = (uint8_t)((dst[y * 16 + x] +
                                                 full[y * src_stride + x] + 1) >> 1);
        }
    }
}

static void hpel_horizontal(const uint8_t *src, int src_stride, uint8_t *dst,
                            int width, int height,
                            int y_offset, int x_offset)
{
    int x, y;

    for (y = 0; y < height; y++) {
        const uint8_t *row = src + (y + y_offset) * src_stride + x_offset;
        if (width == 16) {
            aie_vint16_t lo, hi;
            filter6_u8x16(row - 2, &lo, &hi);
            store_hpel16(lo,hi,dst+y*16);
            continue;
        }
        for (x = 0; x < width; x += 8) {
            aie_vint16_t value = filter6_u8x8(row + x - 2, 1);
            value = rounded_half(value,5);
            store_u8x8(value, dst + y * 16 + x);
        }
    }
}

void minih264_aie128_hpel_vertical16(const uint8_t *src,
    int src_stride,uint8_t *dst)
{
    {
        int y;
        const uint8_t *row=src-2*src_stride;
        aie_vuint8_t v=_aie128_lavb((void *)row,0);
    aie_vint16_t al=(aie_vint16_t)_aie128_extubl(v);
    aie_vint16_t ah=(aie_vint16_t)_aie128_extubh(v);
        v=_aie128_lavb((void *)(row+src_stride),0);
        aie_vint16_t bl=(aie_vint16_t)_aie128_extubl(v);
        aie_vint16_t bh=(aie_vint16_t)_aie128_extubh(v);
        v=_aie128_lavb((void *)(row+2*src_stride),0);
        aie_vint16_t cl=(aie_vint16_t)_aie128_extubl(v);
        aie_vint16_t ch=(aie_vint16_t)_aie128_extubh(v);
        v=_aie128_lavb((void *)(row+3*src_stride),0);
        aie_vint16_t dl=(aie_vint16_t)_aie128_extubl(v);
        aie_vint16_t dh=(aie_vint16_t)_aie128_extubh(v);
        v=_aie128_lavb((void *)(row+4*src_stride),0);
        aie_vint16_t el=(aie_vint16_t)_aie128_extubl(v);
        aie_vint16_t eh=(aie_vint16_t)_aie128_extubh(v);
#if IM_SIMD_MINIH264_AIE128_FILTER_UNROLL
        /* Consume two rows before renaming the ten live window vectors.
         * A pragma alone is not enough with the cache-miss branches in
         * the paired filters below. The scalar tail also supports odd h. */
        for (y=0;y<16;y+=2) {
            v=_aie128_lavb((void *)(row+5*src_stride),0);
            aie_vint16_t fl=(aie_vint16_t)_aie128_extubl(v);
            aie_vint16_t fh=(aie_vint16_t)_aie128_extubh(v);
            aie_vint16_t lo0=filter6_half(al,bl,cl,dl,el,fl);
            aie_vint16_t hi0=filter6_half(ah,bh,ch,dh,eh,fh);
            store_hpel16(lo0,hi0,dst+y*16);
            v=_aie128_lavb((void *)(row+6*src_stride),0);
            aie_vint16_t gl=(aie_vint16_t)_aie128_extubl(v);
            aie_vint16_t gh=(aie_vint16_t)_aie128_extubh(v);
            aie_vint16_t lo1=filter6_half(bl,cl,dl,el,fl,gl);
            aie_vint16_t hi1=filter6_half(bh,ch,dh,eh,fh,gh);
            store_hpel16(lo1,hi1,dst+(y+1)*16);
            al=cl;bl=dl;cl=el;dl=fl;el=gl;
            ah=ch;bh=dh;ch=eh;dh=fh;eh=gh;
            row+=2*src_stride;
        }
#else
        y=0;
#endif
        for (;y<16;y++) {
            v=_aie128_lavb((void *)(row+5*src_stride),0);
            aie_vint16_t fl=(aie_vint16_t)_aie128_extubl(v);
            aie_vint16_t fh=(aie_vint16_t)_aie128_extubh(v);
            aie_vint16_t lo=filter6_half(al,bl,cl,dl,el,fl);
            aie_vint16_t hi=filter6_half(ah,bh,ch,dh,eh,fh);
            store_hpel16(lo,hi,dst+y*16);
            al=bl;bl=cl;cl=dl;dl=el;el=fl;
            ah=bh;bh=ch;ch=dh;dh=eh;eh=fh;
            row+=src_stride;
        }
    }
}

static void hpel_vertical(const uint8_t *src, int src_stride, uint8_t *dst,
                          int width, int height,
                          int y_offset, int x_offset)
{
    int x, y;

    if (width == 16 && height == 16 && !y_offset) {
        minih264_aie128_hpel_vertical16(src+x_offset,src_stride,dst);
        return;
    }
    for (x = 0; x < width; x += 8) {
        const uint8_t *row = src + (y_offset - 2) * src_stride + x_offset + x;
        aie_vint16_t a = load_u8_lo(row);
        aie_vint16_t b = load_u8_lo(row + src_stride);
        aie_vint16_t c = load_u8_lo(row + 2 * src_stride);
        aie_vint16_t d = load_u8_lo(row + 3 * src_stride);
        aie_vint16_t e = load_u8_lo(row + 4 * src_stride);
        for (y = 0; y < height; y++) {
            aie_vint16_t f = load_u8_lo(row + 5 * src_stride);
            aie_vint16_t value = filter6_half(a, b, c, d, e, f);
            value = rounded_half(value,5);
            store_u8x8(value, dst + y * 16 + x);
            a = b; b = c; c = d; d = e; e = f;
            row += src_stride;
        }
    }
}

/* A six-tap filter has unit DC gain. On a vertically invariant support,
 * V is an integer row and D equals H; on horizontally invariant support,
 * H is an integer column and D equals V. Check the ENTIRE 21x21 support,
 * including the five FIR halo pixels, before using these identities.
 * A few scalar samples only reject; they can never accept a block. */
int minih264_aie128_hpel_axis16(const uint8_t *src, int stride,
    uint8_t *horizontal, uint8_t *vertical, uint8_t *diagonal,
    int x_offset, int y_offset)
{
    const uint8_t *p=src-2*stride-2;
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_axis_counts[0]++;
#endif
    int rows=p[0]==p[20*stride] && p[20]==p[20*stride+20] &&
        p[10]==p[10*stride+10];
    int columns=p[0]==p[20] && p[20*stride]==p[20*stride+20] &&
        p[10*stride]==p[10*stride+10];
    if (!(rows|columns)) return 0;
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_axis_counts[1]++;
#endif
    uint32_t bits[4] __attribute__((aligned(16)));
    aie_vuint8_t first=_aie128_lavb((void *)p,0);
    aie_vuint8_t last=_aie128_lavb((void *)(p+5),0);
    if (rows) {
        aie_vuint8_t any={0};
        for (int y=1;y<21;y++) {
            aie_vuint8_t row_first=_aie128_lavb(
                (void *)(p+y*stride),0);
            aie_vuint8_t row_last=_aie128_lavb(
                (void *)(p+y*stride+5),0);
            aie_vuint8_t diff_first=_aie128_xorb(first,row_first);
            aie_vuint8_t diff_last=_aie128_xorb(last,row_last);
            any=_aie128_orb(any,diff_first);
            any=_aie128_orb(any,diff_last);
        }
        _aie128_savw((aie_vuint32_t)any,bits,0);
        rows=!(bits[0]|bits[1]|bits[2]|bits[3]);
    }
    if (rows) {
        aie_vint16_t lo,hi;
        filter6_u8x16(p,&lo,&hi);
        store_u8x8(rounded_half(lo,5),horizontal);
        store_u8x8(rounded_half(hi,5),horizontal+8);
        aie_vuint8_t h=_aie128_lavb(horizontal,0);
        aie_vuint8_t v=_aie128_lavb((void *)(p+2+x_offset),0);
        for (int y=0;y<16;y++) {
            _aie128_savb(h,horizontal+y*16,0);
            _aie128_savb(v,vertical+y*16,0);
            _aie128_savb(h,diagonal+y*16,0);
        }
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
        minih264_aie128_axis_counts[2]++;
#endif
        return 1;
    }
    if (columns) {
        aie_vuint8_t any={0};
        for (int y=0;y<21;y++) {
            uint8_t c=p[y*stride];
            aie_vuint8_t repeated={c,c,c,c,c,c,c,c,c,c,c,c,c,c,c,c};
            aie_vuint8_t row_first=_aie128_lavb(
                (void *)(p+y*stride),0);
            aie_vuint8_t row_last=_aie128_lavb(
                (void *)(p+y*stride+5),0);
            aie_vuint8_t diff_first=_aie128_xorb(repeated,row_first);
            aie_vuint8_t diff_last=_aie128_xorb(repeated,row_last);
            any=_aie128_orb(any,diff_first);
            any=_aie128_orb(any,diff_last);
        }
        _aie128_savw((aie_vuint32_t)any,bits,0);
        if (bits[0]|bits[1]|bits[2]|bits[3]) return 0;
        for (int y=0;y<16;y++) {
            int sum=p[y*stride]+p[(y+5)*stride]
                -5*(p[(y+1)*stride]+p[(y+4)*stride])
                +20*(p[(y+2)*stride]+p[(y+3)*stride]);
            uint8_t c=clip_u8((sum+16)>>5),h=p[(y+2+y_offset)*stride];
            aie_vuint8_t v={c,c,c,c,c,c,c,c,c,c,c,c,c,c,c,c};
            aie_vuint8_t hv={h,h,h,h,h,h,h,h,h,h,h,h,h,h,h,h};
            _aie128_savb(hv,horizontal+y*16,0);
            _aie128_savb(v,vertical+y*16,0);
            _aie128_savb(v,diagonal+y*16,0);
        }
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
        minih264_aie128_axis_counts[3]++;
#endif
        return 2;
    }
    return 0;
}

static inline __attribute__((always_inline)) aie_vint16_t diagonal_half8(
    aie_vint16_t a, aie_vint16_t b, aie_vint16_t c,
    aie_vint16_t d, aie_vint16_t e, aie_vint16_t f)
{
#if IM_SIMD_MINIH264_AIE128_DIAGONAL_HALF
    /* Horizontal raw taps lie in [-2550,10710]. Let O=a+f, I=b+e,
     * C=c+d, T=C-I, U=O-I. The numerator is 16*C+4*T+U.
     * Euclidean split T=4*(T>>2)+(T&3) gives EXACTLY
     * floor((N+512)/16) = C+(T>>2)+((U+512+4*(T&3))>>4).
     * T,U are in [-26520,26520]; the small rounding expression lies
     * in [-26008,27044]. The final /16 value lies in [-13388,29739]
     * (positive/negative FIR weights 1864/840), so every intermediate
     * fits signed halfwords. No saturation or double-rounding shortcut. */
    const aie_vuint16_t three={3,3,3,3,3,3,3,3};
    const aie_vint16_t round={512,512,512,512,512,512,512,512};
    aie_vint16_t outer=_aie128_addh(a,f);
    aie_vint16_t inner=_aie128_addh(b,e);
    aie_vint16_t center=_aie128_addh(c,d);
    aie_vint16_t t=_aie128_subh(center,inner);
    aie_vint16_t u=_aie128_subh(outer,inner);
    aie_vuint16_t t_bits=_aie128_andh((aie_vuint16_t)t,three);
    aie_vint16_t rem_base=(aie_vint16_t)t_bits;
    aie_vint16_t rem=_aie128_sllih(rem_base,2);
    aie_vint16_t rounded_u=_aie128_addh(u,round);
    aie_vint16_t carry_sum=_aie128_addh(rounded_u,rem);
    aie_vint16_t carry=_aie128_sraih(carry_sum,4);
    aie_vint16_t t_half=_aie128_sraih(t,2);
    aie_vint16_t centered=_aie128_addh(center,t_half);
    aie_vint16_t result_sum=_aie128_addh(centered,carry);
    return _aie128_sraih(result_sum,6);
#else
    const aie_vint32_t five={5,5,5,5},twenty={20,20,20,20};
    aie_vint16_t outer=_aie128_addh(a,f);
    aie_vint16_t inner=_aie128_addh(b,e);
    aie_vint16_t center=_aie128_addh(c,d);
    aie_vint32_t outer_lo=_aie128_extshl(outer);
    aie_vint32_t outer_hi=_aie128_extshh(outer);
    aie_vint32_t inner_five_lo=_aie128_wsmulhl(five,inner);
    aie_vint32_t inner_five_hi=_aie128_wsmulhh(five,inner);
    aie_vint32_t center_twenty_lo=_aie128_wsmulhl(twenty,center);
    aie_vint32_t center_twenty_hi=_aie128_wsmulhh(twenty,center);
    aie_vint32_t lo_outer=_aie128_subw(outer_lo,inner_five_lo);
    aie_vint32_t hi_outer=_aie128_subw(outer_hi,inner_five_hi);
    aie_vint32_t lo=_aie128_addw(lo_outer,center_twenty_lo);
    aie_vint32_t hi=_aie128_addw(hi_outer,center_twenty_hi);
    lo=rounded_word(lo,10);
    hi=rounded_word(hi,10);
#if IM_SIMD_MINIH264_AIE128_HPEL_PACK
    /* Tensor-product L1 bound: |raw| <= 52*52*255, hence the rounded
     * result is in [-673,674]. Narrowing to signed halfwords BEFORE byte
     * saturation is exact. No expensive generic byte shuffle is needed. */
    aie_vuint32_t l=(aie_vuint32_t)_aie128_gth((aie_vuint16_t)lo);
    aie_vuint32_t h=(aie_vuint32_t)_aie128_gth((aie_vuint16_t)hi);
    aie_vuint32_t packed=_aie128_gt2w(l,0,l,0);
    packed=_aie128_gt2w(packed,1,h,0);
    return (aie_vint16_t)packed;
#else
    return pack_word_halves((aie_vuint32_t)lo,(aie_vuint32_t)hi);
#endif
#endif
}

static inline __attribute__((always_inline)) void diagonal_store8(
    aie_vint16_t a,aie_vint16_t b,aie_vint16_t c,
    aie_vint16_t d,aie_vint16_t e,aie_vint16_t f,uint8_t *dst)
{
    store_u8x8(diagonal_half8(a,b,c,d,e,f),dst);
}

static inline __attribute__((always_inline)) void hpel_diagonal_store16(
    aie_vint16_t al, aie_vint16_t ah, aie_vint16_t bl, aie_vint16_t bh,
    aie_vint16_t cl, aie_vint16_t ch, aie_vint16_t dl, aie_vint16_t dh,
    aie_vint16_t el, aie_vint16_t eh, aie_vint16_t fl, aie_vint16_t fh,
    uint8_t *horizontal, uint8_t *diagonal, int offset)
{
    /* This helper also handles standalone D generation with no H output. */
    if (horizontal) store_hpel16(offset ? dl:cl,offset ? dh:ch,horizontal);
    diagonal_store8(al,bl,cl,dl,el,fl,diagonal);
    diagonal_store8(ah,bh,ch,dh,eh,fh,diagonal+8);
}

static inline __attribute__((always_inline)) void hpel_pair_store(
    aie_vint16_t al, aie_vint16_t ah, aie_vint16_t bl, aie_vint16_t bh,
    aie_vint16_t cl, aie_vint16_t ch, aie_vint16_t dl, aie_vint16_t dh,
    aie_vint16_t el, aie_vint16_t eh, aie_vint16_t fl, aie_vint16_t fh,
    uint8_t *horizontal, uint8_t *diagonal, int offset)
{
    /* Cached callers always request H; do not add a null check per row. */
    store_hpel16(offset ? dl:cl,offset ? dh:ch,horizontal);
    diagonal_store8(al,bl,cl,dl,el,fl,diagonal);
    diagonal_store8(ah,bh,ch,dh,eh,fh,diagonal+8);
}

/* Carry the unrounded horizontal window directly into the vertical pass.
 * Full-width rows share six byte loads; no 21x16 temporary or second scan.
 * Horizontal predictors consume exactly the same raw row before it slides.
 * Bound pre-allocation scheduling to one row: unrestricted GCC scheduling
 * overlaps the five initial filters and spills 448 bytes of intermediates. */
static __attribute__((noinline,noclone,optimize("no-schedule-insns"))) void hpel_diagonal16_stream(
    const uint8_t *src, int stride, uint8_t *dst, int height,
    uint8_t *horizontal, int horizontal_offset)
{
    aie_vint16_t al,ah,bl,bh,cl,ch,dl,dh,el,eh;
    const uint8_t *row=src-2*stride-2;
    int repeat=0;
    filter6_u8x16(row,&al,&ah); row+=stride;
#define NEXT_FILTER(l,h,pl,ph) do { \
    int repeated=filter6_next_row(row,stride,pl,ph,&l,&h); \
    repeat=repeated ? repeat+1:0; \
    row+=stride; \
} while (0)
    NEXT_FILTER(bl,bh,al,ah);
    NEXT_FILTER(cl,ch,bl,bh);
    NEXT_FILTER(dl,dh,cl,ch);
    NEXT_FILTER(el,eh,dl,dh);
#define STORE_DIAGONAL(a0,a1,b0,b1,c0,c1,d0,d1,e0,e1,f0,f1,n) do { \
    if (IM_SIMD_MINIH264_AIE128_FILTER_REPEAT && repeat>=5) { \
        aie_vint16_t rounded_c0=rounded_half(c0,5); \
        aie_vint16_t rounded_c1=rounded_half(c1,5); \
        aie_vuint8_t value=pack_byte_columns(rounded_c0,rounded_c1); \
        _aie128_savb(value,dst+(n)*16,0); \
        if (horizontal) _aie128_savb(value,horizontal+(n)*16,0); \
    } else hpel_diagonal_store16(a0,a1,b0,b1,c0,c1,d0,d1,e0,e1,f0,f1, \
        horizontal ? horizontal+(n)*16:0,dst+(n)*16,horizontal_offset); \
} while (0)
    int y=0;
#if IM_SIMD_MINIH264_AIE128_FILTER_UNROLL
    for (;y+1<height;y+=2) {
        aie_vint16_t fl,fh,gl,gh;
        NEXT_FILTER(fl,fh,el,eh);
        STORE_DIAGONAL(al,ah,bl,bh,cl,ch,dl,dh,el,eh,fl,fh,y);
        NEXT_FILTER(gl,gh,fl,fh);
        STORE_DIAGONAL(bl,bh,cl,ch,dl,dh,el,eh,fl,fh,gl,gh,y+1);
        al=cl;bl=dl;cl=el;dl=fl;el=gl;
        ah=ch;bh=dh;ch=eh;dh=fh;eh=gh;
    }
#endif
    for (;y<height;y++) {
        aie_vint16_t fl,fh;
        NEXT_FILTER(fl,fh,el,eh);
        STORE_DIAGONAL(al,ah,bl,bh,cl,ch,dl,dh,el,eh,fl,fh,y);
        al=bl;bl=cl;cl=dl;dl=el;el=fl;
        ah=bh;bh=ch;ch=dh;dh=eh;eh=fh;
    }
#undef STORE_DIAGONAL
#undef NEXT_FILTER
}

static void hpel_diagonal(const uint8_t *src, int src_stride, uint8_t *dst,
                          int width, int height, uint8_t *horizontal,
                          int horizontal_offset)
{
    if (width==16 && IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_widen_enabled) &&
        (!horizontal || (unsigned)horizontal_offset<=1)) {
        hpel_diagonal16_stream(src,src_stride,dst,height,horizontal,horizontal_offset);
        return;
    }
    /* The four-lane vertical stage uses 8-halfword loads. Reserve a final
     * vector tail as well; only the low four lanes participate. */
    int16_t tmp_h[21 * 16 + 8] __attribute__((aligned(IM_SIMD_MINIH264_AIE_ALIGN)));
    const aie_vuint8_t pack = (aie_vuint8_t){0,4,8,12,128,128,128,128,
                                            128,128,128,128,128,128,128,128};
    int x, y;

    for (y = 0; y < height + 5; y++) {
        int hy = y - 2 - horizontal_offset;
        if (width == 16) {
            aie_vint16_t lo, hi;
            filter6_u8x16(src + (y - 2)*src_stride - 2, &lo, &hi);
            _aie128_savh((aie_vuint16_t)lo, tmp_h + y*16, 0);
            _aie128_savh((aie_vuint16_t)hi, tmp_h + y*16 + 8, 0);
            if (horizontal && (unsigned)hy < (unsigned)height) {
                store_hpel16(lo,hi,horizontal+hy*16);
            }
            continue;
        }
        for (x = 0; x < width; x += 8) {
            aie_vint16_t value = filter6_u8x8(
                src + (y - 2) * src_stride + x - 2, 1);
            _aie128_savh((aie_vuint16_t)value, tmp_h + y * 16 + x, 0);
            if (horizontal && (unsigned)hy < (unsigned)height)
                store_u8x8(rounded_half(value,5), horizontal + hy*16 + x);
        }
    }
    if (IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_widen_enabled)) {
        const aie_vint32_t five={5,5,5,5},twenty={20,20,20,20};
        for (x=0;x<width;x+=8) {
            const int16_t *row=tmp_h+x;
            aie_vint16_t a=load_s16x8(row),b=load_s16x8(row+16);
            aie_vint16_t c=load_s16x8(row+32),d=load_s16x8(row+48);
            aie_vint16_t e=load_s16x8(row+64);
            for (y=0;y<height;y++) {
                aie_vint16_t f=load_s16x8(row+80);
                /* Horizontal results are in [-2550,10710]. Symmetric
                 * sums fit int16; widen only the products that need it.
                 * Five halfword window registers replace ten word ones. */
                aie_vint16_t outer=_aie128_addh(a,f);
                aie_vint16_t inner=_aie128_addh(b,e);
                aie_vint16_t center=_aie128_addh(c,d);
                aie_vint32_t outer_lo=_aie128_extshl(outer);
                aie_vint32_t outer_hi=_aie128_extshh(outer);
                aie_vint32_t inner_five_lo=_aie128_wsmulhl(five,inner);
                aie_vint32_t inner_five_hi=_aie128_wsmulhh(five,inner);
                aie_vint32_t center_twenty_lo=_aie128_wsmulhl(twenty,center);
                aie_vint32_t center_twenty_hi=_aie128_wsmulhh(twenty,center);
                aie_vint32_t lo_outer=_aie128_subw(
                    outer_lo,inner_five_lo);
                aie_vint32_t hi_outer=_aie128_subw(
                    outer_hi,inner_five_hi);
                aie_vint32_t lo=_aie128_addw(lo_outer,center_twenty_lo);
                aie_vint32_t hi=_aie128_addw(hi_outer,center_twenty_hi);
                lo=rounded_word(lo,10);
                hi=rounded_word(hi,10);
                aie_vuint8_t saturated_lo=(aie_vuint8_t)_aie128_satsuwb(lo);
                aie_vuint8_t bytes=shuffle_bytes(pack,saturated_lo);
                _aie128_saw((aie_vuint32_t)bytes,0,(unsigned int *)(dst+y*16+x),0);
                aie_vuint8_t saturated_hi=(aie_vuint8_t)_aie128_satsuwb(hi);
                bytes=shuffle_bytes(pack,saturated_hi);
                _aie128_saw((aie_vuint32_t)bytes,0,(unsigned int *)(dst+y*16+x+4),0);
                a=b;b=c;c=d;d=e;e=f;
                row+=16;
            }
        }
        return;
    }
    for (x = 0; x < width; x += 8) {
        const int16_t *row = tmp_h + x;
        aie_vint16_t a = load_s16x8(row);
        aie_vint16_t b = load_s16x8(row + 16);
        aie_vint16_t c = load_s16x8(row + 32);
        aie_vint16_t d = load_s16x8(row + 48);
        aie_vint16_t e = load_s16x8(row + 64);
        aie_vint32_t al=_aie128_extshl(a);
        aie_vint32_t ah=_aie128_extshh(a);
        aie_vint32_t bl=_aie128_extshl(b);
        aie_vint32_t bh=_aie128_extshh(b);
        aie_vint32_t cl=_aie128_extshl(c);
        aie_vint32_t ch=_aie128_extshh(c);
        aie_vint32_t dl=_aie128_extshl(d);
        aie_vint32_t dh=_aie128_extshh(d);
        aie_vint32_t el=_aie128_extshl(e);
        aie_vint32_t eh=_aie128_extshh(e);
        for (y = 0; y < height; y++) {
            aie_vint16_t f = load_s16x8(row + 80);
            aie_vint32_t fl=_aie128_extshl(f);
            aie_vint32_t fh=_aie128_extshh(f);
            aie_vint32_t lo = filter6_word(al,bl,cl,dl,el,fl);
            aie_vint32_t hi = filter6_word(ah,bh,ch,dh,eh,fh);
            lo = rounded_word(lo,10);
            hi = rounded_word(hi,10);
            aie_vuint8_t saturated_lo=(aie_vuint8_t)_aie128_satsuwb(lo);
            aie_vuint8_t bytes=shuffle_bytes(pack,saturated_lo);
            _aie128_saw((aie_vuint32_t)bytes, 0,
                       (unsigned int *)(dst + y*16 + x), 0);
            aie_vuint8_t saturated_hi=(aie_vuint8_t)_aie128_satsuwb(hi);
            bytes=shuffle_bytes(pack,saturated_hi);
            _aie128_saw((aie_vuint32_t)bytes, 0,
                       (unsigned int *)(dst + y*16 + x + 4), 0);
            al=bl; bl=cl; cl=dl; dl=el; el=fl;
            ah=bh; bh=ch; ch=dh; dh=eh; eh=fh;
            row += 16;
        }
    }
}

/* src is the integer origin of the diagonal (2,2) candidate. The horizontal
 * candidate is at the same x and either this row or the next row. Share the
 * unrounded six-tap rows; rounding before the vertical pass is not exact. */
void minih264_aie128_hpel_pair(const uint8_t *src, int stride,
    uint8_t *horizontal, uint8_t *diagonal, int width, int height,
    int horizontal_offset)
{
    hpel_diagonal(src, stride, diagonal, width, height, horizontal, horizontal_offset);
}

/* Populate only rows actually needed by the skip predictor. The dominant
 * quarter-horizontal skip previously discarded these unrounded values. */
void minih264_aie128_qpel_seed(const uint8_t *src, int stride, uint8_t *dst,
    int dx, int dy, minih264_aie128_hpel_cache *cache)
{
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_qpel_seed_calls[dx+4*dy]++;
#endif
    cache->count=0;
    if (!IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_hpel_reuse_enabled) || dy || !dx) {
        minih264_aie128_qpel_luma(src,stride,dst,16,16,dx,dy);
        return;
    }
    cache->origin=src; cache->stride=stride;
    aie_vint16_t previous_lo={0},previous_hi={0};
    for (int y=0;y<16;y++) {
        aie_vint16_t lo,hi;
        if (IM_SIMD_MINIH264_AIE128_FILTER_REPEAT && y)
            (void)filter6_next_row(src+y*stride-2,stride,previous_lo,previous_hi,&lo,&hi);
        else filter6_u8x16(src+y*stride-2,&lo,&hi);
        previous_lo=lo; previous_hi=hi;
        _aie128_savh((aie_vuint16_t)lo,cache->rows[y],0);
        _aie128_savh((aie_vuint16_t)hi,cache->rows[y]+8,0);
        store_hpel16(lo,hi,dst+y*16);
    }
    cache->count=16;
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_reuse_counts[0]++;
#endif
    if (dx&1) minih264_aie128_average(dst,src+(dx>>1),stride,dst,16,16);
}

static inline __attribute__((always_inline)) void hpel_cached_row(
    const uint8_t *row, const minih264_aie128_hpel_cache *cache, int index,
    aie_vint16_t *lo, aie_vint16_t *hi)
{
    if ((unsigned)index<(unsigned)cache->count) {
        *lo=load_s16x8(cache->rows[index]);
        *hi=load_s16x8(cache->rows[index]+8);
    } else filter6_u8x16(row-2,lo,hi);
}

static __attribute__((noinline,noclone,optimize("no-schedule-insns"))) void hpel_reuse_stream(
    const uint8_t *src, int stride, uint8_t *horizontal, uint8_t *diagonal,
    int horizontal_offset, const minih264_aie128_hpel_cache *cache, int index)
{
    aie_vint16_t al,ah,bl,bh,cl,ch,dl,dh,el,eh;
    const uint8_t *row=src-2*stride;
    hpel_cached_row(row,cache,index,&al,&ah); row+=stride; index++;
    hpel_cached_row(row,cache,index,&bl,&bh); row+=stride; index++;
    hpel_cached_row(row,cache,index,&cl,&ch); row+=stride; index++;
    hpel_cached_row(row,cache,index,&dl,&dh); row+=stride; index++;
    hpel_cached_row(row,cache,index,&el,&eh); row+=stride; index++;
#if IM_SIMD_MINIH264_AIE128_FILTER_UNROLL
    for (int y=0;y<16;y+=2) {
        aie_vint16_t fl,fh,gl,gh;
        hpel_cached_row(row,cache,index,&fl,&fh); row+=stride; index++;
        hpel_pair_store(al,ah,bl,bh,cl,ch,dl,dh,el,eh,fl,fh,
            horizontal+y*16,diagonal+y*16,horizontal_offset);
        hpel_cached_row(row,cache,index,&gl,&gh); row+=stride; index++;
        hpel_pair_store(bl,bh,cl,ch,dl,dh,el,eh,fl,fh,gl,gh,
            horizontal+(y+1)*16,diagonal+(y+1)*16,horizontal_offset);
        al=cl;bl=dl;cl=el;dl=fl;el=gl;
        ah=ch;bh=dh;ch=eh;dh=fh;eh=gh;
    }
#else
    for (int y=0;y<16;y++) {
        aie_vint16_t fl,fh;
        hpel_cached_row(row,cache,index,&fl,&fh);
        aie_vint16_t hl=horizontal_offset ? dl:cl;
        aie_vint16_t hh=horizontal_offset ? dh:ch;
        store_hpel16(hl,hh,horizontal+y*16);
        diagonal_store8(al,bl,cl,dl,el,fl,diagonal+y*16);
        diagonal_store8(ah,bh,ch,dh,eh,fh,diagonal+y*16+8);
        al=bl;bl=cl;cl=dl;dl=el;el=fl;
        ah=bh;bh=ch;ch=dh;dh=eh;eh=fh;
        row+=stride; index++;
    }
#endif
}

/* Only a one-pixel x shift is accepted. Six scalar taps recover the ONE
 * missing raw column; the other fifteen columns retain their exact cached
 * values. Never round or clip raw samples before the diagonal pass. */
static inline __attribute__((always_inline)) void hpel_shifted_row(
    const uint8_t *row, const minih264_aie128_hpel_cache *cache, int index,
    int shift, aie_vint16_t *lo, aie_vint16_t *hi)
{
    if ((unsigned)index>=(unsigned)cache->count) {
        filter6_u8x16(row-2,lo,hi);
        return;
    }
    const int16_t *raw=cache->rows[index];
    const uint8_t *p=row+(shift>0 ? 13:-2);
    int missing=p[0]+p[5]-5*(p[1]+p[4])+20*(p[2]+p[3]);
    if (shift>0) {
        *lo=load_s16x8(raw+1);
        aie_vuint32_t v=(aie_vuint32_t)_aie128_bshri((aie_vuint8_t)load_s16x8(raw+8),2);
        unsigned pair=(uint16_t)raw[15]|((unsigned)(uint16_t)missing<<16);
        *hi=(aie_vint16_t)_aie128_gshufw(v,(aie_vuint32_t){0xc0,0xc0,0xc0,0},
            (aie_vuint32_t)_aie128_mfcpuw((int32_t)pair),0);
    } else {
        *hi=load_s16x8(raw+7);
        aie_vuint32_t v=(aie_vuint32_t)_aie128_bshli((aie_vuint8_t)load_s16x8(raw),2);
        unsigned pair=(uint16_t)missing|((unsigned)(uint16_t)raw[0]<<16);
        *lo=(aie_vint16_t)_aie128_gshufw(v,(aie_vuint32_t){0,0xc0,0xc0,0xc0},
            (aie_vuint32_t)_aie128_mfcpuw((int32_t)pair),0);
    }
}

static __attribute__((noinline,noclone,optimize("no-schedule-insns"))) void hpel_shifted_stream(
    const uint8_t *src, int stride, uint8_t *horizontal, uint8_t *diagonal,
    int horizontal_offset, const minih264_aie128_hpel_cache *cache, int index, int shift)
{
    aie_vint16_t al,ah,bl,bh,cl,ch,dl,dh,el,eh;
    const uint8_t *row=src-2*stride;
    hpel_shifted_row(row,cache,index,shift,&al,&ah); row+=stride; index++;
    hpel_shifted_row(row,cache,index,shift,&bl,&bh); row+=stride; index++;
    hpel_shifted_row(row,cache,index,shift,&cl,&ch); row+=stride; index++;
    hpel_shifted_row(row,cache,index,shift,&dl,&dh); row+=stride; index++;
    hpel_shifted_row(row,cache,index,shift,&el,&eh); row+=stride; index++;
    for (int y=0;y<16;y++,row+=stride,index++) {
        aie_vint16_t fl,fh;
        hpel_shifted_row(row,cache,index,shift,&fl,&fh);
        store_hpel16(horizontal_offset ? dl:cl,horizontal_offset ? dh:ch,horizontal+y*16);
        diagonal_store8(al,bl,cl,dl,el,fl,diagonal+y*16);
        diagonal_store8(ah,bh,ch,dh,eh,fh,diagonal+y*16+8);
        al=bl;bl=cl;cl=dl;dl=el;el=fl;
        ah=bh;bh=ch;ch=dh;dh=eh;eh=fh;
    }
}

static int hpel_cache_match(const uint8_t *src, int stride,
    const minih264_aie128_hpel_cache *cache, int *rows, int *shift)
{
    if (!cache->count || cache->stride!=stride || stride<=2 ||
        !IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_widen_enabled) ||
        !IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_hpel_reuse_enabled)) return 0;
    intptr_t delta=(intptr_t)src-(intptr_t)cache->origin;
    if (delta < -18*(intptr_t)stride-1 || delta > 17*(intptr_t)stride+1) return 0;
    *rows=(int)(delta/stride); *shift=(int)(delta%stride);
    if (*shift>1) {(*rows)++;*shift-=stride;}
    else if (*shift < -1) {(*rows)--;*shift+=stride;}
    if (*shift && (!IM_SIMD_MINIH264_AIE128_HPEL_SHIFT ||
        !IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_hpel_shift_enabled))) return 0;
    return *rows>=-18 && *rows<=17 && *shift>=-1 && *shift<=1;
}

void minih264_aie128_hpel_pair_reuse(const uint8_t *src, int stride,
    uint8_t *horizontal, uint8_t *diagonal, int horizontal_offset,
    const minih264_aie128_hpel_cache *cache)
{
    int rows,shift;
    if (hpel_cache_match(src,stride,cache,&rows,&shift)) {
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
            int first=rows-2;
            int low=first>0 ? first : 0, high=first+21;
            if (high>cache->count) high=cache->count;
            minih264_aie128_reuse_counts[1]++;
            minih264_aie128_reuse_counts[2]+=high-low;
            minih264_aie128_shift_counts[shift+1]++;
#endif
        if (shift)
            hpel_shifted_stream(src,stride,horizontal,diagonal,horizontal_offset,cache,rows-2,shift);
        else
            hpel_reuse_stream(src,stride,horizontal,diagonal,horizontal_offset,
                cache,rows-2);
        return;
    }
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_reuse_counts[3]++;
    minih264_aie128_shift_counts[3]++;
#endif
    minih264_aie128_hpel_pair(src,stride,horizontal,diagonal,16,16,horizontal_offset);
}

/* Six horizontal loads already include the integer row needed by V.
 * Carry five byte rows to avoid spills. This opt-in trades repeated
 * widening for shared loads; only a target A/B can establish net benefit. */
static __attribute__((noinline,noclone,optimize("no-schedule-insns"))) void hpel_triplet_stream(
    const uint8_t *src, int stride, uint8_t *horizontal, uint8_t *vertical,
    uint8_t *diagonal, int x_offset, int y_offset)
{
    aie_vint16_t al,ah,bl,bh,cl,ch,dl,dh,el,eh;
    aie_vuint8_t a,b,c,d,e;
    const uint8_t *row=src-2*stride-2;
    filter6_u8x16_raw(row,&al,&ah,&a,x_offset); row+=stride;
    filter6_u8x16_raw(row,&bl,&bh,&b,x_offset); row+=stride;
    filter6_u8x16_raw(row,&cl,&ch,&c,x_offset); row+=stride;
    filter6_u8x16_raw(row,&dl,&dh,&d,x_offset); row+=stride;
    filter6_u8x16_raw(row,&el,&eh,&e,x_offset); row+=stride;
    for (int y=0;y<16;y++,row+=stride) {
        aie_vint16_t fl,fh;
        aie_vuint8_t f;
        filter6_u8x16_raw(row,&fl,&fh,&f,x_offset);
        store_hpel16(y_offset ? dl:cl,y_offset ? dh:ch,horizontal+y*16);
        diagonal_store8(al,bl,cl,dl,el,fl,diagonal+y*16);
        diagonal_store8(ah,bh,ch,dh,eh,fh,diagonal+y*16+8);
        al=bl;bl=cl;cl=dl;dl=el;el=fl;
        ah=bh;bh=ch;ch=dh;dh=eh;eh=fh;
        aie_vint16_t al_v=(aie_vint16_t)_aie128_extubl(a);
        aie_vint16_t bl_v=(aie_vint16_t)_aie128_extubl(b);
        aie_vint16_t cl_v=(aie_vint16_t)_aie128_extubl(c);
        aie_vint16_t dl_v=(aie_vint16_t)_aie128_extubl(d);
        aie_vint16_t el_v=(aie_vint16_t)_aie128_extubl(e);
        aie_vint16_t fl_v=(aie_vint16_t)_aie128_extubl(f);
        aie_vint16_t vl=filter6_half(al_v,bl_v,cl_v,dl_v,el_v,fl_v);
        aie_vint16_t ah_v=(aie_vint16_t)_aie128_extubh(a);
        aie_vint16_t bh_v=(aie_vint16_t)_aie128_extubh(b);
        aie_vint16_t ch_v=(aie_vint16_t)_aie128_extubh(c);
        aie_vint16_t dh_v=(aie_vint16_t)_aie128_extubh(d);
        aie_vint16_t eh_v=(aie_vint16_t)_aie128_extubh(e);
        aie_vint16_t fh_v=(aie_vint16_t)_aie128_extubh(f);
        aie_vint16_t vh=filter6_half(ah_v,bh_v,ch_v,dh_v,eh_v,fh_v);
        store_hpel16(vl,vh,vertical+y*16);
        a=b;b=c;c=d;d=e;e=f;
    }
}

void minih264_aie128_hpel_triplet(const uint8_t *src, int stride,
    uint8_t *horizontal, uint8_t *vertical, uint8_t *diagonal,
    int x_offset, int y_offset, const minih264_aie128_hpel_cache *cache)
{
    int rows,shift;
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_triplet_counts[0]++;
#endif
    if (hpel_cache_match(src,stride,cache,&rows,&shift)) {
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
            minih264_aie128_triplet_counts[1]++;
#endif
            minih264_aie128_hpel_pair_reuse(src,stride,horizontal,diagonal,y_offset,cache);
            hpel_vertical(src,stride,vertical,16,16,0,x_offset);
            return;
    }
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_triplet_counts[2]++;
#endif
    hpel_triplet_stream(src,stride,horizontal,vertical,diagonal,x_offset,y_offset);
}

/* Same five-row live window, but each new row is two loads from the
 * immutable frame plane, not six byte loads plus horizontal arithmetic.
 * No per-row cache lookup, division, temporary plane or runtime dispatch. */
static __attribute__((noinline,noclone,optimize("no-schedule-insns"))) void hpel_frame_stream(
    const int16_t *row, int pitch, uint8_t *horizontal, uint8_t *diagonal,
    int horizontal_offset)
{
    aie_vint16_t al=load_s16x8(row),ah=load_s16x8(row+8); row+=pitch;
    aie_vint16_t bl=load_s16x8(row),bh=load_s16x8(row+8); row+=pitch;
    aie_vint16_t cl=load_s16x8(row),ch=load_s16x8(row+8); row+=pitch;
    aie_vint16_t dl=load_s16x8(row),dh=load_s16x8(row+8); row+=pitch;
    aie_vint16_t el=load_s16x8(row),eh=load_s16x8(row+8); row+=pitch;
    for (int y=0;y<16;y++,row+=pitch) {
        aie_vint16_t fl=load_s16x8(row),fh=load_s16x8(row+8);
        store_hpel16(horizontal_offset ? dl:cl,horizontal_offset ? dh:ch,horizontal+y*16);
        diagonal_store8(al,bl,cl,dl,el,fl,diagonal+y*16);
        diagonal_store8(ah,bh,ch,dh,eh,fh,diagonal+y*16+8);
        al=bl;bl=cl;cl=dl;dl=el;el=fl;
        ah=bh;bh=ch;ch=dh;dh=eh;eh=fh;
    }
}

int minih264_aie128_hpel_pair_frame(const uint8_t *src, int stride,
    uint8_t *horizontal, uint8_t *diagonal, int horizontal_offset,
    const minih264_aie128_frame_hpel *cache)
{
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_frame_counts[2]++;
#endif
    if ((unsigned)horizontal_offset>1) return 0;
    const int16_t *row=frame_hpel_lookup(cache,src-2*stride,stride,21);
    if (!row) return 0;
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_frame_counts[3]++;
#endif
    hpel_frame_stream(row,cache->pitch,horizontal,diagonal,horizontal_offset);
    return 1;
}

static inline aie_vuint8_t average_bytes(aie_vuint8_t a, aie_vuint8_t b)
{
    aie_vuint8_t either=_aie128_orb(a,b);
    aie_vuint8_t changed=_aie128_xorb(a,b);
    aie_vuint8_t half=_aie128_srlib(changed,1);
    return (aie_vuint8_t)_aie128_subb((aie_vint8_t)either,
        (aie_vint8_t)half);
}

static inline aie_vuint8_t pack_u8x16(aie_vint16_t lo, aie_vint16_t hi)
{
    aie_vuint8_t saturated_lo=(aie_vuint8_t)_aie128_satsuhb(lo);
    aie_vuint8_t saturated_hi=(aie_vuint8_t)_aie128_satsuhb(hi);
    aie_vuint8_t gathered_lo=_aie128_gtb(saturated_lo);
    aie_vuint8_t gathered_hi_bytes=_aie128_gtb(saturated_hi);
    aie_vuint32_t l=(aie_vuint32_t)gathered_lo;
    aie_vuint32_t gathered_hi=(aie_vuint32_t)gathered_hi_bytes;
    aie_vuint32_t packed=_aie128_gt2w(l,0,l,0);
    return (aie_vuint8_t)_aie128_gt2w(packed,1,gathered_hi,0);
}

/* The old path writes a half-pel block, scans it again for quarter-pel
 * averaging, then scans it a third time for SAD. Keep the rounded row in
 * registers through averaging/scoring and write only the final predictor.
 * Raw cache rows remain unrounded, for the later diagonal search. */
#if IM_SIMD_MINIH264_AIE128_VERTICAL_FUSED
static __attribute__((noinline,noclone,optimize("no-schedule-insns"))) int qpel_vertical_seed_sad(
    const uint8_t *src,int stride,uint8_t *dst,int dy,
    minih264_aie128_hpel_cache *cache,const uint8_t *input,int sad[4])
{
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_r49_vertical++;
#endif
    aie_vuint16_t left={0},right={0};
    cache->count=0;
    const uint8_t *row=src-2*stride;
    aie_vuint8_t v=_aie128_lavb((void *)row,0);
    aie_vint16_t al=(aie_vint16_t)_aie128_extubl(v);
    aie_vint16_t ah=(aie_vint16_t)_aie128_extubh(v);
    v=_aie128_lavb((void *)(row+stride),0);
    aie_vint16_t bl=(aie_vint16_t)_aie128_extubl(v);
    aie_vint16_t bh=(aie_vint16_t)_aie128_extubh(v);
    v=_aie128_lavb((void *)(row+2*stride),0);
    aie_vint16_t cl=(aie_vint16_t)_aie128_extubl(v);
    aie_vint16_t ch=(aie_vint16_t)_aie128_extubh(v);
    v=_aie128_lavb((void *)(row+3*stride),0);
    aie_vint16_t dl=(aie_vint16_t)_aie128_extubl(v);
    aie_vint16_t dh=(aie_vint16_t)_aie128_extubh(v);
    v=_aie128_lavb((void *)(row+4*stride),0);
    aie_vint16_t el=(aie_vint16_t)_aie128_extubl(v);
    aie_vint16_t eh=(aie_vint16_t)_aie128_extubh(v);
    const uint8_t *full=src+((dy+1)>>2)*stride;
#define VERTICAL_ROW(a0,a1,b0,b1,c0,c1,d0,d1,e0,e1,f0,f1,n) do { \
        aie_vint16_t raw0=filter6_half(a0,b0,c0,d0,e0,f0); \
        aie_vint16_t raw1=filter6_half(a1,b1,c1,d1,e1,f1); \
        aie_vint16_t rounded0=rounded_half(raw0,5); \
        aie_vint16_t rounded1=rounded_half(raw1,5); \
        aie_vuint8_t prediction=pack_u8x16(rounded0,rounded1); \
        if (dy&1) prediction=average_bytes(prediction, \
            _aie128_lavb((void *)(full+(n)*stride),0)); \
        _aie128_savb(prediction,dst+(n)*16,0); \
        aie_vuint8_t target=_aie128_lavb((void *)(input+(n)*16),0); \
        aie_vuint8_t diff=(aie_vuint8_t)_aie128_subb( \
            (aie_vint8_t)_aie128_maxub(prediction,target), \
            (aie_vint8_t)_aie128_minub(prediction,target)); \
        left=_aie128_waddubl(left,diff);right=_aie128_waddubh(right,diff); \
        if ((n)==7) { \
            sad[0]=(int)sum_u16x8((aie_vint16_t)left); \
            sad[1]=(int)sum_u16x8((aie_vint16_t)right); \
            left=right=(aie_vuint16_t){0}; \
        } \
    } while (0)
    for (int y=0;y<16;y+=2) {
        aie_vint16_t fl,fh,gl,gh;
        v=_aie128_lavb((void *)(row+5*stride),0);
        fl=(aie_vint16_t)_aie128_extubl(v);
        fh=(aie_vint16_t)_aie128_extubh(v);
        VERTICAL_ROW(al,ah,bl,bh,cl,ch,dl,dh,el,eh,fl,fh,y);
        v=_aie128_lavb((void *)(row+6*stride),0);
        gl=(aie_vint16_t)_aie128_extubl(v);
        gh=(aie_vint16_t)_aie128_extubh(v);
        VERTICAL_ROW(bl,bh,cl,ch,dl,dh,el,eh,fl,fh,gl,gh,y+1);
        al=cl;bl=dl;cl=el;dl=fl;el=gl;
        ah=ch;bh=dh;ch=eh;dh=fh;eh=gh;
        row+=2*stride;
    }
#undef VERTICAL_ROW
    sad[2]=(int)sum_u16x8((aie_vint16_t)left);
    sad[3]=(int)sum_u16x8((aie_vint16_t)right);
    return sad[0]+sad[1]+sad[2]+sad[3];
}
#endif

static inline __attribute__((always_inline)) int qpel_seed_sad_core(const uint8_t *src, int stride, uint8_t *dst,
    int dx, int dy, minih264_aie128_hpel_cache *cache,
    const uint8_t *input, int sad[4],const minih264_aie128_row_runs *map)
{
    if (!IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_skip_fused_enabled) ||
        !IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_hpel_reuse_enabled)) {
        minih264_aie128_qpel_seed(src,stride,dst,dx,dy,cache);
        return minih264_aie128_sad_mb_8x8(dst,16,input,sad);
    }
#if IM_SIMD_MINIH264_AIE128_VERTICAL_FUSED
    if (!dx && dy)
        return qpel_vertical_seed_sad(src,stride,dst,dy,cache,input,sad);
#endif
    if (dy || !dx) {
        minih264_aie128_qpel_seed(src,stride,dst,dx,dy,cache);
        return minih264_aie128_sad_mb_8x8(dst,16,input,sad);
    }
    aie_vuint16_t left={0},right={0};
    cache->count=0;cache->origin=src;cache->stride=stride;
    uint8_t runs[16];
    MINIH264_ROW_RUNS_QUERY(map,src-2,stride,21,16,runs);
    aie_vint16_t previous_lo={0},previous_hi={0};
    aie_vuint8_t prediction={0};
    for (int y=0;y<16;y++) {
        const uint8_t *row=src+y*stride;
        aie_vint16_t lo,hi;
        int repeated=0;
        if (map && y && runs[y]) {
            lo=previous_lo;hi=previous_hi;repeated=1;
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
            minih264_aie128_r46_runs[3]++;
#endif
        } else if (IM_SIMD_MINIH264_AIE128_FILTER_REPEAT && y)
            repeated=filter6_next_row(row-2,stride,previous_lo,previous_hi,&lo,&hi);
        else filter6_u8x16(row-2,&lo,&hi);
        previous_lo=lo; previous_hi=hi;
        _aie128_savh((aie_vuint16_t)lo,cache->rows[y],0);
        _aie128_savh((aie_vuint16_t)hi,cache->rows[y]+8,0);
        /* Equal 21-byte supports include the integer pixels averaged
         * into quarter-pel predictors. Reuse the rounded predictor too,
         * but always evaluate this row's independent input SAD. */
        if (!repeated) {
        aie_vint16_t rounded_lo=rounded_half(lo,5);
        aie_vint16_t rounded_hi=rounded_half(hi,5);
        prediction=pack_u8x16(rounded_lo,rounded_hi);
        if (dx&1)
            prediction=average_bytes(prediction,_aie128_lavb((void *)(row+(dx>>1)),0));
        }
        _aie128_savb(prediction,dst+y*16,0);
        aie_vuint8_t target=_aie128_lavb((void *)(input+y*16),0);
        aie_vuint8_t diff=(aie_vuint8_t)_aie128_subb(
            (aie_vint8_t)_aie128_maxub(prediction,target),
            (aie_vint8_t)_aie128_minub(prediction,target));
        left=_aie128_waddubl(left,diff);
        right=_aie128_waddubh(right,diff);
        if (y==7) {
            sad[0]=(int)sum_u16x8((aie_vint16_t)left);
            sad[1]=(int)sum_u16x8((aie_vint16_t)right);
            left=right=(aie_vuint16_t){0};
        }
    }
    sad[2]=(int)sum_u16x8((aie_vint16_t)left);
    sad[3]=(int)sum_u16x8((aie_vint16_t)right);
    cache->count=16;
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_reuse_counts[0]++;
#endif
    return sad[0]+sad[1]+sad[2]+sad[3];
}

int minih264_aie128_qpel_seed_sad(const uint8_t *src,int stride,uint8_t *dst,
    int dx,int dy,minih264_aie128_hpel_cache *cache,const uint8_t *input,int sad[4])
{
    return qpel_seed_sad_core(src,stride,dst,dx,dy,cache,input,sad,0);
}

#if IM_SIMD_MINIH264_AIE128_ROW_RUNS
int minih264_aie128_qpel_seed_runs_sad(const uint8_t *src,int stride,uint8_t *dst,
    int dx,int dy,minih264_aie128_hpel_cache *cache,const uint8_t *input,int sad[4],
    const minih264_aie128_row_runs *map)
{
    if (!minih264_aie128_row_runs_enabled || !map || !map->origin)
        return minih264_aie128_qpel_seed_sad(src,stride,dst,dx,dy,cache,input,sad);
    return qpel_seed_sad_core(src,stride,dst,dx,dy,cache,input,sad,map);
}
#endif

int minih264_aie128_qpel_seed_frame_sad(const uint8_t *src, int stride,
    uint8_t *dst, int dx, int dy, minih264_aie128_hpel_cache *mb_cache,
    const uint8_t *input, int sad[4], const minih264_aie128_frame_hpel *cache)
{
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_frame_counts[4]++;
#endif
    const int16_t *row=0;
    if (!dy && dx && IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_skip_fused_enabled))
        row=frame_hpel_lookup(cache,src,stride,16);
    if (!row) return minih264_aie128_qpel_seed_sad(src,stride,dst,dx,dy,
        mb_cache,input,sad);
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_frame_counts[5]++;
#endif
    aie_vuint16_t left={0},right={0};
    /* No private 512-byte copy: the later search reads the same frame plane. */
    mb_cache->count=0;
    for (int y=0;y<16;y++,row+=cache->pitch) {
        aie_vint16_t raw0=load_s16x8(row);
        aie_vint16_t raw1=load_s16x8(row+8);
        aie_vint16_t rounded0=rounded_half(raw0,5);
        aie_vint16_t rounded1=rounded_half(raw1,5);
        aie_vuint8_t prediction=pack_u8x16(rounded0,rounded1);
        if (dx&1) prediction=average_bytes(prediction,
            _aie128_lavb((void *)(src+y*stride+(dx>>1)),0));
        _aie128_savb(prediction,dst+y*16,0);
        aie_vuint8_t target=_aie128_lavb((void *)(input+y*16),0);
        aie_vuint8_t diff=(aie_vuint8_t)_aie128_subb(
            (aie_vint8_t)_aie128_maxub(prediction,target),
            (aie_vint8_t)_aie128_minub(prediction,target));
        left=_aie128_waddubl(left,diff); right=_aie128_waddubh(right,diff);
        if (y==7) {
            sad[0]=(int)sum_u16x8((aie_vint16_t)left);
            sad[1]=(int)sum_u16x8((aie_vint16_t)right);
            left=right=(aie_vuint16_t){0};
        }
    }
    sad[2]=(int)sum_u16x8((aie_vint16_t)left);
    sad[3]=(int)sum_u16x8((aie_vint16_t)right);
    return sad[0]+sad[1]+sad[2]+sad[3];
}

static inline aie_vint16_t sad_accumulate_row(aie_vint16_t sum,
    aie_vuint8_t prediction, aie_vuint8_t input)
{
    aie_vuint8_t hi=_aie128_maxub(prediction,input);
    aie_vuint8_t lo=_aie128_minub(prediction,input);
    aie_vuint8_t diff=(aie_vuint8_t)_aie128_subb(
        (aie_vint8_t)hi,(aie_vint8_t)lo);
    /* Combine both halves before accumulating: one live vector per
     * candidate, each lane <= 2*16*255. No SUM instruction or saturation. */
    aie_vuint16_t accumulated=_aie128_waddubl((aie_vuint16_t)sum,diff);
    return (aie_vint16_t)_aie128_waddubh(accumulated,diff);
}

void minih264_aie128_hpel_horizontal_reuse(const uint8_t *src, int stride,
    uint8_t *horizontal, const minih264_aie128_hpel_cache *cache,
    minih264_aie128_hpel_cache *raw)
{
    int rows,shift;
    int match=hpel_cache_match(src,stride,cache,&rows,&shift);
    raw->origin=src;raw->stride=stride;raw->count=16;
    for (int y=0;y<16;y++) {
        aie_vint16_t lo,hi;
        if (!match) filter6_u8x16(src+y*stride-2,&lo,&hi);
        else if (shift) hpel_shifted_row(src+y*stride,cache,rows+y,shift,&lo,&hi);
        else hpel_cached_row(src+y*stride,cache,rows+y,&lo,&hi);
        /* D must consume the unrounded taps, not regenerate H on a skip
         * cache miss. This search-local cache is independent of skip's. */
        _aie128_savh((aie_vuint16_t)lo,raw->rows[y],0);
        _aie128_savh((aie_vuint16_t)hi,raw->rows[y]+8,0);
        store_hpel16(lo,hi,horizontal+y*16);
    }
}

void minih264_aie128_fractional_sad5(const uint8_t *integer,
    const uint8_t *primary, const uint8_t *secondary, const uint8_t *input,
    int sad[5])
{
    aie_vint16_t s0={0},s1={0},s2={0},s3={0},s4={0};
    for (int y=0;y<16;y++) {
        aie_vuint8_t vi=_aie128_lavb((void *)(integer+y*16),0);
        aie_vuint8_t vp=_aie128_lavb((void *)(primary+y*16),0);
        aie_vuint8_t vs=_aie128_lavb((void *)(secondary+y*16),0);
        aie_vuint8_t target=_aie128_lavb((void *)(input+y*16),0);
        s0=sad_accumulate_row(s0,vp,target);
        aie_vuint8_t average_ip=average_bytes(vi,vp);
        s1=sad_accumulate_row(s1,average_ip,target);
        s2=sad_accumulate_row(s2,vs,target);
        aie_vuint8_t average_is=average_bytes(vi,vs);
        s3=sad_accumulate_row(s3,average_is,target);
        aie_vuint8_t average_ps=average_bytes(vp,vs);
        s4=sad_accumulate_row(s4,average_ps,target);
    }
    sad[0]=sum_u16x8(s0);sad[1]=sum_u16x8(s1);sad[2]=sum_u16x8(s2);
    sad[3]=sum_u16x8(s3);sad[4]=sum_u16x8(s4);
}

/* Read only the exact 21x21 support. Cache entries remain immutable and
 * unrounded. Both live candidates must lose before a prefix is discarded;
 * their partial scores are never inserted in the integer direction cache. */
static inline __attribute__((always_inline)) int diagonal_limit_core(
    const uint8_t *src,int stride,uint8_t *diagonal,const uint8_t *primary,
    const uint8_t *input,const minih264_aie128_hpel_cache *cache,
    int index,int shift,int mode,int dlimit,int alimit,int sad[2])
{
    aie_vint16_t al,ah,bl,bh,cl,ch,dl,dh,el,eh;
    aie_vint16_t ds={0},as={0};
    const uint8_t *row=src-2*stride;
#define READ_LAZY_ROW(l,h) do { \
    if (mode==2) filter6_u8x16(row-2,&(l),&(h)); \
    else if (mode==1) hpel_shifted_row(row,cache,index,shift,&(l),&(h)); \
    else hpel_cached_row(row,cache,index,&(l),&(h)); \
    row+=stride;index++; \
} while (0)
    READ_LAZY_ROW(al,ah);READ_LAZY_ROW(bl,bh);READ_LAZY_ROW(cl,ch);
    READ_LAZY_ROW(dl,dh);READ_LAZY_ROW(el,eh);
    for(int y=0;y<16;y++) {
        aie_vint16_t fl,fh;
        READ_LAZY_ROW(fl,fh);
        diagonal_store8(al,bl,cl,dl,el,fl,diagonal+y*16);
        diagonal_store8(ah,bh,ch,dh,eh,fh,diagonal+y*16+8);
        aie_vuint8_t prediction=_aie128_lavb((void *)(diagonal+y*16),0);
        aie_vuint8_t target=_aie128_lavb((void *)(input+y*16),0);
        ds=sad_accumulate_row(ds,prediction,target);
        aie_vuint8_t primary_row=_aie128_lavb(
            (void *)(primary+y*16),0);
        aie_vuint8_t average_ps=average_bytes(prediction,primary_row);
        as=sad_accumulate_row(as,average_ps,target);
        if ((y&3)==3) {
            sad[0]=sum_u16x8(ds);sad[1]=sum_u16x8(as);
            if (sad[0]>=dlimit && sad[1]>=alimit) {
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
                minih264_aie128_lazy_counts[1]+=y<15;
                minih264_aie128_lazy_counts[2]+=y+1;
#endif
                return 0;
            }
        }
        al=bl;bl=cl;cl=dl;dl=el;el=fl;
        ah=bh;bh=ch;ch=dh;dh=eh;eh=fh;
    }
#undef READ_LAZY_ROW
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_lazy_counts[2]+=16;
#endif
    return 1;
}

__attribute__((noinline,noclone,optimize("no-schedule-insns")))
int minih264_aie128_diagonal_limit(const uint8_t *src,int stride,
    uint8_t *diagonal,const uint8_t *primary,const uint8_t *input,
    const minih264_aie128_hpel_cache *cache,int dlimit,int alimit,int sad[2])
{
    int rows,shift;
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_lazy_counts[0]++;
#endif
    if (dlimit<=0 && alimit<=0) {
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
        minih264_aie128_lazy_counts[1]++;
#endif
        return 0;
    }
    if (hpel_cache_match(src,stride,cache,&rows,&shift)) {
        if (shift) return diagonal_limit_core(src,stride,diagonal,primary,
            input,cache,rows-2,shift,1,dlimit,alimit,sad);
        return diagonal_limit_core(src,stride,diagonal,primary,
            input,cache,rows-2,0,0,dlimit,alimit,sad);
    }
    return diagonal_limit_core(src,stride,diagonal,primary,
        input,cache,0,0,2,dlimit,alimit,sad);
}

void minih264_aie128_fractional_sad16(const uint8_t *integer,
    const uint8_t *primary, const uint8_t *secondary, const uint8_t *diagonal,
    const uint8_t *input, int sad[7])
{
    aie_vint16_t s0={0},s1={0},s2={0},s3={0},s4={0},s5={0},s6={0};
#if IM_SIMD_MINIH264_AIE128_SCORE2
    /* Two rows retain the original load/accumulate order while halving
     * loop-control and row-address updates on the dominant full-MB score. */
    for (int y=0;y<16;y+=2) {
#define SCORE_ROW(n) do { \
        aie_vuint8_t vi=_aie128_lavb((void *)(integer+(n)*16),0); \
        aie_vuint8_t vp=_aie128_lavb((void *)(primary+(n)*16),0); \
        aie_vuint8_t vs=_aie128_lavb((void *)(secondary+(n)*16),0); \
        aie_vuint8_t vd=_aie128_lavb((void *)(diagonal+(n)*16),0); \
        aie_vuint8_t target=_aie128_lavb((void *)(input+(n)*16),0); \
        s0=sad_accumulate_row(s0,vp,target); \
        aie_vuint8_t average_ip=average_bytes(vi,vp); \
        s1=sad_accumulate_row(s1,average_ip,target); \
        s2=sad_accumulate_row(s2,vs,target); \
        aie_vuint8_t average_is=average_bytes(vi,vs); \
        s3=sad_accumulate_row(s3,average_is,target); \
        aie_vuint8_t average_ps=average_bytes(vp,vs); \
        s4=sad_accumulate_row(s4,average_ps,target); \
        s5=sad_accumulate_row(s5,vd,target); \
        aie_vuint8_t average_dp=average_bytes(vd,vp); \
        s6=sad_accumulate_row(s6,average_dp,target); \
    } while (0)
        SCORE_ROW(y);
        SCORE_ROW(y+1);
#undef SCORE_ROW
    }
#else
    for (int y=0;y<16;y++) {
        aie_vuint8_t vi=_aie128_lavb((void *)(integer+y*16),0);
        aie_vuint8_t vp=_aie128_lavb((void *)(primary+y*16),0);
        aie_vuint8_t vs=_aie128_lavb((void *)(secondary+y*16),0);
        aie_vuint8_t vd=_aie128_lavb((void *)(diagonal+y*16),0);
        aie_vuint8_t target=_aie128_lavb((void *)(input+y*16),0);
        s0=sad_accumulate_row(s0,vp,target);
        aie_vuint8_t average_ip=average_bytes(vi,vp);
        s1=sad_accumulate_row(s1,average_ip,target);
        s2=sad_accumulate_row(s2,vs,target);
        aie_vuint8_t average_is=average_bytes(vi,vs);
        s3=sad_accumulate_row(s3,average_is,target);
        aie_vuint8_t average_ps=average_bytes(vp,vs);
        s4=sad_accumulate_row(s4,average_ps,target);
        s5=sad_accumulate_row(s5,vd,target);
        aie_vuint8_t average_dp=average_bytes(vd,vp);
        s6=sad_accumulate_row(s6,average_dp,target);
    }
#endif
    sad[0]=sum_u16x8(s0); sad[1]=sum_u16x8(s1);
    sad[2]=sum_u16x8(s2); sad[3]=sum_u16x8(s3);
    sad[4]=sum_u16x8(s4); sad[5]=sum_u16x8(s5);
    sad[6]=sum_u16x8(s6);
}

/* Score all seven candidates while H/D rows are still live. Only the V,
 * input and integer rows are loaded here: H and D are never written then
 * reloaded for scoring. Three complete predictors remain available for
 * the original winner-only materialization and strict tie decisions. */
static inline __attribute__((always_inline)) void fractional_runs_core(
    const uint8_t *src,int stride,const uint8_t *integer,const uint8_t *input,
    uint8_t *horizontal,const uint8_t *vertical,uint8_t *diagonal,
    int primary_x,int y_offset,int source_x,int source_y,
    const minih264_aie128_hpel_cache *cache,int sad[7],
    const minih264_aie128_row_runs *map)
{
    uint8_t runs[21];
    MINIH264_ROW_RUNS_QUERY(map,src-2*stride-2,stride,21,21,runs);
    int rows=0,shift=0,mode=2;
#if IM_SIMD_MINIH264_AIE128_HPEL_COORD_MATCH
    {
        if (cache->count && cache->stride==stride && stride>2 &&
            IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_widen_enabled) &&
            IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_hpel_reuse_enabled)) {
            int row=source_y-cache->source_y;
            int col=source_x-cache->source_x;
            if (row>=-18 && row<=17 && col>=-1 && col<=1 &&
                (!col || (IM_SIMD_MINIH264_AIE128_HPEL_SHIFT &&
                          IM_SIMD_MINIH264_AIE128_TARGET_TRUE(minih264_aie128_hpel_shift_enabled)))) {
                rows=row;shift=col;mode=shift ? 1:0;
            }
        }
    }
#else
    if (hpel_cache_match(src,stride,cache,&rows,&shift))
        mode=shift ? 1:0;
#endif
    int index=rows-2;
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_r44_counts[0]++;
    minih264_aie128_r44_counts[mode+1]++;
#endif
    aie_vint16_t al,ah,bl,bh,cl,ch,dl,dh,el,eh;
    aie_vint16_t s0={0},s1={0},s2={0},s3={0},s4={0},s5={0},s6={0};
    aie_vint16_t previous_lo={0},previous_hi={0};
    int nrow=0;
    const uint8_t *row=src-2*stride;
#define FUSED_LOAD(l,h) do { \
    if (map && nrow && runs[nrow]) { l=previous_lo;h=previous_hi; \
        RUNS_FILTER_HIT(mode==2 || (unsigned)index>=(unsigned)cache->count); \
    } else if (mode==0) hpel_cached_row(row,cache,index,&l,&h); \
    else if (mode==1) hpel_shifted_row(row,cache,index,shift,&l,&h); \
    else filter6_u8x16(row-2,&l,&h); \
    previous_lo=l;previous_hi=h;row+=stride;index++;nrow++; \
} while (0)
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
#define RUNS_FILTER_HIT(filtered) do {minih264_aie128_r46_runs[2]++; \
    minih264_aie128_r46_runs[5]+=(filtered);} while (0)
#define RUNS_DIAGONAL_HIT() (minih264_aie128_r46_runs[4]++)
#else
#define RUNS_FILTER_HIT(filtered) ((void)0)
#define RUNS_DIAGONAL_HIT() ((void)0)
#endif
    FUSED_LOAD(al,ah);FUSED_LOAD(bl,bh);FUSED_LOAD(cl,ch);
    FUSED_LOAD(dl,dh);FUSED_LOAD(el,eh);
#define FUSED_SCORE(a0,a1,b0,b1,c0,c1,d0,d1,e0,e1,f0,f1,n) do { \
        aie_vint16_t raw_h0=y_offset ? d0:c0; \
        aie_vint16_t raw_h1=y_offset ? d1:c1; \
        aie_vint16_t rounded_h0=rounded_half(raw_h0,5); \
        aie_vint16_t rounded_h1=rounded_half(raw_h1,5); \
        aie_vuint8_t hv=pack_u8x16(rounded_h0,rounded_h1); \
        int flat=map && runs[(n)+5]>=5; \
        aie_vuint8_t dv; \
        if (flat) {dv=hv;RUNS_DIAGONAL_HIT();} \
        else { \
            aie_vint16_t diagonal0=diagonal_half8(a0,b0,c0,d0,e0,f0); \
            aie_vint16_t diagonal1=diagonal_half8(a1,b1,c1,d1,e1,f1); \
            dv=pack_u8x16(diagonal0,diagonal1); \
        } \
        _aie128_savb(hv,horizontal+(n)*16,0); \
        _aie128_savb(dv,diagonal+(n)*16,0); \
        aie_vuint8_t vv=_aie128_lavb((void *)(vertical+(n)*16),0); \
        aie_vuint8_t pv=primary_x ? hv:vv,sv=primary_x ? vv:hv; \
        aie_vuint8_t vi=_aie128_lavb((void *)(integer+(n)*16),0); \
        aie_vuint8_t target=_aie128_lavb((void *)(input+(n)*16),0); \
        if (flat) { \
            aie_vint16_t hs=sad_accumulate_row((aie_vint16_t){0},hv,target); \
            s5=_aie128_addh(s5,hs); \
            if (primary_x) { \
                s0=_aie128_addh(s0,hs);s6=_aie128_addh(s6,hs); \
                s2=sad_accumulate_row(s2,sv,target); \
                aie_vuint8_t average_ps=average_bytes(pv,sv); \
                s4=sad_accumulate_row(s4,average_ps,target); \
            } else { \
                s2=_aie128_addh(s2,hs);s0=sad_accumulate_row(s0,pv,target); \
                aie_vuint8_t average_ps=average_bytes(pv,sv); \
                aie_vint16_t ms=sad_accumulate_row( \
                    (aie_vint16_t){0},average_ps,target); \
                s4=_aie128_addh(s4,ms);s6=_aie128_addh(s6,ms); \
            } \
            aie_vuint8_t average_ip=average_bytes(vi,pv); \
            aie_vuint8_t average_is=average_bytes(vi,sv); \
            s1=sad_accumulate_row(s1,average_ip,target); \
            s3=sad_accumulate_row(s3,average_is,target); \
        } else { \
        s0=sad_accumulate_row(s0,pv,target); \
        aie_vuint8_t average_ip=average_bytes(vi,pv); \
        s1=sad_accumulate_row(s1,average_ip,target); \
        s2=sad_accumulate_row(s2,sv,target); \
        aie_vuint8_t average_is=average_bytes(vi,sv); \
        s3=sad_accumulate_row(s3,average_is,target); \
        aie_vuint8_t average_ps=average_bytes(pv,sv); \
        s4=sad_accumulate_row(s4,average_ps,target); \
        s5=sad_accumulate_row(s5,dv,target); \
        aie_vuint8_t average_dp=average_bytes(dv,pv); \
        s6=sad_accumulate_row(s6,average_dp,target); \
        } \
} while (0)
    for (int y=0;y<16;y+=2) {
        aie_vint16_t fl,fh,gl,gh;
        FUSED_LOAD(fl,fh);
        FUSED_SCORE(al,ah,bl,bh,cl,ch,dl,dh,el,eh,fl,fh,y);
        FUSED_LOAD(gl,gh);
        FUSED_SCORE(bl,bh,cl,ch,dl,dh,el,eh,fl,fh,gl,gh,y+1);
        al=cl;bl=dl;cl=el;dl=fl;el=gl;
        ah=ch;bh=dh;ch=eh;dh=fh;eh=gh;
    }
#undef FUSED_SCORE
#undef FUSED_LOAD
#undef RUNS_FILTER_HIT
#undef RUNS_DIAGONAL_HIT
    sad[0]=sum_u16x8(s0);sad[1]=sum_u16x8(s1);
    sad[2]=sum_u16x8(s2);
    sad[3]=sum_u16x8(s3);
    sad[4]=sum_u16x8(s4);
    sad[5]=sum_u16x8(s5);
    sad[6]=sum_u16x8(s6);
}

__attribute__((noinline,noclone,optimize("unswitch-loops","no-schedule-insns","rename-registers")))
void minih264_aie128_fractional_fused16(const uint8_t *src,int stride,
    const uint8_t *integer,const uint8_t *input,uint8_t *horizontal,
    const uint8_t *vertical,uint8_t *diagonal,int primary_x,int y_offset,
    int source_x,int source_y,
    const minih264_aie128_hpel_cache *cache,int sad[7])
{
    fractional_runs_core(src,stride,integer,input,horizontal,vertical,
        diagonal,primary_x,y_offset,source_x,source_y,cache,sad,0);
}

#if IM_SIMD_MINIH264_AIE128_ROW_RUNS
__attribute__((noinline,noclone,optimize("unswitch-loops","no-schedule-insns")))
void minih264_aie128_fractional_runs16(const uint8_t *src,int stride,
    const uint8_t *integer,const uint8_t *input,uint8_t *horizontal,
    const uint8_t *vertical,uint8_t *diagonal,int primary_x,int y_offset,
    int source_x,int source_y,
    const minih264_aie128_hpel_cache *cache,int sad[7],
    const minih264_aie128_row_runs *map)
{
    if (!minih264_aie128_row_runs_enabled || !map || !map->origin) {
        minih264_aie128_fractional_fused16(src,stride,integer,input,horizontal,vertical,
            diagonal,primary_x,y_offset,source_x,source_y,cache,sad);
        return;
    }
    fractional_runs_core(src,stride,integer,input,horizontal,vertical,
        diagonal,primary_x,y_offset,source_x,source_y,cache,sad,map);
}
#endif

void minih264_aie128_average(const uint8_t *a, const uint8_t *b, int b_stride,
                              uint8_t *dst, int width, int height)
{
    int y;
    for (y = 0; y < height; y++) {
        aie_vuint8_t va = _aie128_lavb((void *)a, 0);
        aie_vuint8_t vb = _aie128_lavb((void *)b, 0);
        /* ceil((a+b)/2) = (a|b) - ((a^b)>>1), without byte overflow. */
        aie_vuint8_t either=_aie128_orb(va,vb);
        aie_vuint8_t changed=_aie128_xorb(va,vb);
        aie_vuint8_t half=_aie128_srlib(changed,1);
        aie_vuint8_t value=(aie_vuint8_t)_aie128_subb(
            (aie_vint8_t)either,(aie_vint8_t)half);
        if (width == 16) {
            _aie128_savb(value, dst, 0);
        } else if (width == 8) {
            _aie128_sad((aie_vuint64_t)value, 0, (unsigned long long *)dst, 0);
        } else {
            uint8_t tmp[16] __attribute__((aligned(IM_SIMD_MINIH264_AIE_ALIGN)));
            _aie128_savb(value, tmp, 0);
            __builtin_memcpy(dst, tmp, width);
        }
        a += 16; b += b_stride; dst += 16;
    }
}

/* Dominant full-MB path: four rows per iteration, no size branch in the
 * pixel loop, and one exact reduction after all sixteen rows. */
static int average_store_sad16(const uint8_t *a, const uint8_t *b,
    uint8_t *dst, const uint8_t *input)
{
    aie_vint16_t lo=(aie_vint16_t){0}, hi=lo;
    for (int group=0;group<4;group++) {
#define AVG_SAD_ROW(n) do { \
        aie_vuint8_t va=_aie128_lavb((void *)(a+(n)*16),0); \
        aie_vuint8_t vb=_aie128_lavb((void *)(b+(n)*16),0); \
        aie_vuint8_t either=_aie128_orb(va,vb); \
        aie_vuint8_t changed=_aie128_xorb(va,vb); \
        aie_vuint8_t half=_aie128_srlib(changed,1); \
        aie_vuint8_t value=(aie_vuint8_t)_aie128_subb( \
            (aie_vint8_t)either,(aie_vint8_t)half); \
        aie_vuint8_t target=_aie128_lavb((void *)(input+(n)*16),0); \
        aie_vuint8_t diff=(aie_vuint8_t)_aie128_subb( \
            (aie_vint8_t)_aie128_maxub(value,target), \
            (aie_vint8_t)_aie128_minub(value,target)); \
        lo=(aie_vint16_t)_aie128_waddubl((aie_vuint16_t)lo,diff); \
        hi=(aie_vint16_t)_aie128_waddubh((aie_vuint16_t)hi,diff); \
        _aie128_savb(value,dst+(n)*16,0); \
    } while (0)
        AVG_SAD_ROW(0); AVG_SAD_ROW(1); AVG_SAD_ROW(2); AVG_SAD_ROW(3);
#undef AVG_SAD_ROW
        a+=64; b+=64; dst+=64; input+=64;
    }
    return (int)sum_u16x8(_aie128_addh(lo,hi));
}

int minih264_aie128_average_store_sad(const uint8_t *a, const uint8_t *b,
    uint8_t *dst, const uint8_t *input, int width, int height)
{
    if (width==16 && height==16)
        return average_store_sad16(a,b,dst,input);
    aie_vint16_t lo=(aie_vint16_t){0}, hi=lo;
    int y;
    for (y=0; y<height; y++) {
        aie_vuint8_t va=_aie128_lavb((void *)a,0);
        aie_vuint8_t vb=_aie128_lavb((void *)b,0);
        aie_vuint8_t either=_aie128_orb(va,vb);
        aie_vuint8_t changed=_aie128_xorb(va,vb);
        aie_vuint8_t half=_aie128_srlib(changed,1);
        aie_vuint8_t value=(aie_vuint8_t)_aie128_subb(
            (aie_vint8_t)either,(aie_vint8_t)half);
        aie_vuint8_t target=_aie128_lavb((void *)input,0);
        aie_vuint8_t diff=(aie_vuint8_t)_aie128_subb(
            (aie_vint8_t)_aie128_maxub(value,target),
            (aie_vint8_t)_aie128_minub(value,target));
        aie_vint16_t diff_lo=(aie_vint16_t)_aie128_extubl(diff);
        lo=_aie128_addh(lo,diff_lo);
        if (width==16) {
            aie_vint16_t diff_hi=(aie_vint16_t)_aie128_extubh(diff);
            hi=_aie128_addh(hi,diff_hi);
            _aie128_savb(value,dst,0);
        } else {
            _aie128_sad((aie_vuint64_t)value,0,(unsigned long long *)dst,0);
        }
        a+=16; b+=16; dst+=16; input+=16;
    }
    return (int)sum_u16x8(_aie128_addh(lo,hi));
}

int minih264_aie128_average_sad(const uint8_t *a, const uint8_t *b,
    const uint8_t *input, int width, int height, int limit)
{
    aie_vint16_t acc = (aie_vint16_t){0};
    int y, total = 0;
    if (limit <= 0) return 0;
    for (y = 0; y < height; y++) {
        aie_vuint8_t va = _aie128_lavb((void *)a, 0);
        aie_vuint8_t vb = _aie128_lavb((void *)b, 0);
        aie_vuint8_t either=_aie128_orb(va,vb);
        aie_vuint8_t changed=_aie128_xorb(va,vb);
        aie_vuint8_t half=_aie128_srlib(changed,1);
        aie_vuint8_t value=(aie_vuint8_t)_aie128_subb(
            (aie_vint8_t)either,(aie_vint8_t)half);
        aie_vuint8_t target = _aie128_lavb((void *)input, 0);
        aie_vuint8_t diff = (aie_vuint8_t)_aie128_subb(
            (aie_vint8_t)_aie128_maxub(value, target),
            (aie_vint8_t)_aie128_minub(value, target));
        aie_vint16_t diff_lo=(aie_vint16_t)_aie128_extubl(diff);
        acc = _aie128_addh(acc,diff_lo);
        if (width == 16) {
            aie_vint16_t diff_hi=(aie_vint16_t)_aie128_extubh(diff);
            acc = _aie128_addh(acc,diff_hi);
        }
        /* Four-row chunks amortize ordinary C reduction. All terms are
         * nonnegative; reaching limit proves this candidate cannot win. */
        if ((y & 3) == 3 || y + 1 == height) {
            total += (int)sum_u16x8(acc);
            if (total >= limit) return total;
            acc = (aie_vint16_t){0};
        }
        a += 16; b += 16; input += 16;
    }
    return total;
}

void minih264_aie128_chroma8(const uint8_t *src, int stride, uint8_t *dst,
                              int height, int dx, int dy)
{
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_chroma_calls[dx+8*dy]++;
#endif
    /* Axis-aligned chroma needs two taps, not the general four-tap
     * factorization. (8*a + d*(b-a) + 4)>>3 retains exact rounding. */
    if (!dy || !dx) {
        int offset=dy ? stride : 1;
        int fraction=dy ? dy : dx;
        const aie_vint16_t weight={fraction,fraction,fraction,fraction,fraction,fraction,fraction,fraction};
        for (int y=0;y<height;y++) {
            aie_vint16_t a=load_u8_lo(src);
            aie_vint16_t value=_aie128_sllih(a,3);
            if (fraction) {
                aie_vint16_t next=load_u8_lo(src+offset);
                aie_vint16_t diff=_aie128_subh(next,a);
                aie_vint16_t weighted=_aie128_mulh(diff,weight);
                value=_aie128_addh(value,weighted);
            }
            store_u8x8(rounded_half(value,3),dst);
            src+=stride; dst+=16;
        }
        return;
    }
    const aie_vint16_t cx = (aie_vint16_t){dx,dx,dx,dx,dx,dx,dx,dx};
    const aie_vint16_t nx = (aie_vint16_t){8-dx,8-dx,8-dx,8-dx,8-dx,8-dx,8-dx,8-dx};
    const aie_vint16_t cy = (aie_vint16_t){dy,dy,dy,dy,dy,dy,dy,dy};
    const aie_vint16_t ny = (aie_vint16_t){8-dy,8-dy,8-dy,8-dy,8-dy,8-dy,8-dy,8-dy};
    aie_vint16_t top_left=load_u8_lo(src);
    aie_vint16_t top_right=load_u8_lo(src+1);
    aie_vint16_t top_nx=_aie128_mulh(top_left,nx);
    aie_vint16_t top_cx=_aie128_mulh(top_right,cx);
    aie_vint16_t top=_aie128_addh(top_nx,top_cx);
    int y;
    for (y = 0; y < height; y++) {
        aie_vint16_t bottom;
        aie_vint16_t value;
        src += stride;
        aie_vint16_t bottom_left=load_u8_lo(src);
        aie_vint16_t bottom_right=load_u8_lo(src+1);
        aie_vint16_t bottom_nx=_aie128_mulh(bottom_left,nx);
        aie_vint16_t bottom_cx=_aie128_mulh(bottom_right,cx);
        bottom=_aie128_addh(bottom_nx,bottom_cx);
        /* No intermediate rounding: exact factorization of the four
         * bilinear weights. The largest weighted sum is 255*64=16320. */
        aie_vint16_t top_ny=_aie128_mulh(top,ny);
        aie_vint16_t bottom_cy=_aie128_mulh(bottom,cy);
        value=_aie128_addh(top_ny,bottom_cy);
        store_u8x8(rounded_half(value,6), dst);
        top = bottom;
        dst += 16;
    }
}

void minih264_aie128_chroma8_pair(const uint8_t *src_u,int stride_u,
    const uint8_t *src_v,int stride_v,uint8_t *dst,int height,int dx,int dy)
{
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_chroma_calls[dx+8*dy]++;
#endif
    if (!dx && !dy) {
        for (int y=0;y<height;y++) {
            _aie128_savb(load_u8x8_pair(src_u,src_v),dst,0);
            src_u+=stride_u;src_v+=stride_v;dst+=16;
        }
        return;
    }
    if (!dy || !dx) {
        int offset_u=dy ? stride_u:1,offset_v=dy ? stride_v:1;
        int fraction=dy ? dy:dx;
        const aie_vint16_t weight={fraction,fraction,fraction,fraction,
                                  fraction,fraction,fraction,fraction};
        for (int y=0;y<height;y++) {
            aie_vuint8_t pair=load_u8x8_pair(src_u,src_v);
            aie_vint16_t a0=(aie_vint16_t)_aie128_extubl(pair);
            aie_vint16_t a1=(aie_vint16_t)_aie128_extubh(pair);
            aie_vint16_t v0=_aie128_sllih(a0,3);
            aie_vint16_t v1=_aie128_sllih(a1,3);
            if (fraction) {
                aie_vuint8_t next=load_u8x8_pair(src_u+offset_u,
                    src_v+offset_v);
                aie_vint16_t next0=(aie_vint16_t)_aie128_extubl(next);
                aie_vint16_t next1=(aie_vint16_t)_aie128_extubh(next);
                aie_vint16_t diff0=_aie128_subh(next0,a0);
                aie_vint16_t diff1=_aie128_subh(next1,a1);
                aie_vint16_t weighted0=_aie128_mulh(diff0,weight);
                aie_vint16_t weighted1=_aie128_mulh(diff1,weight);
                v0=_aie128_addh(v0,weighted0);
                v1=_aie128_addh(v1,weighted1);
            }
            _aie128_savb(pack_u8x16(rounded_half(v0,3),
                rounded_half(v1,3)),dst,0);
            src_u+=stride_u;src_v+=stride_v;dst+=16;
        }
        return;
    }
    const aie_vint16_t cx={dx,dx,dx,dx,dx,dx,dx,dx};
    const aie_vint16_t nx={8-dx,8-dx,8-dx,8-dx,8-dx,8-dx,8-dx,8-dx};
    const aie_vint16_t cy={dy,dy,dy,dy,dy,dy,dy,dy};
    const aie_vint16_t ny={8-dy,8-dy,8-dy,8-dy,8-dy,8-dy,8-dy,8-dy};
    aie_vuint8_t pair=load_u8x8_pair(src_u,src_v);
    aie_vuint8_t top_side=load_u8x8_pair(src_u+1,src_v+1);
    aie_vint16_t top_pair0=(aie_vint16_t)_aie128_extubl(pair);
    aie_vint16_t top_pair1=(aie_vint16_t)_aie128_extubh(pair);
    aie_vint16_t top_side0=(aie_vint16_t)_aie128_extubl(top_side);
    aie_vint16_t top_side1=(aie_vint16_t)_aie128_extubh(top_side);
    aie_vint16_t top_nx0=_aie128_mulh(top_pair0,nx);
    aie_vint16_t top_cx0=_aie128_mulh(top_side0,cx);
    aie_vint16_t top_nx1=_aie128_mulh(top_pair1,nx);
    aie_vint16_t top_cx1=_aie128_mulh(top_side1,cx);
    aie_vint16_t top0=_aie128_addh(top_nx0,top_cx0);
    aie_vint16_t top1=_aie128_addh(top_nx1,top_cx1);
    for (int y=0;y<height;y++) {
        src_u+=stride_u;src_v+=stride_v;
        aie_vuint8_t next=load_u8x8_pair(src_u,src_v);
        aie_vuint8_t side=load_u8x8_pair(src_u+1,src_v+1);
        aie_vint16_t next0=(aie_vint16_t)_aie128_extubl(next);
        aie_vint16_t next1=(aie_vint16_t)_aie128_extubh(next);
        aie_vint16_t side0=(aie_vint16_t)_aie128_extubl(side);
        aie_vint16_t side1=(aie_vint16_t)_aie128_extubh(side);
        aie_vint16_t bottom_nx0=_aie128_mulh(next0,nx);
        aie_vint16_t bottom_cx0=_aie128_mulh(side0,cx);
        aie_vint16_t bottom_nx1=_aie128_mulh(next1,nx);
        aie_vint16_t bottom_cx1=_aie128_mulh(side1,cx);
        aie_vint16_t bottom0=_aie128_addh(bottom_nx0,bottom_cx0);
        aie_vint16_t bottom1=_aie128_addh(bottom_nx1,bottom_cx1);
        aie_vint16_t top_ny0=_aie128_mulh(top0,ny);
        aie_vint16_t bottom_cy0=_aie128_mulh(bottom0,cy);
        aie_vint16_t top_ny1=_aie128_mulh(top1,ny);
        aie_vint16_t bottom_cy1=_aie128_mulh(bottom1,cy);
        aie_vint16_t v0=_aie128_addh(top_ny0,bottom_cy0);
        aie_vint16_t v1=_aie128_addh(top_ny1,bottom_cy1);
        _aie128_savb(pack_u8x16(rounded_half(v0,6),
            rounded_half(v1,6)),dst,0);
        top0=bottom0;top1=bottom1;dst+=16;
    }
}

void minih264_aie128_chroma8_pair_sad(const uint8_t *src_u,int stride_u,
    const uint8_t *src_v,int stride_v,uint8_t *dst,
    const uint8_t *input_u,int input_stride_u,
    const uint8_t *input_v,int input_stride_v,
    int height,int dx,int dy,int sad[2])
{
    aie_vuint16_t sum_u={0},sum_v={0};
    if (!dx && !dy) {
        for (int y=0;y<height;y++) {
            aie_vuint8_t prediction=load_u8x8_pair(src_u,src_v);
            aie_vuint8_t target=load_u8x8_pair(input_u,input_v);
            aie_vuint8_t diff=(aie_vuint8_t)_aie128_subb(
                (aie_vint8_t)_aie128_maxub(prediction,target),
                (aie_vint8_t)_aie128_minub(prediction,target));
            sum_u=_aie128_waddubl(sum_u,diff);
            sum_v=_aie128_waddubh(sum_v,diff);
            _aie128_savb(prediction,dst,0);
            src_u+=stride_u;src_v+=stride_v;
            input_u+=input_stride_u;input_v+=input_stride_v;dst+=16;
        }
        sad[0]=(int)sum_u16x8((aie_vint16_t)sum_u);
        sad[1]=(int)sum_u16x8((aie_vint16_t)sum_v);
        return;
    }
#define CHROMA_SAD_ROW(value) do { \
        aie_vint16_t rounded0=rounded_half((value).lo,(value).shift); \
        aie_vint16_t rounded1=rounded_half((value).hi,(value).shift); \
        aie_vuint8_t prediction=pack_u8x16(rounded0,rounded1); \
        aie_vuint8_t target=load_u8x8_pair(input_u,input_v); \
        aie_vuint8_t diff=(aie_vuint8_t)_aie128_subb( \
            (aie_vint8_t)_aie128_maxub(prediction,target), \
            (aie_vint8_t)_aie128_minub(prediction,target)); \
        sum_u=_aie128_waddubl(sum_u,diff); \
        sum_v=_aie128_waddubh(sum_v,diff); \
        _aie128_savb(prediction,dst,0); \
        input_u+=input_stride_u;input_v+=input_stride_v;dst+=16; \
} while (0)
    if (!dy || !dx) {
        int offset_u=dy ? stride_u:1,offset_v=dy ? stride_v:1;
        int fraction=dy ? dy:dx;
        const aie_vint16_t weight={fraction,fraction,fraction,fraction,
                                  fraction,fraction,fraction,fraction};
        for (int y=0;y<height;y++) {
            aie_vuint8_t pair=load_u8x8_pair(src_u,src_v);
            aie_vint16_t a0=(aie_vint16_t)_aie128_extubl(pair);
            aie_vint16_t a1=(aie_vint16_t)_aie128_extubh(pair);
            aie_vint16_t v0=_aie128_sllih(a0,3);
            aie_vint16_t v1=_aie128_sllih(a1,3);
            if (fraction) {
                aie_vuint8_t next=load_u8x8_pair(src_u+offset_u,
                    src_v+offset_v);
                aie_vint16_t next0=(aie_vint16_t)_aie128_extubl(next);
                aie_vint16_t next1=(aie_vint16_t)_aie128_extubh(next);
                aie_vint16_t diff0=_aie128_subh(next0,a0);
                aie_vint16_t diff1=_aie128_subh(next1,a1);
                aie_vint16_t weighted0=_aie128_mulh(diff0,weight);
                aie_vint16_t weighted1=_aie128_mulh(diff1,weight);
                v0=_aie128_addh(v0,weighted0);
                v1=_aie128_addh(v1,weighted1);
            }
#define CHROMA_AXIS_VALUE(name) struct {aie_vint16_t lo,hi;int shift;} name \
            ={v0,v1,3}
            CHROMA_AXIS_VALUE(value);
            CHROMA_SAD_ROW(value);
#undef CHROMA_AXIS_VALUE
            src_u+=stride_u;src_v+=stride_v;
        }
    } else {
        const aie_vint16_t cx={dx,dx,dx,dx,dx,dx,dx,dx};
        const aie_vint16_t nx={8-dx,8-dx,8-dx,8-dx,8-dx,8-dx,8-dx,8-dx};
        const aie_vint16_t cy={dy,dy,dy,dy,dy,dy,dy,dy};
        const aie_vint16_t ny={8-dy,8-dy,8-dy,8-dy,8-dy,8-dy,8-dy,8-dy};
        aie_vuint8_t pair=load_u8x8_pair(src_u,src_v);
        aie_vuint8_t side=load_u8x8_pair(src_u+1,src_v+1);
        aie_vint16_t pair0=(aie_vint16_t)_aie128_extubl(pair);
        aie_vint16_t pair1=(aie_vint16_t)_aie128_extubh(pair);
        aie_vint16_t side0=(aie_vint16_t)_aie128_extubl(side);
        aie_vint16_t side1=(aie_vint16_t)_aie128_extubh(side);
        aie_vint16_t top_nx0=_aie128_mulh(pair0,nx);
        aie_vint16_t top_cx0=_aie128_mulh(side0,cx);
        aie_vint16_t top_nx1=_aie128_mulh(pair1,nx);
        aie_vint16_t top_cx1=_aie128_mulh(side1,cx);
        aie_vint16_t top0=_aie128_addh(top_nx0,top_cx0);
        aie_vint16_t top1=_aie128_addh(top_nx1,top_cx1);
        for (int y=0;y<height;y++) {
            src_u+=stride_u;src_v+=stride_v;
            aie_vuint8_t next=load_u8x8_pair(src_u,src_v);
            side=load_u8x8_pair(src_u+1,src_v+1);
            aie_vint16_t next0=(aie_vint16_t)_aie128_extubl(next);
            aie_vint16_t next1=(aie_vint16_t)_aie128_extubh(next);
            aie_vint16_t side0=(aie_vint16_t)_aie128_extubl(side);
            aie_vint16_t side1=(aie_vint16_t)_aie128_extubh(side);
            aie_vint16_t bottom_nx0=_aie128_mulh(next0,nx);
            aie_vint16_t bottom_cx0=_aie128_mulh(side0,cx);
            aie_vint16_t bottom_nx1=_aie128_mulh(next1,nx);
            aie_vint16_t bottom_cx1=_aie128_mulh(side1,cx);
            aie_vint16_t bottom0=_aie128_addh(bottom_nx0,bottom_cx0);
            aie_vint16_t bottom1=_aie128_addh(bottom_nx1,bottom_cx1);
            aie_vint16_t top_ny0=_aie128_mulh(top0,ny);
            aie_vint16_t bottom_cy0=_aie128_mulh(bottom0,cy);
            aie_vint16_t top_ny1=_aie128_mulh(top1,ny);
            aie_vint16_t bottom_cy1=_aie128_mulh(bottom1,cy);
            aie_vint16_t v0=_aie128_addh(top_ny0,bottom_cy0);
            aie_vint16_t v1=_aie128_addh(top_ny1,bottom_cy1);
#define CHROMA_DIAG_VALUE(name) struct {aie_vint16_t lo,hi;int shift;} name \
            ={v0,v1,6}
            CHROMA_DIAG_VALUE(value);
            CHROMA_SAD_ROW(value);
#undef CHROMA_DIAG_VALUE
            top0=bottom0;top1=bottom1;
        }
    }
#undef CHROMA_SAD_ROW
    sad[0]=(int)sum_u16x8((aie_vint16_t)sum_u);
    sad[1]=(int)sum_u16x8((aie_vint16_t)sum_v);
}

void minih264_aie128_init(void)
{
    static int initialized;

    if (!initialized) {
#if defined(__riscv) && IM_SIMD_MINIH264_AIE128_CPU_BOOST
        struct clk *cpu=clk_get("cclk");
        struct clk *mpll=clk_get("mpll");
        unsigned long cpu_rate=cpu ? clk_get_rate(cpu):0;
        unsigned long mpll_rate=mpll ? clk_get_rate(mpll):0;
        if (mpll && !mpll_rate) {
            int pll_rc=clk_set_rate(mpll,1200000000UL);
            mpll_rate=clk_get_rate(mpll);
            printf("AIE128_CPU_BOOST enable_mpll=%lu rc=%d\n",
                mpll_rate,pll_rc);
        }
        if (cpu && mpll && cpu_rate && mpll_rate==1200000000UL &&
            cpu_rate<mpll_rate) {
            int parent_rc=clk_set_parent(cpu,mpll);
            int rate_rc=parent_rc ? parent_rc:clk_set_rate(cpu,mpll_rate);
            unsigned long boosted=cpu ? clk_get_rate(cpu):0;
            printf("AIE128_CPU_BOOST mpll=%lu cclk=%lu->%lu rc=%d\n",
                mpll_rate,cpu_rate,boosted,rate_rc);
        } else {
            printf("AIE128_CPU_BOOST kept mpll=%lu cclk=%lu\n",
                mpll_rate,cpu_rate);
        }
#endif
        arch_enable_ingenic_aie_vector();
        initialized = 1;
    }
}

/* The dominant full-macroblock search has fixed dimensions and a tightly
 * cached input. Four rows per iteration, fixed offsets on b and no tail.
 * Keep scores exact: losing costs still affect diamond cache directions. */
int minih264_aie128_sad16x16(const uint8_t *a, int a_stride, const uint8_t *b)
{
    aie_vint16_t lo=(aie_vint16_t){0}, hi=lo;
#define FIXED_SAD_ROW(table_row) do { \
        aie_vuint8_t diff=abs_diff_bytes(a+(table_row)*a_stride,b+(table_row)*16); \
        lo=(aie_vint16_t)_aie128_waddubl((aie_vuint16_t)lo,diff); \
        hi=(aie_vint16_t)_aie128_waddubh((aie_vuint16_t)hi,diff); \
} while (0)
    FIXED_SAD_ROW(0); FIXED_SAD_ROW(1); FIXED_SAD_ROW(2); FIXED_SAD_ROW(3);
    FIXED_SAD_ROW(4); FIXED_SAD_ROW(5); FIXED_SAD_ROW(6); FIXED_SAD_ROW(7);
    FIXED_SAD_ROW(8); FIXED_SAD_ROW(9); FIXED_SAD_ROW(10); FIXED_SAD_ROW(11);
    FIXED_SAD_ROW(12); FIXED_SAD_ROW(13); FIXED_SAD_ROW(14); FIXED_SAD_ROW(15);
#undef FIXED_SAD_ROW
    return (int)sum_u16x8(_aie128_addh(lo,hi));
}

/* Bounded candidate rejection. The returned value is exact when below
 * limit; otherwise it is a partial lower bound that is already sufficient
 * for the caller's strict `cost < best` comparison. */
int minih264_aie128_sad16x16_limit(const uint8_t *a, int a_stride,
    const uint8_t *b, int limit)
{
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_limit_counts[2]++;
#endif
    int total=0;
    for (int group=0;group<4;group++) {
        aie_vint16_t lo={0},hi={0};
#define LIMIT_SAD_ROW(n) do { \
        aie_vuint8_t diff=abs_diff_bytes(a+(n)*a_stride,b+(n)*16); \
        lo=(aie_vint16_t)_aie128_waddubl((aie_vuint16_t)lo,diff); \
        hi=(aie_vint16_t)_aie128_waddubh((aie_vuint16_t)hi,diff); \
    } while (0)
        LIMIT_SAD_ROW(0); LIMIT_SAD_ROW(1);
        LIMIT_SAD_ROW(2); LIMIT_SAD_ROW(3);
#undef LIMIT_SAD_ROW
        total+=(int)sum_u16x8(_aie128_addh(lo,hi));
        if (total>=limit) {
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
            minih264_aie128_limit_counts[3]++;
#endif
            return total;
        }
        a+=4*a_stride; b+=64;
    }
    return total;
}

/* The input block never changes during integer descent. Keep all 16 rows
 * in vector registers across candidate evaluations; each candidate then
 * needs only reference loads. No candidate batching or search reordering. */
__attribute__((noinline,noclone,optimize("no-schedule-insns","rename-registers")))

void minih264_aie128_diamond16(const uint8_t *ref, int stride,
    const uint8_t *input, int lambda, minih264_aie128_diamond_state *state)
{
#define INPUT_ROW(n) aie_vuint8_t in##n=_aie128_lavb((void *)(input+(n)*16),0)
    INPUT_ROW(0); INPUT_ROW(1); INPUT_ROW(2); INPUT_ROW(3);
    INPUT_ROW(4); INPUT_ROW(5); INPUT_ROW(6); INPUT_ROW(7);
    INPUT_ROW(8); INPUT_ROW(9); INPUT_ROW(10); INPUT_ROW(11);
    INPUT_ROW(12); INPUT_ROW(13); INPUT_ROW(14); INPUT_ROW(15);
#undef INPUT_ROW
#define R2(v) v,v
#define R4(v) R2(v),R2(v)
#define R8(v) R4(v),R4(v)
#define R16(v) R8(v),R8(v)
#define R32(v) R16(v),R16(v)
#define R64(v) R32(v),R32(v)
#define R128(v) R64(v),R64(v)
    static const uint8_t length[256]={1,3,R2(5),R4(7),R8(9),R16(11),R32(13),R64(15),R128(17)};
#undef R2
#undef R4
#undef R8
#undef R16
#undef R32
#undef R64
#undef R128
    static const int8_t sx[4]={4,-4,0,0},sy[4]={0,0,4,-4};
    uint16_t cache[8];
    int x=state->x,y=state->y,min_sad=state->cost;
    int dir,cloop,previous,vx,vy,cost,diagonal;
restart_resident:
    dir=0;cloop=4;previous=-1;diagonal=0;
    for(int k=0;k<8;k++) cache[k]=65535;
    do {
        vx=(int16_t)(x+sx[dir]);vy=(int16_t)(y+sy[dir]);
        if (vy>=state->tl_y && vy<=state->br_y &&
            vx>=state->tl_x && vx<=state->br_x && cache[dir]==65535) {
evaluate_resident:
            ;
            const uint8_t *row=ref+((vy*stride+vx)>>2);
            aie_vint16_t lo={0},hi={0};
#define RESIDENT_SAD_ROW(n) do { \
                aie_vuint8_t sample=_aie128_lavb((void *)row,0); \
                aie_vuint8_t diff=(aie_vuint8_t)_aie128_subb( \
                    (aie_vint8_t)_aie128_maxub(sample,in##n), \
                    (aie_vint8_t)_aie128_minub(sample,in##n)); \
                lo=(aie_vint16_t)_aie128_waddubl((aie_vuint16_t)lo,diff); \
                hi=(aie_vint16_t)_aie128_waddubh((aie_vuint16_t)hi,diff); \
                row+=stride; \
            } while (0)
            RESIDENT_SAD_ROW(0); RESIDENT_SAD_ROW(1);
            RESIDENT_SAD_ROW(2); RESIDENT_SAD_ROW(3);
            RESIDENT_SAD_ROW(4); RESIDENT_SAD_ROW(5);
            RESIDENT_SAD_ROW(6); RESIDENT_SAD_ROW(7);
            RESIDENT_SAD_ROW(8); RESIDENT_SAD_ROW(9);
            RESIDENT_SAD_ROW(10); RESIDENT_SAD_ROW(11);
            RESIDENT_SAD_ROW(12); RESIDENT_SAD_ROW(13);
            RESIDENT_SAD_ROW(14); RESIDENT_SAD_ROW(15);
#undef RESIDENT_SAD_ROW
            cost=(int)sum_u16x8(_aie128_addh(lo,hi));
            int dx=vx-state->pred_x,dy=vy-state->pred_y;
            unsigned ax=(unsigned)(dx<0?-dx:dx),ay=(unsigned)(dy<0?-dy:dy);
            int nx=ax<256 ? length[ax] : 16+length[ax>>8];
            int ny=ay<256 ? length[ay] : 16+length[ay>>8];
            cost+=((nx+ny)*lambda)>>4;
            if (diagonal) {
                if (cost<min_sad) {x=vx;y=vy;min_sad=cost;goto restart_resident;}
                break;
            }
            cache[dir]=(uint16_t)cost;
            if (cost<min_sad) {
                unsigned corner=previous>=0 ? cache[4+dir] : 65535;
                for(int k=0;k<4;k++) {cache[4+k]=cache[k];cache[k]=65535;}
                if (previous>=0) cache[previous^1]=(uint16_t)corner;
                cache[dir^1]=(uint16_t)min_sad;
                previous=dir;dir--;cloop=5;
                x=vx;y=vy;min_sad=cost;
            }
        }
        dir=(dir+1)&3;
    } while (--cloop);
    if (!diagonal) {
        int primary=cache[3]>=cache[2] ? 2:3;
        int secondary=cache[1]>=cache[0] ? 0:1;
        if (cache[primary]<cache[secondary]) {int t=primary;primary=secondary;secondary=t;}
        vx=(int16_t)(x+sx[primary]+sx[secondary]);
        vy=(int16_t)(y+sy[primary]+sy[secondary]);
        if (vy>=state->tl_y && vy<=state->br_y &&
            vx>=state->tl_x && vx<=state->br_x) {diagonal=1;goto evaluate_resident;}
    }
    state->x=(int16_t)x;state->y=(int16_t)y;state->cost=min_sad;
    for(int k=0;k<8;k++) state->cache[k]=cache[k];
}

int minih264_aie128_sad_block(const uint8_t *a, int a_stride,
                              const uint8_t *b, int b_stride,
                              int width, int height)
{
    aie_vint16_t acc_lo = (aie_vint16_t){ 0, 0, 0, 0, 0, 0, 0, 0 };
    aie_vint16_t acc_hi = acc_lo;
    int y;

    if (width == 16) {
        /* Four independent rows per loop amortize address updates/branches
         * in the exact integer diamond SAD. Never truncate a losing score:
         * the search also uses cached costs to choose fractional directions. */
        for (y = 0; y + 3 < height; y += 4) {
#define SAD_ROW(n) do { \
            aie_vuint8_t diff = abs_diff_bytes(a+(n)*a_stride,b+(n)*b_stride); \
            acc_lo=(aie_vint16_t)_aie128_waddubl((aie_vuint16_t)acc_lo,diff); \
            acc_hi=(aie_vint16_t)_aie128_waddubh((aie_vuint16_t)acc_hi,diff); \
} while (0)
            SAD_ROW(0); SAD_ROW(1); SAD_ROW(2); SAD_ROW(3);
            a += 4*a_stride; b += 4*b_stride;
        }
        for (; y < height; y++) {
            SAD_ROW(0);
            a += a_stride; b += b_stride;
        }
#undef SAD_ROW
        acc_lo = _aie128_addh(acc_lo, acc_hi);
    } else {
        for (y = 0; y < height - 1; y++) {
            acc_lo = (aie_vint16_t)_aie128_waddubl((aie_vuint16_t)acc_lo,
                abs_diff_bytes(a,b));
            a += a_stride;
            b += b_stride;
        }
        /* Chroma may end exactly eight bytes after its last-row pointer.
         * Earlier rows may read the following row, the last one may not.
         * Use exact doubleword loads for the final vector row instead of
         * eight scalar loads, subtracts and absolute values. */
        if (height > 0) {
            aie_vuint8_t va=(aie_vuint8_t)_aie128_lad(
                (aie_vuint64_t){0},0,(unsigned long long *)a,0);
            aie_vuint8_t vb=(aie_vuint8_t)_aie128_lad(
                (aie_vuint64_t){0},0,(unsigned long long *)b,0);
            aie_vuint8_t diff=(aie_vuint8_t)_aie128_subb(
                (aie_vint8_t)_aie128_maxub(va,vb),
                (aie_vint8_t)_aie128_minub(va,vb));
            acc_lo=(aie_vint16_t)_aie128_waddubl(
                (aie_vuint16_t)acc_lo,diff);
        }
    }
    return (int)sum_u16x8(acc_lo);
}

int minih264_aie128_sad_mb_8x8(const uint8_t *a, int a_stride,
                               const uint8_t *b, int sad[4])
{
    aie_vint16_t tl = (aie_vint16_t){ 0, 0, 0, 0, 0, 0, 0, 0 };
    aie_vint16_t tr = tl;
    aie_vint16_t bl = tl;
    aie_vint16_t br = tl;
    int y;

    for (y = 0; y < 16; y++) {
        aie_vuint8_t diff = abs_diff_bytes(a, b);
        if (y < 8) {
            tl = (aie_vint16_t)_aie128_waddubl((aie_vuint16_t)tl,diff);
            tr = (aie_vint16_t)_aie128_waddubh((aie_vuint16_t)tr,diff);
        } else {
            bl = (aie_vint16_t)_aie128_waddubl((aie_vuint16_t)bl,diff);
            br = (aie_vint16_t)_aie128_waddubh((aie_vuint16_t)br,diff);
        }
        a += a_stride;
        b += 16;
    }

    sad[0] = (int)sum_u16x8(tl);
    sad[1] = (int)sum_u16x8(tr);
    sad[2] = (int)sum_u16x8(bl);
    sad[3] = (int)sum_u16x8(br);
    return sad[0] + sad[1] + sad[2] + sad[3];
}

void minih264_aie128_qpel_luma(const uint8_t *src, int src_stride,
                               uint8_t *dst, int width, int height,
                               int dx, int dy)
{
    uint8_t scratch[16 * 16] __attribute__((aligned(IM_SIMD_MINIH264_AIE_ALIGN)));
    int pos = 1 << (dx + 4 * dy);
    int dstused = 0;

    /* Vertical quarter-pels at x=1/2 use the same raw horizontal rows
     * for both predictors. Do not filter them again in the diagonal pass. */
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_qpel_calls[dx+4*dy]++;
#endif
    if (dx==2 && (dy&1)) {
        hpel_diagonal(src,src_stride,scratch,width,height,dst,dy>>1);
        minih264_aie128_average(dst,scratch,16,dst,width,height);
        return;
    }

    if (pos == 1) {
        int x, y;
        for (y = 0; y < height; y++) {
            if (width == 16) {
                aie_vuint8_t value = _aie128_lavb((void *)src, 0);
                _aie128_savb(value, dst, 0);
            } else {
                int64_t value;
                __builtin_memcpy(&value, src, sizeof(value));
                __builtin_memcpy(dst, &value, sizeof(value));
            }
            src += src_stride;
            dst += 16;
        }
        (void)x;
        return;
    }

    if (pos & 0xe0ee) {
        uint8_t *out = dstused ? scratch : dst;
        hpel_horizontal(src, src_stride, out, width, height,
                        (pos & 0xe000) ? 1 : 0, 0);
        dstused++;
    }
    if (pos & 0xbbb0) {
        uint8_t *out = dstused ? scratch : dst;
        hpel_vertical(src, src_stride, out, width, height,
                      0, (pos & 0x8880) ? 1 : 0);
        dstused++;
    }
    if (pos & 0x4e40) {
        uint8_t *out = dstused ? scratch : dst;
        hpel_diagonal(src, src_stride, out, width, height, NULL, 0);
        dstused++;
    }

    if (pos & 0xfafa) {
        if (dstused == 2) {
            minih264_aie128_average(dst, scratch, 16, dst, width, height);
        } else {
            const uint8_t *full = src +
                ((dx + 1) >> 2) + ((dy + 1) >> 2) * src_stride;
            minih264_aie128_average(dst, full, src_stride, dst, width, height);
        }
    }
}

void minih264_aie128_copy_8x8(uint8_t *dst,int dst_stride,
                              const uint8_t *src,int src_stride)
{
    for (int y=0;y<8;y++,src+=src_stride,dst+=dst_stride) {
        aie_vuint64_t row=_aie128_lad((aie_vuint64_t){0},0,
            (unsigned long long *)src,0);
        _aie128_sad(row,0,(unsigned long long *)dst,0);
    }
}

void minih264_aie128_copy_8x8_uv(uint8_t *dst_u,int dst_stride_u,
    uint8_t *dst_v,int dst_stride_v,const uint8_t *src)
{
    for (int y=0;y<8;y++,src+=16) {
        aie_vuint64_t row=_aie128_lad(_aie128_lad(
            (aie_vuint64_t){0},0,(unsigned long long *)src,0),
            1,(unsigned long long *)(src+8),0);
        _aie128_sad(row,0,(unsigned long long *)dst_u,0);
        _aie128_sad(row,1,(unsigned long long *)dst_v,0);
        dst_u+=dst_stride_u;dst_v+=dst_stride_v;
    }
}

void minih264_aie128_fill_guard_pair(uint8_t *left,uint8_t *right,
    int guard,uint8_t left_value,uint8_t right_value)
{
    aie_vuint32_t l=(aie_vuint32_t)_aie128_mfcpuw(
        (int32_t)((unsigned)left_value*0x01010101u));
    aie_vuint32_t r=(aie_vuint32_t)_aie128_mfcpuw(
        (int32_t)((unsigned)right_value*0x01010101u));
    if (guard==16) {
        _aie128_savb((aie_vuint8_t)l,left,0);
        _aie128_savb((aie_vuint8_t)r,right,0);
    } else {
        _aie128_sad((aie_vuint64_t)l,0,(unsigned long long *)left,0);
        _aie128_sad((aie_vuint64_t)r,0,(unsigned long long *)right,0);
    }
}

void minih264_aie128_copy_guard_rows(uint8_t *top_dst,uint8_t *bottom_dst,
    const uint8_t *top_src,const uint8_t *bottom_src,int rowbytes,int rows)
{
    for (int x=0;x<rowbytes;x+=16) {
        /* The SDK intrinsic takes void * even though it only loads. */
        aie_vuint8_t top=_aie128_lavb((void *)(top_src+x),0);
        aie_vuint8_t bottom=_aie128_lavb((void *)(bottom_src+x),0);
        for (int r=0;r<rows;r++) {
            _aie128_savb(top,top_dst+r*rowbytes+x,0);
            _aie128_savb(bottom,bottom_dst+r*rowbytes+x,0);
        }
    }
}

void minih264_aie128_copy_zero_rows(uint8_t *out, int stride,
    const uint8_t *pred, int width)
{
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
    minih264_aie128_r41_counts[width==16 ? 5:6]++;
#endif
    /* One complete zero-residual 4x4-block row: write straight to frame.
     * Chroma loads/stores exactly eight bytes, not the adjacent plane. */
    if (width==16) {
#define COPY_ROW(n) _aie128_savb(_aie128_lavb((void *)(pred+(n)*16),0),out+(n)*stride,0)
        COPY_ROW(0); COPY_ROW(1); COPY_ROW(2); COPY_ROW(3);
#undef COPY_ROW
    } else {
        aie_vuint64_t row={0};
#define COPY_ROW(n) do { \
            row=_aie128_lad(row,0,(unsigned long long *)(pred+(n)*16),0); \
            _aie128_sad(row,0,(unsigned long long *)(out+(n)*stride),0); \
        } while (0)
        COPY_ROW(0); COPY_ROW(1); COPY_ROW(2); COPY_ROW(3);
#undef COPY_ROW
    }
}

void minih264_aie128_save_edges(uint8_t *top, uint8_t *left,
    const uint8_t *pixels, int stride, int size)
{
    const aie_vuint8_t gather={3,7,11,15,128,128,128,128,128,128,128,128,128,128,128,128};
    const uint8_t *row=pixels+size-4;
    for (int y=0;y<size;y+=4) {
        aie_vuint32_t v=_aie128_law((aie_vuint32_t){0},0,(unsigned int *)row,0);
        v=_aie128_law(v,1,(unsigned int *)(row+stride),0);
        v=_aie128_law(v,2,(unsigned int *)(row+2*stride),0);
        v=_aie128_law(v,3,(unsigned int *)(row+3*stride),0);
        _aie128_saw((aie_vuint32_t)shuffle_bytes(gather,(aie_vuint8_t)v),
            0,(unsigned int *)(left+y),0);
        row+=4*stride;
    }
    row=pixels+(size-1)*stride;
    if (size==16) _aie128_savb(_aie128_lavb((void *)row,0),top,0);
    else _aie128_sad(_aie128_lad((aie_vuint64_t){0},0,
        (unsigned long long *)row,0),0,(unsigned long long *)top,0);
}


static __attribute__((noinline)) int frame_hpel_selftest(const uint8_t *src,
    uint8_t *horizontal, uint8_t *diagonal, uint8_t *expected, uint8_t *actual,
    const uint8_t *input)
{
    int16_t rows[21*24] __attribute__((aligned(16)));
    minih264_aie128_frame_hpel cache={rows,src+4*32+4,32,24,21,1};
    minih264_aie128_hpel_cache mb_cache;
    for (int y=0;y<21;y++) for (int x=0;x<24;x++) {
        const uint8_t *p=cache.origin+y*32+x-2;
        rows[y*24+x]=p[0]-5*p[1]+20*p[2]+20*p[3]-5*p[4]+p[5];
    }
    for (int x=0;x<=8;x++) {
        const uint8_t *p=cache.origin+2*32+x;
        for (int offset=0;offset<2;offset++) {
            if (!minih264_aie128_hpel_pair_frame(p,32,horizontal,diagonal,offset,&cache)) return 0;
            scalar_qpel_luma(p+offset*32,32,expected,16,16,2,0);
            if (memcmp(expected,horizontal,256)) return 0;
            scalar_qpel_luma(p,32,expected,16,16,2,2);
            if (memcmp(expected,diagonal,256)) return 0;
        }
        for (int dx=1;dx<4;dx++) {
            int sad[4],oracle[4]={0};
            scalar_qpel_luma(p,32,expected,16,16,dx,0);
            int total=minih264_aie128_qpel_seed_frame_sad(p,32,actual,dx,0,
                &mb_cache,input,sad,&cache);
            if (memcmp(expected,actual,256)) return 0;
            for (int y=0;y<16;y++) for (int xx=0;xx<16;xx++) {
                int d=expected[y*16+xx]-input[y*16+xx];
                oracle[(y/8)*2+xx/8]+=d<0 ? -d:d;
            }
            if (memcmp(sad,oracle,sizeof(sad)) ||
                total!=oracle[0]+oracle[1]+oracle[2]+oracle[3]) return 0;
        }
    }
    /* The fused skip flag is initialized later by its independent test. */
    int saved_fused=minih264_aie128_skip_fused_enabled;
    minih264_aie128_skip_fused_enabled=1;
    int sad[4];
    const uint8_t *p=cache.origin+2*32;
    scalar_qpel_luma(p,32,expected,16,16,1,0);
    minih264_aie128_qpel_seed_frame_sad(p,32,actual,1,0,&mb_cache,input,sad,&cache);
    minih264_aie128_skip_fused_enabled=saved_fused;
    if (memcmp(expected,actual,256) || mb_cache.count) return 0;
    return 1;
}

#if IM_SIMD_MINIH264_AIE128_ROW_RUNS
static __attribute__((noinline)) int row_runs_selftest(void)
{
    uint8_t base[48*48],metadata[48*3],input[256],integer[256];
    uint8_t actual[3][256],expected[3][256];
    minih264_aie128_row_runs map={0};
    minih264_aie128_hpel_cache cache={0};
    unsigned random=0x46e128a5u;
    map.runs=metadata;
    minih264_aie128_row_runs_enabled=1;
    for (int trial=0;trial<12;trial++) {
        for (unsigned n=0;n<sizeof(base);n++) {
            random=random*1664525u+1013904223u;base[n]=random>>24;
        }
        if (trial%3) for (int y=1;y<48;y++)
            if (trial%3==1 || y%8) __builtin_memcpy(base+y*48,base+(y-1)*48,48);
        for (int n=0;n<256;n++) {input[n]=n*71+trial;integer[n]=n*37+trial;}
        minih264_aie128_row_runs_build(&map,base+16*48+16,48,16,16);
        const uint8_t *p=base+18*48+18;
        for (int dx=1;dx<4;dx++) {
            int got[4],exact[4]={0};
            scalar_qpel_luma(p,48,expected[0],16,16,dx,0);
            int total=minih264_aie128_qpel_seed_runs_sad(p,48,actual[0],dx,0,
                &cache,input,got,&map);
            cache.source_x=cache.source_y=0;
            for (int y=0;y<16;y++) for (int x=0;x<16;x++) {
                int d=(int)expected[0][y*16+x]-input[y*16+x];
                exact[(y/8)*2+x/8]+=d<0 ? -d:d;
            }
            if (memcmp(actual[0],expected[0],256)||memcmp(got,exact,sizeof(got))||
                total!=exact[0]+exact[1]+exact[2]+exact[3]) return 0;
        }
        for (int oy=0;oy<2;oy++) for (int px=0;px<2;px++) {
            scalar_qpel_luma(p+oy*48,48,expected[0],16,16,2,0);
            scalar_qpel_luma(p+(trial&1),48,expected[1],16,16,0,2);
            scalar_qpel_luma(p,48,expected[2],16,16,2,2);
            __builtin_memcpy(actual[1],expected[1],256);
            int got[7],exact[7]={0};
            for (int n=0;n<256;n++) {
                int a=expected[px ? 0:1][n],b=expected[px ? 1:0][n];
                int d=expected[2][n],v=integer[n],t=input[n];
                int vals[7]={a,(v+a+1)/2,b,(v+b+1)/2,(a+b+1)/2,d,(d+a+1)/2};
                for (int k=0;k<7;k++) {int diff=vals[k]-t;exact[k]+=diff<0 ? -diff:diff;}
            }
            minih264_aie128_fractional_runs16(p,48,integer,input,actual[0],actual[1],
                actual[2],px,oy,0,0,&cache,got,&map);
            if (memcmp(actual,expected,sizeof(actual))||memcmp(got,exact,sizeof(got))) return 0;
        }
    }
    return 1;
}
#endif

int minih264_aie128_selftest(void)
{
    uint8_t a[16 * 16], b[16 * 16], src[32 * 32];
    uint8_t scalar[16 * 16], vector[16 * 16];
    int sad[4], scalar_sad[4];
    int x, y, dx, dy, width;
    int sad_ok = 1;
    int qpel_ok = 1;
    int arithmetic_ok = 1;
    int pair_ok = 1;
    int fractional_ok = 1;
    {
        int ok=1;
        uint8_t input[8],pred[8];
        for (int v=0;v<256;v++) for (int w=0;w<256;w+=8) {
            for (int k=0;k<8;k++) {input[k]=(uint8_t)v;pred[k]=(uint8_t)(w+k);}
            aie_vint16_t got=residual_u8x8(input,pred);
            for (int k=0;k<8;k++) if (got[k]!=(int)input[k]-pred[k]) ok=0;
        }
        arithmetic_ok &= ok;
        printf("AIE128_SELFTEST residual_wsub=%s\n",ok ? "pass":"fail; initialization refused");
    }
    {
        int ok=1;
        /* Exercise positive/negative ties at every shift used below.
         * Products stay within the old add-before-shift input bounds. */
#define CHECK_ROUND(bits) do { \
        for (int n=-128;n<128;n++) { \
            aie_vint16_t h; aie_vint32_t w; \
            for (int k=0;k<8;k++) h[k]=(int16_t)(n*127+k*17); \
            for (int k=0;k<4;k++) w[k]=n*1048573+k*8191; \
            aie_vint16_t rh=rounded_half(h,bits); \
            aie_vint32_t rw=rounded_word(w,bits); \
            for (int k=0;k<8;k++) \
                if (rh[k]!=((h[k]+(1<<((bits)-1)))>>(bits))) ok=0; \
            for (int k=0;k<4;k++) \
                if (rw[k]!=((w[k]+(1<<((bits)-1)))>>(bits))) ok=0; \
        } \
    } while (0)
        CHECK_ROUND(1); CHECK_ROUND(2); CHECK_ROUND(3);
        CHECK_ROUND(5); CHECK_ROUND(6); CHECK_ROUND(10);
#undef CHECK_ROUND
        arithmetic_ok &= ok;
        printf("AIE128_SELFTEST round_shift=%s\n",ok ? "pass":"fail; initialization refused");
    }
#if IM_SIMD_MINIH264_AIE128_GATHER_PACK
    {
        int ok=1;
        for (int trial=0;trial<256;trial++) {
            aie_vint32_t words={trial*65537,trial*1234567-1,
                -trial*65539,0x7fffffff-trial};
            aie_vint16_t lo,hi;
            uint16_t half[8] __attribute__((aligned(16)));
            for (int n=0;n<8;n++) {
                lo[n]=(int16_t)(trial*311+n*7919);
                hi[n]=(int16_t)(trial*997-n*3167);
            }
            _aie128_savh((aie_vuint16_t)pack_low_halves(words),half,0);
            for (int n=0;n<4;n++) if (half[n]!=(uint16_t)words[n]) ok=0;
            aie_vuint8_t bytes=pack_byte_columns(lo,hi);
            for (int n=0;n<8;n++)
                if (bytes[n]!=clip_u8(lo[n]) || bytes[8+n]!=clip_u8(hi[n])) ok=0;
        }
        arithmetic_ok &= ok;
        printf("AIE128_SELFTEST gather_pack=%s\n",ok ? "pass" : "fail");
    }
#endif
    {
        int ok=1;
        uint8_t pixels[16*48],top[32],left[32],et[32],el[32];
        for (int n=0;n<(int)sizeof(pixels);n++) pixels[n]=(uint8_t)(n*71+n/48*13);
        for (int size=8;size<=16;size+=8) for (int off=0;off<16;off++) {
            int stride=19+off;
            memset(top,0xa5,sizeof(top));memset(left,0x5a,sizeof(left));
            memcpy(et,top,sizeof(top));memcpy(el,left,sizeof(left));
            for (int n=0;n<size;n++) {
                et[4+n]=pixels[off+(size-1)*stride+n];
                el[4+n]=pixels[off+n*stride+size-1];
            }
            minih264_aie128_save_edges(top+4,left+4,pixels+off,stride,size);
            if (memcmp(top,et,sizeof(top)) || memcmp(left,el,sizeof(left))) ok=0;
        }
        minih264_aie128_edge_save_enabled=ok && IM_SIMD_MINIH264_AIE128_EDGE_SAVE;
        printf("AIE128_SELFTEST edge_save=%s\n",ok ? "pass" : "fail; scalar fallback");
    }
    {
        int ok=1;
        uint8_t inp[128],pred[128];
        uint16_t qdat[42]={0};
        int16_t original[256],bounded[256];
        const unsigned norm[8]={16,24,16,24,24,36,24,36};
        minih264_aie128_residual_bound_enabled=1;
        for (int trial=0;trial<64;trial++) {
            unsigned limit=trial&15;
            for (int n=0;n<8;n++) {
                qdat[10+n]=norm[n]*limit;
                qdat[18+n]=norm[n]*(limit+1);
                qdat[26+n]=512;qdat[34+n]=16;
            }
            qdat[6]=10000;
            for (int n=0;n<128;n++) {
                pred[n]=(uint8_t)(n*37+trial*13);
                inp[n]=(uint8_t)clip_u8((int)pred[n]+(int)(n%(2*limit+1))-(int)limit);
            }
            if (trial&1) inp[(trial%8)*16+((trial/8)%8)]^=127;
            memset(original,0x5a,sizeof(original));memcpy(bounded,original,sizeof(original));
            unsigned exact=minih264_aie128_inter8x8_live(inp,pred,16,original,qdat);
            unsigned got=minih264_aie128_inter8x8_bound(inp,pred,16,bounded,qdat,
                minih264_aie128_residual_limit(qdat));
            if (exact!=got || (got && memcmp(original,bounded,sizeof(original)))) ok=0;
        }
        {
            int16_t full[384],strip[384];
            for (int trial=0;trial<32;trial++) {
                for (int n=0;n<128;n++) inp[n]=(uint8_t)(pred[n]+(trial&1 ? n%3:0));
                memset(full,0x5a,sizeof(full));memcpy(strip,full,sizeof(full));
                unsigned l=minih264_aie128_inter8x8_live(inp,pred,16,full,qdat);
                unsigned r=minih264_aie128_inter8x8_live(inp+8,pred+8,16,full+64,qdat);
                unsigned expected=((l&12)<<12)|((l&3)<<10)|((r&12)<<10)|((r&3)<<8);
                unsigned got=minih264_aie128_inter16x8_bound(inp,pred,16,strip,qdat,
                    minih264_aie128_residual_limit(qdat));
                if (got!=expected) ok=0;
                for (int k=0;k<8;k++) if (got&(0x8000u>>k))
                    if (memcmp(full+k*32,strip+k*32,64)) ok=0;
            }
        }
        minih264_aie128_residual_bound_enabled=ok && IM_SIMD_MINIH264_AIE128_RESIDUAL_BOUND;
        printf("AIE128_SELFTEST residual_bound=%s\n",ok ? "pass" : "fail; full transform fallback");
    }
    {
        int ok=1;
        aie_vuint8_t value,index;
        for (int trial=0;trial<256;trial++) {
            for (int n=0;n<16;n++) {
                value[n]=(uint8_t)(n*71+trial*29);
                index[n]=(uint8_t)(trial+n*17);
            }
            aie_vuint8_t got=shuffle_bytes(index,value);
            for (int n=0;n<16;n++)
                if (got[n]!=(index[n]&128 ? 0:value[index[n]&15])) ok=0;
            aie_vuint32_t select={trial*257u,trial*1237u,~(trial*3571u),trial*7919u};
            got=shuffle_word_bytes(select,value,0);
            aie_vuint8_t high=shuffle_word_bytes(select,value,1);
            for (int w=0;w<4;w++) for (int n=0;n<4;n++) {
                unsigned lo=select[w]&65535u,hi=select[w]>>16;
                unsigned lv=lo&(16u<<n) ? 0:value[(lo&3)*4+((lo>>(8+2*n))&3)];
                unsigned hv=hi&(16u<<n) ? 0:value[(hi&3)*4+((hi>>(8+2*n))&3)];
                if (got[4*w+n]!=lv || high[4*w+n]!=hv) ok=0;
            }
        }
        arithmetic_ok &= ok;
        printf("AIE128_SELFTEST shuffle_dest=%s\n",ok ? "pass" : "fail; initialization refused");
    }
    {
        int ok=1;
        uint8_t expected[32*16],actual[32*16],thr[4],strength[4];
        for (int trial=0;trial<64;trial++) {
            for (int n=0;n<32*16;n++) {
                int x=n&31,y=n>>5;
                expected[n]=trial<16 ? (uint8_t)(x*17+trial*13):
                    trial<32 ? (uint8_t)(x*3+y*(trial&3)):(uint8_t)(n*71+(n>>5)*trial*29);
            }
            memcpy(actual,expected,sizeof(actual));
            for (int n=0;n<4;n++) {
                thr[n]=(trial+n*3)%26;
                strength[n]=(trial+n)%4;
            }
            int alpha=(trial*37)&255,beta=(trial*19)&255;
            minih264_aie128_deblock_flat_enabled=0;
            minih264_aie128_deblock_luma_h(expected+8*32+8,32,alpha,beta,thr,strength);
            minih264_aie128_deblock_flat_enabled=1;
            minih264_aie128_deblock_luma_h(actual+8*32+8,32,alpha,beta,thr,strength);
            if (memcmp(expected,actual,sizeof(actual))) ok=0;
        }
        minih264_aie128_deblock_flat_enabled=ok && IM_SIMD_MINIH264_AIE128_DEBLOCK_FLAT;
        printf("AIE128_SELFTEST deblock_h16=%s\n",ok ? "pass" : "fail; h8 fallback");
    }
    {
        int ok=1;
        for (int trial=0;trial<16;trial++) {
            aie_vint16_t rows[4],actual[4];
            for (int r=0;r<4;r++) for (int c=0;c<8;c++)
                rows[r][c]=(int16_t)(trial*4093+r*127+c*17);
            transpose_pair_words(rows[0],rows[1],rows[2],rows[3],
                actual,actual+1,actual+2,actual+3);
            for (int r=0;r<4;r++) for (int c=0;c<8;c++)
                if (actual[r][c]!=rows[c&3][r+(c&4)]) ok=0;
        }
        minih264_aie128_word_shuffle_enabled=ok;
        printf("AIE128_SELFTEST word_transpose=%s\n",ok ? "pass" : "fail; byte shuffle fallback");
    }
    {
        int ok=1;
        minih264_aie128_half_pack_enabled=1;
        for (int trial=0;trial<64;trial++) {
            aie_vuint32_t lo,hi;
            for (int i=0;i<4;i++) {
                lo[i]=0x87654321u+(uint32_t)trial*0x1278f3u+(uint32_t)i*0x7654321u;
                hi[i]=~lo[i];
            }
            aie_vint16_t packed=pack_word_halves(lo,hi);
            for (int i=0;i<4;i++)
                if ((uint16_t)packed[i]!=(uint16_t)lo[i] ||
                    (uint16_t)packed[i+4]!=(uint16_t)hi[i]) ok=0;
        }
        minih264_aie128_half_pack_enabled=ok;
        printf("AIE128_SELFTEST half_pack=%s\n",ok ? "pass" : "fail; byte shuffle fallback");
    }
    {
        int ok=1;
        for (int trial=0;trial<16;trial++) {
            aie_vuint8_t rows[4],columns[4],restored[4],edge[3];
            for (int r=0;r<4;r++) for (int c=0;c<16;c++)
                rows[r][c]=(uint8_t)(trial*53+r*37+c*13);
            minih264_aie128_deblock_words_enabled=IM_SIMD_MINIH264_AIE128_DEBLOCK_WORDS;
            transpose_bytes8(rows[0],rows[1],rows[2],rows[3],
                columns,columns+1,columns+2,columns+3);
            transpose_bytes8(columns[0],columns[1],columns[2],columns[3],
                restored,restored+1,restored+2,restored+3);
            transpose_edge6(rows[0],rows[1],rows[2],rows[3],edge,edge+1,edge+2);
            for (int col=0;col<8;col++) for (int r=0;r<8;r++)
                if (columns[col/2][(col&1)*8+r]!=rows[r/2][(r&1)*8+col]) ok=0;
            if (memcmp(rows,restored,sizeof(rows))) ok=0;
            for (int col=0;col<6;col++) for (int r=0;r<8;r++)
                if (edge[col/2][(col&1)*8+r]!=rows[r/2][(r&1)*8+col+1]) ok=0;
            uint8_t actual[8*9+8],expected[8*9+8];
            aie_vint16_t values[4];
            memset(actual,0xa5,sizeof(actual)); memset(expected,0xa5,sizeof(expected));
            for (int col=0;col<4;col++) for (int r=0;r<8;r++) {
                values[col][r]=(int16_t)(trial*31+r*23+col*17-97);
                expected[1+r*9+col]=(uint8_t)clip_u8(values[col][r]);
            }
            store_columns4(actual+1,9,values[0],values[1],values[2],values[3]);
            if (memcmp(expected,actual,sizeof(actual))) ok=0;
            uint8_t parameters[4]={(uint8_t)(trial*17),(uint8_t)(trial*31),
                (uint8_t)(255-trial*7),(uint8_t)(trial*43)};
            aie_vint16_t four=deblock_parameters(parameters);
            aie_vint16_t two=deblock_parameters2(parameters);
            for (int i=0;i<8;i++)
                if (four[i]!=parameters[i/2] || two[i]!=parameters[i/4]) ok=0;
            aie_vuint8_t bytes=pack_byte_columns(values[0],values[1]);
            for (int i=0;i<8;i++)
                if (bytes[i]!=clip_u8(values[0][i]) ||
                    bytes[i+8]!=clip_u8(values[1][i])) ok=0;
        }
        minih264_aie128_word_shuffle_enabled &= ok;
        minih264_aie128_deblock_words_enabled=ok && IM_SIMD_MINIH264_AIE128_DEBLOCK_WORDS;
        printf("AIE128_SELFTEST deblock_layout=%s\n",ok ? "pass" : "fail; byte shuffle fallback");
    }
    {
        const aie_vuint16_t initial={0,1,127,255,256,32767,65280,65535};
        const aie_vuint8_t bytes={0,1,127,128,254,255,255,1,255,254,128,127,1,0,255,255};
        uint16_t lo[8] __attribute__((aligned(16)));
        uint16_t hi[8] __attribute__((aligned(16)));
        int ok=1;
        _aie128_savh(_aie128_waddubl(initial,bytes),lo,0);
        _aie128_savh(_aie128_waddubh(initial,bytes),hi,0);
        for(int i=0;i<8;i++)
            if(lo[i]!=(uint16_t)(initial[i]+bytes[i]) ||
               hi[i]!=(uint16_t)(initial[i]+bytes[i+8])) ok=0;
        arithmetic_ok &= ok;
        printf("AIE128_SELFTEST sadwide=%s\n",ok ? "pass" : "fail");
    }
    const aie_vint16_t clamp_input =
        (aie_vint16_t){-32768,-1,0,1,254,255,256,32767};
    const uint8_t clamp_expected[8] = {0,0,0,1,254,255,255,255};
    store_u8x8(clamp_input, vector);
    if (memcmp(vector, clamp_expected, 8)) arithmetic_ok = 0;
    {
        const aie_vuint32_t scales={65535,65534,32768,1};
        const aie_vint16_t input={-32768,-32767,-1,0,1,255,32766,32767};
        const aie_vuint16_t absolute=(aie_vuint16_t)_aie128_absh(input);
        uint32_t low[4] __attribute__((aligned(16)));
        uint32_t high[4] __attribute__((aligned(16)));
        int ok=1;
        _aie128_savw(_aie128_wumulhl(scales,absolute),low,0);
        _aie128_savw(_aie128_wumulhh(scales,absolute),high,0);
        for (int i=0;i<4;i++) {
            unsigned l=input[i]<0?-(int)input[i]:input[i];
            unsigned h=input[i+4]<0?-(int)input[i+4]:input[i+4];
            if (low[i]!=scales[i]*l || high[i]!=scales[i]*h) ok=0;
        }
        _aie128_savw((aie_vuint32_t)_aie128_wsmulhl((aie_vint32_t)scales,input),low,0);
        _aie128_savw((aie_vuint32_t)_aie128_wsmulhh((aie_vint32_t)scales,input),high,0);
        for (int i=0;i<4;i++) {
            if (low[i]!=(uint32_t)(scales[i]*(uint32_t)input[i]) ||
                high[i]!=(uint32_t)(scales[i]*(uint32_t)input[i+4])) ok=0;
        }
        minih264_aie128_widen_enabled=ok;
        printf("AIE128_SELFTEST widen=%s\n",ok ? "pass" : "fail; previous kernels fallback");
    }
    /* Independent scalar formulas, including the 65280 reduction bound,
     * opposite byte extremes, odd rounded averages and identical blocks. */
    for (int pattern=0;pattern<12;pattern++) {
        int got[7], expected[7]={0};
        for (int p=0;p<256;p++) {
            a[p]=pattern<2 ? 255*pattern : (uint8_t)(p*71+pattern*13);
            b[p]=pattern<2 ? 255*(1-pattern) : (uint8_t)(p*37+pattern*29);
            scalar[p]=pattern<2 ? a[p] : (uint8_t)(p*11+pattern*41);
            vector[p]=pattern<2 ? b[p] : (uint8_t)(p*53+pattern*7);
            src[p]=pattern<2 ? a[p] : (uint8_t)(p*17+pattern*83);
            int value[7]={b[p],(a[p]+b[p]+1)>>1,scalar[p],
                (a[p]+scalar[p]+1)>>1,(b[p]+scalar[p]+1)>>1,
                vector[p],(vector[p]+b[p]+1)>>1};
            for (int i=0;i<7;i++) {
                int d=value[i]-src[p];
                expected[i]+=d<0?-d:d;
            }
        }
        minih264_aie128_fractional_sad16(a,b,scalar,vector,src,got);
        if (memcmp(got,expected,sizeof(got))) fractional_ok=0;
    }
    minih264_aie128_fractional_enabled=fractional_ok;
    printf("AIE128_SELFTEST fractional7=%s\n",
        fractional_ok ? "pass" : "fail; previous search fallback");
    /* Exercise the maximum packed-reduction value on the real target too. */
    memset(a, 0, sizeof(a));
    memset(b, 255, sizeof(b));
    if (minih264_aie128_sad_block(a, 16, b, 16, 16, 16) != 65280 ||
        minih264_aie128_sad16x16(a, 16, b) != 65280 ||
        minih264_aie128_sad_block(a, 16, b, 16, 8, 16) != 32640)
        sad_ok = 0;
    {
        const aie_vint32_t word_input = (aie_vint32_t){-1000000,0,255,1000000};
        uint32_t word_output[4] __attribute__((aligned(IM_SIMD_MINIH264_AIE_ALIGN)));
        _aie128_savw(_aie128_satsuwb(word_input), word_output, 0);
        if (word_output[0] || word_output[1] || word_output[2] != 255 ||
            word_output[3] != 255) arithmetic_ok = 0;
    }

    for (y = 0; y < 16; y++) {
        for (x = 0; x < 16; x++) {
            a[y * 16 + x] = (uint8_t)(x * 11 + y * 17 + x * y);
            b[y * 16 + x] = (uint8_t)(x * 7 + y * 13 + 29);
        }
    }
    for (y = 0; y < 32; y++)
        for (x = 0; x < 32; x++)
            src[y * 32 + x] = (uint8_t)(x * 9 + y * 23 + x * y * 3 + 17);
    {
        uint8_t taps[48];
        int16_t actual[16] __attribute__((aligned(16)));
        int ok=1;
        minih264_aie128_filter_pairs_enabled=1;
        for (int seed=0;seed<64 && ok;seed++) {
            for (int i=0;i<48;i++) taps[i]=seed<2 ? seed*255 : (uint8_t)(seed*97+i*71);
            aie_vint16_t lo,hi;
            filter6_u8x16(taps+(seed&15),&lo,&hi);
            _aie128_savh((aie_vuint16_t)lo,actual,0);
            _aie128_savh((aie_vuint16_t)hi,actual+8,0);
            for (int i=0;i<16;i++) {
                const uint8_t *p=taps+(seed&15)+i;
                int expected=p[0]-5*p[1]+20*p[2]+20*p[3]-5*p[4]+p[5];
                if (actual[i]!=expected) ok=0;
            }
        }
        minih264_aie128_filter_pairs_enabled=ok && IM_SIMD_MINIH264_AIE128_FILTER_PAIRS;
        printf("AIE128_SELFTEST filter_pairs=%s\n",ok ? "pass" : "fail; legacy six-tap fallback");
    }
    /* Validate the fused cost and its rejection boundary on real hardware. */
    for (width = 8; width <= 16; width += 8) {
        int exact = 0, got, threshold;
        for (y = 0; y < 16; y++) for (x = 0; x < width; x++) {
            int d = ((a[y*16+x] + b[y*16+x] + 1) >> 1) - src[y*16+x];
            exact += d < 0 ? -d : d;
        }
        got = minih264_aie128_average_sad(a, b, src, width, 16, exact + 1);
        if (got != exact) arithmetic_ok = 0;
        for (threshold = 1; threshold <= exact; threshold += 101) {
            got = minih264_aie128_average_sad(a, b, src, width, 16, threshold);
            if (got < threshold) arithmetic_ok = 0;
        }
    }
    for (y = 0; y < 16; y++) {
        int row = 0;
        for (x = 0; x < 16; x++)
            row += (a[y * 16 + x] > b[y * 16 + x] ?
                    a[y * 16 + x] - b[y * 16 + x] :
                    b[y * 16 + x] - a[y * 16 + x]);
        if (y == 7)
            scalar_sad[0] = row;
        else if (y == 15)
            scalar_sad[2] = row;
    }
    for (y = 0; y < 16; y++) {
        int row0 = 0, row1 = 0;
        for (x = 0; x < 8; x++) {
            row0 += (a[y * 16 + x] > b[y * 16 + x] ?
                     a[y * 16 + x] - b[y * 16 + x] :
                     b[y * 16 + x] - a[y * 16 + x]);
            row1 += (a[y * 16 + 8 + x] > b[y * 16 + 8 + x] ?
                     a[y * 16 + 8 + x] - b[y * 16 + 8 + x] :
                     b[y * 16 + 8 + x] - a[y * 16 + 8 + x]);
        }
        if (y < 8) {
            scalar_sad[0] = (y ? scalar_sad[0] : 0) + row0;
            scalar_sad[1] = (y ? scalar_sad[1] : 0) + row1;
        } else {
            scalar_sad[2] = (y > 8 ? scalar_sad[2] : 0) + row0;
            scalar_sad[3] = (y > 8 ? scalar_sad[3] : 0) + row1;
        }
    }
    minih264_aie128_sad_mb_8x8(a, 16, b, sad);
    if (minih264_aie128_sad16x16(a,16,b) !=
        scalar_sad[0]+scalar_sad[1]+scalar_sad[2]+scalar_sad[3]) sad_ok=0;
    if (memcmp(sad, scalar_sad, sizeof(sad)) != 0) {
        sad_ok = 0;
        printf("AIE128_SELFTEST sad FAIL %d/%d/%d/%d exp %d/%d/%d/%d\n",
               sad[0], sad[1], sad[2], sad[3],
               scalar_sad[0], scalar_sad[1], scalar_sad[2], scalar_sad[3]);
    }

    for (width = 8; width <= 16; width += 8) {
        for (dy = 0; dy < 4; dy++) {
            for (dx = 0; dx < 4; dx++) {
                memset(scalar, 0, sizeof(scalar));
                memset(vector, 0, sizeof(vector));
                scalar_qpel_luma(src + 8 * 32 + 8, 32, scalar,
                                 width, 16, dx, dy);
                minih264_aie128_qpel_luma(src + 8 * 32 + 8, 32, vector,
                                          width, 16, dx, dy);
                for (y = 0; y < 16 && qpel_ok; y++) {
                    for (x = 0; x < width; x++) {
                        if (scalar[y * 16 + x] != vector[y * 16 + x]) {
                            printf("AIE128_SELFTEST qpel FAIL w=%d dx=%d dy=%d "
                                   "at=%d,%d exp=%d got=%d\n",
                                   width, dx, dy, x, y,
                                   scalar[y * 16 + x], vector[y * 16 + x]);
                            qpel_ok = 0;
                            break;
                        }
                    }
                }
            }
        }
    }
    /* The search consumes both results, including negative vertical half-pel
     * directions (horizontal origin is then one row below diagonal origin). */
    for (width = 8; width <= 16; width += 8) {
        int height, offset;
        for (height = 8; height <= 16; height += 8) for (offset = 0; offset <= 1; offset++) {
            const uint8_t *p = src + 8*32 + 8;
            memset(a, 0xa5, sizeof(a)); memset(b, 0xa5, sizeof(b));
            memset(scalar, 0xa5, sizeof(scalar)); memset(vector, 0xa5, sizeof(vector));
            scalar_qpel_luma(p + offset*32, 32, scalar, width, height, 2, 0);
            scalar_qpel_luma(p, 32, vector, width, height, 2, 2);
            minih264_aie128_hpel_pair(p, 32, a, b, width, height, offset);
            if (memcmp(a, scalar, sizeof(a)) || memcmp(b, vector, sizeof(b))) pair_ok = 0;
        }
    }
    printf("AIE128_SELFTEST hpel_pair=%s\n", pair_ok ? "pass" : "fail");
    {
        int ok=frame_hpel_selftest(src,a,b,scalar,vector,a);
        printf("AIE128_SELFTEST frame_hpel=%s\n",ok ? "pass" : "fail");
        pair_ok &= ok;
    }
    {
        uint8_t support[32*32] __attribute__((aligned(16)));
        int ok=pair_ok;
        for (int trial=0;trial<24;trial++) {
            for (int yy=0;yy<32;yy++) for (int xx=0;xx<32;xx++)
                support[yy*32+xx]=trial<8 ? (trial*17+xx*71) :
                    trial<16 ? (trial*13+yy*57) : (xx*71+yy*57);
            const uint8_t *p=support+4*32+4;
            int xo=trial&1,yo=(trial>>1)&1;
            int axis=minih264_aie128_hpel_axis16(p,32,a,b,vector,xo,yo);
            if ((trial<16)!=!!axis) {ok=0;break;}
            if (!axis) continue;
            scalar_qpel_luma(p+yo*32,32,scalar,16,16,2,0);
            if (memcmp(a,scalar,256)) ok=0;
            scalar_qpel_luma(p+xo,32,scalar,16,16,0,2);
            if (memcmp(b,scalar,256)) ok=0;
            scalar_qpel_luma(p,32,scalar,16,16,2,2);
            if (memcmp(vector,scalar,256)) ok=0;
        }
        minih264_aie128_hpel_axis_enabled=IM_SIMD_MINIH264_AIE128_HPEL_AXIS && ok;
        printf("AIE128_SELFTEST hpel_axis=%s\n",ok ? "pass" : "fail; full filter fallback");
    }
    {
        int ok=1;
        for (unsigned seed=0;seed<128;seed++) {
            uint32_t r[4],p[4];
            int expected=0;
            for (int i=0;i<4;i++) {
                r[i]=seed<2 ? seed*0xffffffffu : seed*173719u+i*0x7543971u;
                p[i]=seed<2 ? ~r[i] : seed*7147931u+i*0x3592341u;
                for (int k=0;k<4;k++) {
                    int d=(int)((r[i]>>(k*8))&255)-(int)((p[i]>>(k*8))&255);
                    expected+=d<0 ? -d : d;
                }
            }
            if (minih264_aie128_sad4_words(r[0],r[1],r[2],r[3],
                p[0],p[1],p[2],p[3])!=expected) ok=0;
        }
        minih264_aie128_sad4_enabled=ok;
        printf("AIE128_SELFTEST intra4_sad=%s\n",ok ? "pass" : "fail; scalar fallback");
    }
    {
        int ok=1;
        uint8_t input[256] __attribute__((aligned(16))),edge[16];
        uint32_t candidates[9][4] __attribute__((aligned(16)));
        uint8_t modes[9]={2,0,3,7,1,8,4,6,5};
        uint8_t out[64] __attribute__((aligned(16))),expected[64] __attribute__((aligned(16)));
        minih264_aie128_intra_score_enabled=1;
        for (unsigned trial=0;trial<48 && ok;trial++) {
            for (int n=0;n<256;n++) input[n]=(uint8_t)(n*37+trial*19);
            for (int n=0;n<16;n++) edge[n]=(uint8_t)(n*71+trial*23);
            for (int mode=0;mode<3;mode++) {
                int dc=mode==2 ? (int)((trial*37)&255):-1,exact=0;
                for (int y=0;y<16;y++) for (int x=0;x<16;x++) {
                    int d=input[y*16+x]-(dc>=0 ? dc:edge[mode==1 ? y:x]);
                    exact+=d<0 ? -d:d;
                }
                int limits[5]={0,1,exact,exact+1,65536};
                for (int k=0;k<5;k++) {
                    int sad=minih264_aie128_intra16_sad_limit(input,edge,mode==1,dc,limits[k]);
                    if (exact<limits[k] ? sad!=exact:sad<limits[k]) ok=0;
                }
            }
            for (int n=0;n<9;n++) for (int r=0;r<4;r++)
                candidates[n][r]=trial<2 ? trial*0xffffffffu : (trial+r*7+n*31)*2654435761u;
            memset(out,0xa5,sizeof(out));memcpy(expected,out,sizeof(out));
            int count=1+trial%9,mpred=trial%9,penalty=trial*3;
            minih264_aie128_intra_score_enabled=0;
            int scalar=minih264_aie128_intra4_batch(input,expected,candidates,modes,count,mpred,penalty);
            minih264_aie128_intra_score_enabled=1;
            int vector=minih264_aie128_intra4_batch(input,out,candidates,modes,count,mpred,penalty);
            if (scalar!=vector || memcmp(out,expected,sizeof(out))) ok=0;
        }
        minih264_aie128_intra_score_enabled=ok;
        printf("AIE128_SELFTEST intra_score=%s\n",ok ? "pass":"fail; previous/scalar fallback");
    }
    {
        int ok=1;
        uint32_t mv[4],current;
        for (unsigned seed=0;seed<65536 && ok;seed++) {
            unsigned r=seed*2654435761u+0x7a31c5e9u;
            for (int n=0;n<4;n++) {
                r=r*1664525u+1013904223u;
                mv[n]=seed<8 ? ((r&1) ? 0x7fff8000u : 0x80007fffu) : r;
            }
            current=seed<8 ? (seed&1 ? 0x7fff8000u : 0x80007fffu) :
                r*1103515245u;
            unsigned got=minih264_aie128_mv_flags4(mv,current);
            for (int n=0;n<4;n++) {
                int x=(int16_t)mv[n],y=(int16_t)(mv[n]>>16);
                int cx=(int16_t)current,cy=(int16_t)(current>>16);
                int dx=x-cx,dy=y-cy;
                int differs=(dx<0?-dx:dx)>3 || (dy<0?-dy:dy)>3;
                if ((uint8_t)(got>>(8*n))!=(differs?1:0)) ok=0;
            }
        }
        minih264_aie128_mv_pack_enabled=ok && IM_SIMD_MINIH264_AIE128_MV_PACK;
        printf("AIE128_SELFTEST mv_flags4=%s\n",ok ? "pass" : "fail; scalar strength fallback");
    }
    {
        int ok=1;
        for (int trial=0;trial<512 && ok;trial++) {
            int limit=trial<16 ? trial*4369 : (trial*7919)&65535;
            for (int n=0;n<256;n++) {
                a[n]=(uint8_t)(n*71+trial*29);
                b[n]=(uint8_t)(n*37+trial*53);
            }
            int exact=minih264_aie128_sad16x16(a,16,b);
            int got=minih264_aie128_sad16x16_limit(a,16,b,limit);
            if (got>exact || (exact<limit && got!=exact) ||
                (exact>=limit && got<limit)) ok=0;
        }
        minih264_aie128_cand_limit_enabled=ok && IM_SIMD_MINIH264_AIE128_CAND_LIMIT;
        printf("AIE128_SELFTEST sad_limit=%s\n",ok ? "pass" : "fail; full candidate fallback");
    }
    {
        minih264_aie128_hpel_cache cache;
        int ok=pair_ok && minih264_aie128_widen_enabled;
        minih264_aie128_hpel_reuse_enabled=ok;
        /* Check all seed fractions, exact hits, partial overlaps, different
         * columns, empty caches and both vertical directions. */
        for (int sx=0;sx<4 && ok;sx++) for (int sy=0;sy<4 && ok;sy++) {
            const uint8_t *p=src+5*32+5;
            memset(a,0xa5,sizeof(a)); memcpy(b,a,sizeof(a));
            minih264_aie128_qpel_seed(p,32,a,sx,sy,&cache);
            scalar_qpel_luma(p,32,b,16,16,sx,sy);
            if (memcmp(a,b,sizeof(a))) {ok=0;break;}
            for (int offset=0;offset<2 && ok;offset++)
            for (int shift=-2;shift<=2 && ok;shift++) {
                const uint8_t *q=p+shift*32+(shift&1);
                minih264_aie128_hpel_pair_reuse(q,32,a,b,offset,&cache);
                minih264_aie128_hpel_pair(q,32,scalar,vector,16,16,offset);
                if (memcmp(a,scalar,sizeof(a)) || memcmp(b,vector,sizeof(b))) ok=0;
            }
        }
        minih264_aie128_hpel_reuse_enabled=ok && IM_SIMD_MINIH264_AIE128_HPEL_REUSE;
        printf("AIE128_SELFTEST hpel_reuse=%s\n",ok ? "pass" : "fail; uncached fallback");
    }
    {
        minih264_aie128_hpel_cache cache;
        int ok=1;
        minih264_aie128_hpel_shift_enabled=1;
        for (int trial=0;trial<16 && ok;trial++) {
            for (int i=0;i<(int)sizeof(src);i++)
                src[i]=trial<2 ? trial*255 : (uint8_t)(i*71+trial*193);
            const uint8_t *p=src+6*32+6;
            minih264_aie128_qpel_seed(p,32,a,1,0,&cache);
            for (int shift=-1;shift<=1 && ok;shift++) {
                const uint8_t *q=p+(trial%3-1)*32+shift;
                int xo=trial&1,yo=(trial>>1)&1;
                minih264_aie128_hpel_triplet(q,32,a,b,vector,xo,yo,&cache);
                scalar_qpel_luma(q+yo*32,32,scalar,16,16,2,0);
                if (memcmp(a,scalar,256)) ok=0;
                scalar_qpel_luma(q+xo,32,scalar,16,16,0,2);
                if (memcmp(b,scalar,256)) ok=0;
                scalar_qpel_luma(q,32,scalar,16,16,2,2);
                if (memcmp(vector,scalar,256)) ok=0;
                cache.count=0;
                minih264_aie128_hpel_triplet(q,32,a,b,vector,xo,yo,&cache);
                scalar_qpel_luma(q+yo*32,32,scalar,16,16,2,0);
                if (memcmp(a,scalar,256)) ok=0;
                scalar_qpel_luma(q+xo,32,scalar,16,16,0,2);
                if (memcmp(b,scalar,256)) ok=0;
                scalar_qpel_luma(q,32,scalar,16,16,2,2);
                if (memcmp(vector,scalar,256)) ok=0;
                cache.count=16;
            }
        }
        minih264_aie128_hpel_triplet_enabled=ok && IM_SIMD_MINIH264_AIE128_HPEL_TRIPLET;
        minih264_aie128_hpel_shift_enabled=ok && IM_SIMD_MINIH264_AIE128_HPEL_SHIFT;
        printf("AIE128_SELFTEST hpel_triplet_shift=%s\n",ok ? "pass" : "fail; previous filter fallback");
    }
    {
        minih264_aie128_hpel_cache cache0,cache1;
        int ok=1,sad0[4],sad1[4];
        minih264_aie128_skip_fused_enabled=1;
        for (int seed=0;seed<8 && ok;seed++) {
            for (int i=0;i<(int)sizeof(src);i++)
                src[i]=seed<2 ? seed*255 : (uint8_t)(i*71+seed*193);
            for (int i=0;i<256;i++) scalar[i]=(uint8_t)(i*73+seed*109);
            for (int sy=0;sy<4 && ok;sy++) for (int sx=0;sx<4 && ok;sx++) {
                const uint8_t *p=src+5*32+5;
                memset(&cache0,0,sizeof(cache0));memset(&cache1,0,sizeof(cache1));
                minih264_aie128_qpel_seed(p,32,a,sx,sy,&cache0);
                int total0=minih264_aie128_sad_mb_8x8(a,16,scalar,sad0);
                int total1=minih264_aie128_qpel_seed_sad(p,32,b,sx,sy,&cache1,scalar,sad1);
                if (total0!=total1 || memcmp(a,b,256) || memcmp(sad0,sad1,sizeof(sad0)) ||
                    memcmp(&cache0,&cache1,sizeof(cache0))) ok=0;
            }
        }
        minih264_aie128_skip_fused_enabled=ok;
        printf("AIE128_SELFTEST skip_fused=%s\n",ok ? "pass" : "fail; separate fallback");
    }
    {
        int ok=pair_ok && qpel_ok && minih264_aie128_widen_enabled;
        minih264_aie128_hpel_cache cache,raw;
        for (int trial=0;trial<64 && ok;trial++) {
            for (int n=0;n<(int)sizeof(src);n++)
                src[n]=trial<2 ? trial*255 : (uint8_t)(n*71+trial*137);
            for (int n=0;n<256;n++) scalar[n]=(uint8_t)(n*37+trial*29);
            const uint8_t *p=src+5*32+5;
            minih264_aie128_qpel_seed(p,32,a,1,0,&cache);
            const uint8_t *q=p+(trial%5-2)*32+(trial%3-1);
            minih264_aie128_hpel_horizontal_reuse(q,32,a,&cache,&raw);
            scalar_qpel_luma(q,32,b,16,16,2,0);
            if (memcmp(a,b,256)) {ok=0;break;}
            scalar_qpel_luma(q,32,vector,16,16,2,2);
            int expected[2]={0},got[2];
            for (int n=0;n<256;n++) {
                int d=vector[n]-scalar[n];
                int av=((vector[n]+a[n]+1)>>1)-scalar[n];
                expected[0]+=d<0 ? -d:d;expected[1]+=av<0 ? -av:av;
            }
            int limit=trial%3 ? 500:65536;
            int complete=minih264_aie128_diagonal_limit(q,32,b,a,scalar,
                &raw,limit,limit,got);
            if (complete ? memcmp(b,vector,256) || memcmp(got,expected,sizeof(got)) :
                (expected[0]<limit || expected[1]<limit)) ok=0;
            int five[5],seven[7];
            minih264_aie128_fractional_sad5(a,b,vector,scalar,five);
            minih264_aie128_fractional_sad16(a,b,vector,vector,scalar,seven);
            if (memcmp(five,seven,sizeof(five))) ok=0;
        }
        minih264_aie128_lazy_enabled=ok && IM_SIMD_MINIH264_AIE128_LAZY_SUBPEL;
        printf("AIE128_SELFTEST lazy_subpel=%s\n",ok ? "pass":"fail; full subpel fallback");
    }
    {
        int ok=1;
        minih264_aie128_hpel_cache cache;
        for (int trial=0;trial<32;trial++) {
            int run=1+trial%16,offset=trial&1;
            for (int r=0;r<32;r++) for (int c=0;c<32;c++)
                src[r*32+c]=(uint8_t)(c*71+(r/run)*43);
            if (trial&2) src[(trial%21)*32+3+trial%17]^=127;
            const uint8_t *p=src+2*32+2;
            minih264_aie128_hpel_pair(p,32,a,b,16,16,offset);
            scalar_qpel_luma(p+offset*32,32,scalar,16,16,2,0);
            if (memcmp(a,scalar,256)) ok=0;
            scalar_qpel_luma(p,32,scalar,16,16,2,2);
            if (memcmp(b,scalar,256)) ok=0;
            int dx=1+trial%3,sad4[4],expected[4]={0};
            for (int n=0;n<256;n++) vector[n]=(uint8_t)(n*31+trial);
            minih264_aie128_qpel_seed_sad(p,32,a,dx,0,&cache,vector,sad4);
            scalar_qpel_luma(p,32,scalar,16,16,dx,0);
            for (int r=0;r<16;r++) for (int c=0;c<16;c++) {
                int diff=(int)scalar[r*16+c]-vector[r*16+c];
                expected[2*(r/8)+c/8]+=diff<0 ? -diff:diff;
            }
            if (memcmp(a,scalar,256) || memcmp(sad4,expected,sizeof(expected))) ok=0;
        }
        arithmetic_ok &= ok;
        printf("AIE128_SELFTEST filter_repeat=%s\n",ok ? "pass":"fail; initialization refused");
    }
    {
        int ok=1;
        uint8_t output[3][256],expected[3][256];
        minih264_aie128_hpel_cache cache;
        int got[7],exact[7];
        const uint8_t *p=src+4*32+4;
        for (int trial=0;trial<12;trial++) {
            int primary_x=trial&1,ox=(trial>>1)&1,oy=(trial>>2)&1;
            cache.count=0;
            if (trial%3) {
                cache.origin=p+(trial%3==1 ? 0:1);cache.stride=32;cache.count=16;
                cache.source_x=trial%3==1 ? 0:1;cache.source_y=0;
                for (int y=0;y<16;y++) for (int x=0;x<16;x++) {
                    const uint8_t *q=cache.origin+y*32+x-2;
                    cache.rows[y][x]=q[0]-5*q[1]+20*q[2]+20*q[3]-5*q[4]+q[5];
                }
            }
            scalar_qpel_luma(p+oy*32,32,expected[0],16,16,2,0);
            scalar_qpel_luma(p+ox,32,expected[1],16,16,0,2);
            scalar_qpel_luma(p,32,expected[2],16,16,2,2);
            memcpy(output[1],expected[1],256);
            minih264_aie128_fractional_fused16(p,32,a,b,output[0],output[1],output[2],
                primary_x,oy,0,0,&cache,got);
            minih264_aie128_fractional_sad16(a,expected[primary_x ? 0:1],
                expected[primary_x ? 1:0],expected[2],b,exact);
            if (memcmp(output,expected,sizeof(output)) || memcmp(got,exact,sizeof(got))) ok=0;
        }
        minih264_aie128_fractional_fused_enabled=ok && IM_SIMD_MINIH264_AIE128_FRACTIONAL_FUSED;
        printf("AIE128_SELFTEST fractional_fused=%s\n",ok ? "pass":"fail; separate score fallback");
    }
    for (dy = 0; dy < 8; dy++) {
        for (dx = 0; dx < 8; dx++) {
            const uint8_t *p = src + 8 * 32 + 8;
            int a = (8-dx)*(8-dy), b = dx*(8-dy);
            int c = (8-dx)*dy, d = dx*dy;
            minih264_aie128_chroma8(p, 32, vector, 8, dx, dy);
            for (y = 0; y < 8; y++) for (x = 0; x < 8; x++) {
                int value = (a*p[y*32+x] + b*p[y*32+x+1] +
                             c*p[(y+1)*32+x] + d*p[(y+1)*32+x+1] + 32) >> 6;
                if (vector[y*16+x] != value) arithmetic_ok = 0;
            }
        }
    }
    /* Check rounded byte averaging, including destination/source aliasing. */
    for (dy = 0; dy < 256; dy++) {
        for (dx = 0; dx < 256; dx += 16) {
            memset(a, dy, 16);
            for (x = 0; x < 16; x++) b[x] = dx + x;
            minih264_aie128_average(a, b, 16, a, 16, 1);
            for (x = 0; x < 16; x++)
                if (a[x] != (dy + dx + x + 1) / 2) arithmetic_ok = 0;
        }
    }
    {
        int height, alias;
        for (width=8;width<=16;width+=8) for (height=8;height<=16;height+=8)
        for (alias=0;alias<3;alias++) {
            int expected_sad=0, got_sad;
            uint8_t *dst=alias==0?vector:alias==1?a:b;
            for (x=0;x<256;x++) {
                a[x]=(uint8_t)(x*71+17); b[x]=(uint8_t)(x*37+43);
                scalar[x]=(uint8_t)(x*13+91); vector[x]=0xa5;
            }
            memcpy(src,dst,256);
            for (y=0;y<height;y++) for (x=0;x<width;x++) {
                int p=y*16+x, v=(a[p]+b[p]+1)>>1, d=v-scalar[p];
                src[p]=(uint8_t)v; expected_sad+=d<0?-d:d;
            }
            got_sad=minih264_aie128_average_store_sad(a,b,dst,scalar,width,height);
            if (got_sad!=expected_sad || memcmp(src,dst,256)) arithmetic_ok=0;
        }
    }
    printf("AIE128_SELFTEST sad=%s qpel=%s arithmetic=%s\n",
           sad_ok ? "pass" : "fail", qpel_ok ? "pass" : "fail",
           arithmetic_ok ? "pass" : "fail");
#if IM_SIMD_MINIH264_AIE128_ROW_RUNS
    minih264_aie128_row_runs_enabled=row_runs_selftest();
    printf("AIE128_SELFTEST row_runs=%s\n",minih264_aie128_row_runs_enabled ?
        "pass":"fail; full-filter fallback");
#endif
    return sad_ok && qpel_ok && arithmetic_ok && pair_ok;
}

/* The speed>=1 16x16 path updates both 4x4 matrices with one MV. Seven
 * exact stores replace twenty-eight scalar writes; the generic predictor
 * and deblock loops remain for slower partition modes. Keep this helper
 * last so the established hot-kernel addresses stay unchanged. */
void minih264_aie128_mv_matrix_put16(uint32_t *mv_pred, uint32_t *mvtop,
    uint32_t *dfmv, uint32_t mv)
{
    uint32_t corner=mvtop[3];
    aie_vuint32_t value=(aie_vuint32_t)_aie128_mfcpuw((int32_t)mv);
    _aie128_savw(value,mv_pred,0);
    _aie128_savw(value,mv_pred+4,0);
    _aie128_savw(value,mvtop,0);
    mv_pred[4]=corner;

    dfmv+=5;
    _aie128_savw(value,dfmv,0);
    _aie128_savw(value,dfmv+5,0);
    _aie128_savw(value,dfmv+10,0);
    _aie128_savw(value,dfmv+15,0);
}
