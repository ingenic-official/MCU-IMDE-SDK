#ifndef IM_SIMD_MINIH264_AIE128_H
#define IM_SIMD_MINIH264_AIE128_H

#include <stdint.h>
#include <riscv_aie.h>

#ifndef IM_SIMD_MINIH264_AIE128_CHROMA_PAIR
#define IM_SIMD_MINIH264_AIE128_CHROMA_PAIR 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_SKIP_ALIAS
/* Keep the fractional skip predictor in its immutable scratch block and
 * redirect pbest to it after validation. */
#define IM_SIMD_MINIH264_AIE128_SKIP_ALIAS 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_VERTICAL_FUSED
/* Only 220 seed calls on the VGA workload; retain as an isolated option
 * until the target shows that its code footprint is worthwhile. */
#define IM_SIMD_MINIH264_AIE128_VERTICAL_FUSED 0
#endif
#ifndef IM_SIMD_MINIH264_AIE128_LUMA_FASTPATH
#define IM_SIMD_MINIH264_AIE128_LUMA_FASTPATH 1
#endif
extern int minih264_aie128_chroma_pair_enabled;
/* Fixed 16x16 predictor and deblock-MV matrices. */
void minih264_aie128_mv_matrix_put16(uint32_t *mv_pred, uint32_t *mvtop,
    uint32_t *dfmv, uint32_t mv);
/* Independent chroma planes, U in byte lanes 0..7 and V in 8..15. */
void minih264_aie128_deblock_chroma_pair(uint8_t *u,int u_stride,
    uint8_t *v,int v_stride,int alpha,int beta,const uint8_t *thr,
    const uint8_t *strength,int vertical);
void __attribute__((visibility("hidden"))) minih264_aie128_deblock_luma_v16(uint8_t *pix,int stride,
    int alpha,int beta,const uint8_t *thr,const uint8_t *strength);
void __attribute__((visibility("hidden"))) minih264_aie128_deblock_luma_h16(uint8_t *pix,int stride,
    int alpha,int beta,const uint8_t *thr,const uint8_t *strength);

#ifndef IM_SIMD_MINIH264_AIE128_DEBLOCK_PREFLIGHT
#define IM_SIMD_MINIH264_AIE128_DEBLOCK_PREFLIGHT 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_FILTER_PAIRS
#define IM_SIMD_MINIH264_AIE128_FILTER_PAIRS 0
#endif
#ifndef IM_SIMD_MINIH264_AIE128_DIAMOND_RESIDENT
#define IM_SIMD_MINIH264_AIE128_DIAMOND_RESIDENT 0
#endif
#ifndef IM_SIMD_MINIH264_AIE128_ZERO_CAVLC
#define IM_SIMD_MINIH264_AIE128_ZERO_CAVLC 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_HPEL_AXIS
#define IM_SIMD_MINIH264_AIE128_HPEL_AXIS 0
#endif
#ifndef IM_SIMD_MINIH264_AIE128_DEAD_COEFF
#define IM_SIMD_MINIH264_AIE128_DEAD_COEFF 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_DEBLOCK_FLAT
#define IM_SIMD_MINIH264_AIE128_DEBLOCK_FLAT 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_SHUFFLE_DEST
#define IM_SIMD_MINIH264_AIE128_SHUFFLE_DEST 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_MODE16
#define IM_SIMD_MINIH264_AIE128_MODE16 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_EDGE_SAVE
#define IM_SIMD_MINIH264_AIE128_EDGE_SAVE 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_STRENGTH_PACK
#define IM_SIMD_MINIH264_AIE128_STRENGTH_PACK 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_RESIDUAL_BOUND
#define IM_SIMD_MINIH264_AIE128_RESIDUAL_BOUND 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_GATHER_PACK
#define IM_SIMD_MINIH264_AIE128_GATHER_PACK 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_FRAME_HPEL
#define IM_SIMD_MINIH264_AIE128_FRAME_HPEL 0
#endif
#ifndef IM_SIMD_MINIH264_AIE128_HPEL_PACK
#define IM_SIMD_MINIH264_AIE128_HPEL_PACK 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_DEBLOCK_WORDS
#define IM_SIMD_MINIH264_AIE128_DEBLOCK_WORDS 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_DEBLOCK_SETUP
#define IM_SIMD_MINIH264_AIE128_DEBLOCK_SETUP 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_DEBLOCK_PLANES
#define IM_SIMD_MINIH264_AIE128_DEBLOCK_PLANES 0
#endif
#ifndef IM_SIMD_MINIH264_AIE128_DEBLOCK_VFLAT
#define IM_SIMD_MINIH264_AIE128_DEBLOCK_VFLAT 0
#endif
#ifndef IM_SIMD_MINIH264_AIE128_SCORE2
#define IM_SIMD_MINIH264_AIE128_SCORE2 0
#endif
#ifndef IM_SIMD_MINIH264_AIE128_HPEL_TRIPLET
/* Opt-in only: the byte-window implementation repeats widening; the
 * widened-window alternative spills on S10. Require target A/B first. */
#define IM_SIMD_MINIH264_AIE128_HPEL_TRIPLET 0
#endif
#ifndef IM_SIMD_MINIH264_AIE128_HPEL_SHIFT
#define IM_SIMD_MINIH264_AIE128_HPEL_SHIFT 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_HPEL_COORD_MATCH
#define IM_SIMD_MINIH264_AIE128_HPEL_COORD_MATCH 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_FILTER_DIRECT
#define IM_SIMD_MINIH264_AIE128_FILTER_DIRECT 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_MV_PACK
#define IM_SIMD_MINIH264_AIE128_MV_PACK 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_CAND_LIMIT
#define IM_SIMD_MINIH264_AIE128_CAND_LIMIT 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_LAZY_SUBPEL
/* r40 target regression: raw-cache traffic/reductions outweigh pruning. */
#define IM_SIMD_MINIH264_AIE128_LAZY_SUBPEL 0
#endif
#ifndef IM_SIMD_MINIH264_AIE128_RECON_INPLACE
/* Keep frame-direct writes: avoid an extra predictor-to-frame pass. */
#define IM_SIMD_MINIH264_AIE128_RECON_INPLACE 0
#endif
#ifndef IM_SIMD_MINIH264_AIE128_INTRA16_LIMIT
#define IM_SIMD_MINIH264_AIE128_INTRA16_LIMIT 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_INTRA4_BATCH
#define IM_SIMD_MINIH264_AIE128_INTRA4_BATCH 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_RECON_ZERO_ROWS
/* r41 P-frame reconstruction did not improve; retain as an A/B option. */
#define IM_SIMD_MINIH264_AIE128_RECON_ZERO_ROWS 0
#endif
#ifndef IM_SIMD_MINIH264_AIE128_ROUND_SHIFT
#define IM_SIMD_MINIH264_AIE128_ROUND_SHIFT 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_FILTER_UNROLL
#define IM_SIMD_MINIH264_AIE128_FILTER_UNROLL 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_RESIDUAL_REUSE
#define IM_SIMD_MINIH264_AIE128_RESIDUAL_REUSE 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_QUANT_LIVE_PAIRS
#define IM_SIMD_MINIH264_AIE128_QUANT_LIVE_PAIRS 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_FILTER_REPEAT
/* r43 target regression: failed proofs add work to most FIR rows. */
#define IM_SIMD_MINIH264_AIE128_FILTER_REPEAT 0
#endif
#ifndef IM_SIMD_MINIH264_AIE128_RESIDUAL_WSUB
#define IM_SIMD_MINIH264_AIE128_RESIDUAL_WSUB 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_FRACTIONAL_FUSED
#define IM_SIMD_MINIH264_AIE128_FRACTIONAL_FUSED 1
#endif
extern int minih264_aie128_fractional_fused_enabled;
#ifndef IM_SIMD_MINIH264_AIE128_BOUND_STRIP
#define IM_SIMD_MINIH264_AIE128_BOUND_STRIP 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_QUANT_LIVE_DQ
#define IM_SIMD_MINIH264_AIE128_QUANT_LIVE_DQ 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_EDGE_MIRROR
#define IM_SIMD_MINIH264_AIE128_EDGE_MIRROR 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_DEBLOCK_BYTE_PREFLIGHT
#define IM_SIMD_MINIH264_AIE128_DEBLOCK_BYTE_PREFLIGHT 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_ROW_RUNS
/* r46 target: metadata preparation and hot-loop checks cost more than
 * the saved FIR work. Keep the old experiment opt-in, with no allocation
 * or per-frame preparation in the production path. */
#define IM_SIMD_MINIH264_AIE128_ROW_RUNS 0
#endif
#ifndef IM_SIMD_MINIH264_AIE128_DEBLOCK_BYTE_CORE
#define IM_SIMD_MINIH264_AIE128_DEBLOCK_BYTE_CORE 1
#endif
/* Immutable per-reference metadata, NOT a pixel/interpolation cache.
 * Each tile records the exact number of equal preceding 16-byte rows,
 * saturated at 255. A query must cover its ENTIRE horizontal support. */
typedef struct {
    uint8_t *runs;
    const uint8_t *origin;
    int stride, columns, height;
} minih264_aie128_row_runs;
#if IM_SIMD_MINIH264_AIE128_ROW_RUNS
extern int minih264_aie128_row_runs_enabled;
void minih264_aie128_row_runs_build(minih264_aie128_row_runs *map,
    const uint8_t *reference,int stride,int width,int height);
#endif
#ifndef IM_SIMD_MINIH264_AIE128_DIAGONAL_HALF
#define IM_SIMD_MINIH264_AIE128_DIAGONAL_HALF 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_CHROMA_LIVE
#define IM_SIMD_MINIH264_AIE128_CHROMA_LIVE 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_CHROMA_PAIR_INTERP
#define IM_SIMD_MINIH264_AIE128_CHROMA_PAIR_INTERP 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_CHROMA_ZERO_COPY_PAIR
#define IM_SIMD_MINIH264_AIE128_CHROMA_ZERO_COPY_PAIR 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_CPU_BOOST
#define IM_SIMD_MINIH264_AIE128_CPU_BOOST 0
#endif
#ifndef IM_SIMD_MINIH264_AIE128_ASSUME_SELFTEST
/* Production firmware passes the complete startup oracle and feature matrix.
 * Host and fallback builds keep the runtime gates. */
#define IM_SIMD_MINIH264_AIE128_ASSUME_SELFTEST 0
#endif
#if IM_SIMD_MINIH264_AIE128_ASSUME_SELFTEST
/* Use only for capabilities that startup proved true on this exact target
 * CPU and whose enabled implementation is the production golden path. */
#define IM_SIMD_MINIH264_AIE128_TARGET_TRUE(gate) 1
#else
#define IM_SIMD_MINIH264_AIE128_TARGET_TRUE(gate) (gate)
#endif
#ifndef IM_SIMD_MINIH264_AIE128_CHROMA_SPAN
#define IM_SIMD_MINIH264_AIE128_CHROMA_SPAN 1
#endif
unsigned minih264_aie128_chroma_span_limit(const uint16_t *qdat);
unsigned minih264_aie128_chroma8x4_span(const uint8_t *inp,const uint8_t *pred,
    int stride,int16_t *qv,const uint16_t *qdat,int16_t *dc,unsigned span);
#ifndef IM_SIMD_MINIH264_AIE128_SEARCH_FLOOR
#define IM_SIMD_MINIH264_AIE128_SEARCH_FLOOR 1
#endif
#ifndef IM_SIMD_MINIH264_AIE128_CHROMA_DC_RECON
/* Golden workload: only 1036/176090 planes take this path (0.59%).
 * Keep it opt-in until a target A/B justifies the extra hot-path branch. */
#define IM_SIMD_MINIH264_AIE128_CHROMA_DC_RECON 0
#endif
void minih264_aie128_chroma_dc8x8(uint8_t *out,int stride,uint8_t *pred,
    const int16_t *qv,int mirror);
/* Only AC blocks selected by the returned mask are live. DC is always
 * written separately for the caller's exact chroma Hadamard/quantizer. */
unsigned minih264_aie128_chroma8x4_live(const uint8_t *inp,const uint8_t *pred,
    int stride,int16_t *qv,const uint16_t *qdat,int16_t *dc);
/* Predictor is dead after quantization. Mirror only the reconstructed
 * boundary words there, while retaining the original direct frame stores. */
void minih264_aie128_reconstruct4x4_edges(uint8_t *out, int stride,
    uint8_t *pred, int16_t *dq, int right);
/* Two full-width adjacent 8x8 groups; dead qv/dq remains unobservable. */
unsigned minih264_aie128_inter16x8_bound(const uint8_t *inp,
    const uint8_t *pred, int stride, int16_t *qv,
    const uint16_t *qdat, unsigned limit);
unsigned minih264_aie128_inter16x16_bound(const uint8_t *inp,
    const uint8_t *pred, int stride, int16_t *qv,
    const uint16_t *qdat, unsigned limit);
void minih264_aie128_copy_zero_rows(uint8_t *out, int stride,
    const uint8_t *pred, int width);
extern int minih264_aie128_lazy_enabled;
extern int minih264_aie128_intra_score_enabled;
/* Return exact SAD if below limit; otherwise any value >= limit suffices.
 * The chosen predictor is not materialized until the caller accepts it. */
int minih264_aie128_intra16_sad_limit(const uint8_t *input,
    const uint8_t *edge, int horizontal, int dc, int limit);
/* Candidates are packed 4x4 rows in original (strict-<) evaluation order. */
int minih264_aie128_intra4_batch(const uint8_t *input, uint8_t *predictor,
    const uint32_t candidates[9][4], const uint8_t modes[9],
    int count, int predicted_mode, int penalty);

/* Integer-search state. Cache truncation and 0xffff sentinels are part of
 * the original direction-selection algorithm, not approximate SADs. */
typedef struct {
    int16_t x,y,pred_x,pred_y,tl_x,tl_y,br_x,br_y;
    uint16_t cache[8];
    int cost;
} minih264_aie128_diamond_state;
void minih264_aie128_diamond16(const uint8_t *ref, int stride,
    const uint8_t *input, int lambda, minih264_aie128_diamond_state *state);
extern int minih264_aie128_diamond_enabled;

void minih264_aie128_init(void);
/* Set by the startup scalar comparison; keep the previous search on failure. */
extern int minih264_aie128_fractional_enabled;
extern int minih264_aie128_widen_enabled;
extern int minih264_aie128_word_shuffle_enabled;
extern int minih264_aie128_half_pack_enabled;
extern int minih264_aie128_hpel_reuse_enabled;
extern int minih264_aie128_filter_pairs_enabled;
extern int minih264_aie128_sad4_enabled;
extern int minih264_aie128_skip_fused_enabled;
extern int minih264_aie128_hpel_axis_enabled;
extern int minih264_aie128_deblock_flat_enabled;
extern int minih264_aie128_edge_save_enabled;
extern int minih264_aie128_residual_bound_enabled;
extern int minih264_aie128_deblock_words_enabled;
extern int minih264_aie128_hpel_triplet_enabled;
extern int minih264_aie128_hpel_shift_enabled;
extern int minih264_aie128_mv_pack_enabled;
extern int minih264_aie128_cand_limit_enabled;
/* Encoder motion vectors are signed int16 pairs. Return four bytes, each
 * 1 when |dx|>3 or |dy|>3 from current, in source order. */
unsigned minih264_aie128_mv_flags4(const uint32_t mvs[4], uint32_t current);
void minih264_aie128_deblock_tc0(const uint8_t *lut,
    const uint8_t *left_lut, const uint8_t *top_lut,
    const uint8_t *strength, uint8_t *tc0);
/* Exact 8/16-pixel bottom row and right column; no row halo required. */
void minih264_aie128_save_edges(uint8_t *top, uint8_t *left,
    const uint8_t *pixels, int stride, int size);
/* Upper bound on each input residual proving ALL four blocks threshold-zero.
 * Zero is always safe; only the encoder's live-coefficient path may bypass. */
unsigned minih264_aie128_residual_limit(const uint16_t *qdat);
unsigned minih264_aie128_inter8x8_bound(const uint8_t *inp, const uint8_t *pred,
    int stride, int16_t *qv, const uint16_t *qdat, unsigned limit);
/* Exact 21x21 support proof, not a texture heuristic. Returns zero without
 * writing predictors unless every row or every column is invariant. */
int minih264_aie128_hpel_axis16(const uint8_t *src, int stride,
    uint8_t *horizontal, uint8_t *vertical, uint8_t *diagonal,
    int x_offset, int y_offset);
/* Four packed 4-byte rows, in the original intra4 candidate order. */
int minih264_aie128_sad4_words(uint32_t r0,uint32_t r1,uint32_t r2,uint32_t r3,
    uint32_t x0,uint32_t x1,uint32_t x2,uint32_t x3);
/* One macroblock only. Raw, unrounded horizontal taps from the skip test;
 * no frame cache, reference writes or cross-encoder shared state. */
typedef struct {
    int16_t rows[16][16];
    const uint8_t *origin;
    int stride, count, source_x, source_y;
} __attribute__((aligned(16))) minih264_aie128_hpel_cache;

#if IM_SIMD_MINIH264_AIE128_ROW_RUNS
int minih264_aie128_qpel_seed_runs_sad(const uint8_t *src,int stride,
    uint8_t *dst,int dx,int dy,minih264_aie128_hpel_cache *cache,
    const uint8_t *input,int sad[4],const minih264_aie128_row_runs *map);
void minih264_aie128_fractional_runs16(const uint8_t *src,int stride,
    const uint8_t *integer,const uint8_t *input,uint8_t *horizontal,
    const uint8_t *vertical,uint8_t *diagonal,int primary_x,int y_offset,
    int source_x,int source_y,const minih264_aie128_hpel_cache *cache,int sad[7],
    const minih264_aie128_row_runs *map);
#endif

void minih264_aie128_hpel_horizontal_reuse(const uint8_t *src, int stride,
    uint8_t *horizontal, const minih264_aie128_hpel_cache *cache,
    minih264_aie128_hpel_cache *raw);
void minih264_aie128_fractional_sad5(const uint8_t *integer,
    const uint8_t *primary, const uint8_t *secondary, const uint8_t *input,
    int sad[5]);
void minih264_aie128_fractional_fused16(const uint8_t *src,int stride,
    const uint8_t *integer,const uint8_t *input,uint8_t *horizontal,
    const uint8_t *vertical,uint8_t *diagonal,int primary_x,int y_offset,
    int source_x,int source_y,const minih264_aie128_hpel_cache *cache,
    int sad[7]);
int minih264_aie128_diagonal_limit(const uint8_t *src, int stride,
    uint8_t *diagonal, const uint8_t *primary, const uint8_t *input,
    const minih264_aie128_hpel_cache *cache, int dlimit, int alimit,
    int sad[2]);
/* All three 16x16 fields, with the original unrounded diagonal support.
 * Offsets select the adjacent integer column/row for V/H respectively. */
void minih264_aie128_hpel_triplet(const uint8_t *src, int stride,
    uint8_t *horizontal, uint8_t *vertical, uint8_t *diagonal,
    int x_offset, int y_offset, const minih264_aie128_hpel_cache *cache);
/* Immutable, encoder-owned unrounded horizontal reference plane. Rebuilt
 * after selecting each P frame's reference, before any slice starts. The
 * original reference has 16-pixel guards; cache x=[-8,w+8), y=[-16,h+16).
 * Queries outside that rectangle retain the existing per-MB implementation. */
typedef struct {
    int16_t *rows;
    const uint8_t *origin;
    int stride, pitch, height, valid;
} minih264_aie128_frame_hpel;
void minih264_aie128_frame_hpel_build(minih264_aie128_frame_hpel *cache,
    const uint8_t *reference, int stride, int width, int height);
int minih264_aie128_hpel_pair_frame(const uint8_t *src, int stride,
    uint8_t *horizontal, uint8_t *diagonal, int horizontal_offset,
    const minih264_aie128_frame_hpel *cache);
int minih264_aie128_qpel_seed_frame_sad(const uint8_t *src, int stride,
    uint8_t *dst, int dx, int dy, minih264_aie128_hpel_cache *mb_cache,
    const uint8_t *input, int sad[4], const minih264_aie128_frame_hpel *cache);
void minih264_aie128_qpel_seed(const uint8_t *src, int stride, uint8_t *dst,
    int dx, int dy, minih264_aie128_hpel_cache *cache);
/* Same predictor/cache plus exact four-quadrant SAD, in one row traversal
 * for horizontal fractions. Input and output blocks have stride 16. */
int minih264_aie128_qpel_seed_sad(const uint8_t *src, int stride, uint8_t *dst,
    int dx, int dy, minih264_aie128_hpel_cache *cache,
    const uint8_t *input, int sad[4]);
void minih264_aie128_hpel_pair_reuse(const uint8_t *src, int stride,
    uint8_t *horizontal, uint8_t *diagonal, int horizontal_offset,
    const minih264_aie128_hpel_cache *cache);
/* Two adjacent chroma blocks. DC is copied raw and excluded from AC NZ. */
unsigned minih264_aie128_chroma8x4_quant(const uint8_t *inp, const uint8_t *pred,
    int stride, int16_t *qv, const uint16_t *qdat, int16_t *dc);
#ifdef IM_SIMD_MINIH264_AIE128_BENCH_STATS
extern unsigned long minih264_aie128_qpel_calls[16], minih264_aie128_chroma_calls[64];
extern unsigned long minih264_aie128_zmask_counts[16], minih264_aie128_skip_counts[5];
#endif
/* Fused INTER transform/threshold/quant. Writes blocks 0,1,4,5 only;
 * returned nonzero bits 3,2,1,0 correspond to those four blocks. */
unsigned minih264_aie128_inter8x8(const uint8_t *inp, const uint8_t *pred,
    int stride, int16_t *qv, const uint16_t *qdat);
/* Encoder-only contract: a zero return may leave coefficients untouched.
 * Caller MUST gate every qv/dq read by NZ (including CAVLC). */
unsigned minih264_aie128_inter8x8_live(const uint8_t *inp, const uint8_t *pred,
    int stride, int16_t *qv, const uint16_t *qdat);
void minih264_aie128_deblock_luma_v(uint8_t *pix, int stride,
    int alpha, int beta, const uint8_t *thr, const uint8_t *strength);
void minih264_aie128_deblock_luma_s4(uint8_t *pix, int stride,
    int alpha, int beta, int vertical);
void minih264_aie128_deblock_chroma(uint8_t *pix, int stride,
    int alpha, int beta, const uint8_t *thr, const uint8_t *strength,
    int vertical);
/* Fixed 16x16/stride16 blocks. Scores follow the original search order:
 * P, avg(I,P), S, avg(I,S), avg(P,S), D, avg(D,P). No predictor stores. */
void minih264_aie128_fractional_sad16(const uint8_t *integer,
    const uint8_t *primary, const uint8_t *secondary, const uint8_t *diagonal,
    const uint8_t *input, int sad[7]);
void minih264_aie128_transform8x4_packed(const uint8_t *inp, const uint8_t *pred,
    int stride, int16_t *qv);
/* Fixed stride16 scratch predictors/input, width8/16; stores the complete
 * predictor and returns its exact SAD. Destination may alias either source. */
int minih264_aie128_average_store_sad(const uint8_t *a, const uint8_t *b,
    uint8_t *dst, const uint8_t *input, int width, int height);
/* TRANSPOSE_BLOCK=1 coefficient layout; writes reconstructed dq values. */
void minih264_aie128_reconstruct4x4(uint8_t *out, int stride,
    const uint8_t *pred, int16_t *dq);
void minih264_aie128_hpel_pair(const uint8_t *src, int stride,
    uint8_t *horizontal, uint8_t *diagonal, int width, int height,
    int horizontal_offset);
void minih264_aie128_transform16x4(const uint8_t *inp, const uint8_t *pred,
    int stride, int16_t *qv);
/* Low four bits: per-block first threshold; next four: group threshold.
 * Writes only dq fields, in the same layout as transform16x4. */
unsigned minih264_aie128_transform16x4_mask(const uint8_t *inp, const uint8_t *pred,
    int stride, int16_t *qv, const uint16_t *qdat);
void minih264_aie128_deblock_luma_h(uint8_t *pix, int stride,
    int alpha, int beta, const uint8_t *thr, const uint8_t *strength);
/* Exact SAD below limit; otherwise returns any value >= limit. No stores. */
int minih264_aie128_average_sad(const uint8_t *a, const uint8_t *b,
    const uint8_t *input, int width, int height, int limit);
int minih264_aie128_quantize(int16_t *qv, const uint16_t *qdat,
                              int blocks, int skip_dc, unsigned zmask);
/* Requires rc_set_qp's full 42-halfword table, including expanded patterns. */
int minih264_aie128_quantize_prepared(int16_t *qv, const uint16_t *qdat,
    int blocks, int skip_dc, unsigned zmask);
void minih264_aie128_transform8x4(const uint8_t *inp, const uint8_t *pred,
                                  int stride, int16_t *out0, int16_t *out1);
int minih264_aie128_selftest(void);
void minih264_aie128_chroma8(const uint8_t *src, int stride, uint8_t *dst,
                              int height, int dx, int dy);
void minih264_aie128_chroma8_pair(const uint8_t *src_u,int stride_u,
    const uint8_t *src_v,int stride_v,uint8_t *dst,int height,int dx,int dy);
void minih264_aie128_chroma8_pair_sad(const uint8_t *src_u,int stride_u,
    const uint8_t *src_v,int stride_v,uint8_t *dst,
    const uint8_t *input_u,int input_stride_u,
    const uint8_t *input_v,int input_stride_v,
    int height,int dx,int dy,int sad[2]);
void minih264_aie128_average(const uint8_t *a, const uint8_t *b, int b_stride,
                              uint8_t *dst, int width, int height);

int minih264_aie128_sad_block(const uint8_t *a, int a_stride,
                              const uint8_t *b, int b_stride,
                              int width, int height);
/* Exactly 16x16; second input has stride 16. */
int minih264_aie128_sad16x16(const uint8_t *a, int a_stride, const uint8_t *b);
int minih264_aie128_sad16x16_limit(const uint8_t *a, int a_stride,
    const uint8_t *b, int limit);

int minih264_aie128_sad_mb_8x8(const uint8_t *a, int a_stride,
                               const uint8_t *b, int sad[4]);

void minih264_aie128_qpel_luma(const uint8_t *src, int src_stride,
                               uint8_t *dst, int width, int height,
                               int dx, int dy);

void minih264_aie128_copy_8x8(uint8_t *dst,int dst_stride,
                              const uint8_t *src,int src_stride);
void minih264_aie128_copy_8x8_uv(uint8_t *dst_u,int dst_stride_u,
    uint8_t *dst_v,int dst_stride_v,const uint8_t *src);
void minih264_aie128_fill_guard_pair(uint8_t *left,uint8_t *right,
    int guard,uint8_t left_value,uint8_t right_value);
void minih264_aie128_copy_guard_rows(uint8_t *top_dst,uint8_t *bottom_dst,
    const uint8_t *top_src,const uint8_t *bottom_src,int rowbytes,int rows);
void minih264_aie128_hpel_vertical16(const uint8_t *src,int src_stride,
                                     uint8_t *dst);
static inline void minih264_aie128_copy_16x16(uint8_t *dst, int dst_stride,
                                              const uint8_t *src, int src_stride)
{
    int y;

    for (y = 0; y < 16; y++) {
        aie_vuint8_t value = _aie128_lavb((void *)src, 0);
        _aie128_savb(value, dst, 0);
        src += src_stride;
        dst += dst_stride;
    }
}

#endif
