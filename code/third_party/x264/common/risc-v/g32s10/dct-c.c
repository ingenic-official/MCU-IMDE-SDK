#include "common/common.h"
#include "dct.h"

#if HAVE_IM_SIMD_X264
#include <riscv_aie.h>

static inline aie_vint32_t broadcast_i32( int32_t value )
{
    aie_vuint32_t x = (aie_vuint32_t){ (uint32_t)value, 0, 0, 0 };
    return (aie_vint32_t)_aie128_repiw( x, 0 );
}

static const uint8_t aie128_lane_pos[16][2] =
{
    { 0,0 }, { 1,0 }, { 0,1 }, { 1,1 },
    { 2,0 }, { 3,0 }, { 2,1 }, { 3,1 },
    { 0,2 }, { 1,2 }, { 0,3 }, { 1,3 },
    { 2,2 }, { 3,2 }, { 2,3 }, { 3,3 }
};

/* SoA inverse transform: dequant + 4x4 IDCT + add-to-prediction + clip.
 * Processes 16 blocks (8 at a time). Bit-exact with the scalar C reference:
 * h->quantf.dequant_4x4() followed by h->dctf.add4x4_idct(). */
static void x264_aie128_idct_16x16( dctcoef dct[16][16], pixel *p_dst )
{
    int16_t coeff_soa[16][8] __attribute__((aligned(64)));
    int16_t tmp_soa[16][8]   __attribute__((aligned(64)));
    int16_t out_soa[16][8]   __attribute__((aligned(64)));

    for( int base = 0; base < 16; base += 8 )
    {
        /* gather (already dequantized coefficients) */
        for( int k = 0; k < 16; k++ )
            for( int lane = 0; lane < 8; lane++ )
                coeff_soa[k][lane] = dct[base+lane][k];

        /* IDCT pass 1 (vertical) */
        for( int i = 0; i < 4; i++ )
        {
            aie_vint16_t c0 = _aie128_lavh( &coeff_soa[0*4+i][0], 0 );
            aie_vint16_t c1 = _aie128_lavh( &coeff_soa[1*4+i][0], 0 );
            aie_vint16_t c2 = _aie128_lavh( &coeff_soa[2*4+i][0], 0 );
            aie_vint16_t c3 = _aie128_lavh( &coeff_soa[3*4+i][0], 0 );

            aie_vint16_t s02 = _aie128_addh( c0, c2 );
            aie_vint16_t d02 = _aie128_subh( c0, c2 );
            aie_vint16_t s13 = _aie128_addh( c1, _aie128_sraih( c3, 1 ) );
            aie_vint16_t d13 = _aie128_subh( _aie128_sraih( c1, 1 ), c3 );

            _aie128_savh( _aie128_addh( s02, s13 ), &tmp_soa[i*4+0][0], 0 );
            _aie128_savh( _aie128_addh( d02, d13 ), &tmp_soa[i*4+1][0], 0 );
            _aie128_savh( _aie128_subh( d02, d13 ), &tmp_soa[i*4+2][0], 0 );
            _aie128_savh( _aie128_subh( s02, s13 ), &tmp_soa[i*4+3][0], 0 );
        }

        /* IDCT pass 2 (horizontal) + rounding, int32 lanes */
        for( int i = 0; i < 4; i++ )
        {
            aie_vint16_t t0 = _aie128_lavh( &tmp_soa[0*4+i][0], 0 );
            aie_vint16_t t1 = _aie128_lavh( &tmp_soa[1*4+i][0], 0 );
            aie_vint16_t t2 = _aie128_lavh( &tmp_soa[2*4+i][0], 0 );
            aie_vint16_t t3 = _aie128_lavh( &tmp_soa[3*4+i][0], 0 );

            for( int half = 0; half < 2; half++ )
            {
                aie_vint32_t e0 = half ? _aie128_extshh( t0 ) : _aie128_extshl( t0 );
                aie_vint32_t e1 = half ? _aie128_extshh( t1 ) : _aie128_extshl( t1 );
                aie_vint32_t e2 = half ? _aie128_extshh( t2 ) : _aie128_extshl( t2 );
                aie_vint32_t e3 = half ? _aie128_extshh( t3 ) : _aie128_extshl( t3 );

                aie_vint32_t s02 = _aie128_addw( e0, e2 );
                aie_vint32_t d02 = _aie128_subw( e0, e2 );
                aie_vint32_t s13 = _aie128_addw( e1, _aie128_sraiw( e3, 1 ) );
                aie_vint32_t d13 = _aie128_subw( _aie128_sraiw( e1, 1 ), e3 );

                aie_vint32_t o0 = _aie128_sraiw( _aie128_addw( _aie128_addw( s02, s13 ), broadcast_i32( 32 ) ), 6 );
                aie_vint32_t o1 = _aie128_sraiw( _aie128_addw( _aie128_addw( d02, d13 ), broadcast_i32( 32 ) ), 6 );
                aie_vint32_t o2 = _aie128_sraiw( _aie128_addw( _aie128_subw( d02, d13 ), broadcast_i32( 32 ) ), 6 );
                aie_vint32_t o3 = _aie128_sraiw( _aie128_addw( _aie128_subw( s02, s13 ), broadcast_i32( 32 ) ), 6 );

                int32_t tmp[4][4] __attribute__((aligned(64)));
                _aie128_savw( (aie_vuint32_t)o0, tmp[0], 0 );
                _aie128_savw( (aie_vuint32_t)o1, tmp[1], 0 );
                _aie128_savw( (aie_vuint32_t)o2, tmp[2], 0 );
                _aie128_savw( (aie_vuint32_t)o3, tmp[3], 0 );

                for( int lane = 0; lane < 4; lane++ )
                {
                    out_soa[0*4+i][half*4+lane] = (int16_t)tmp[0][lane];
                    out_soa[1*4+i][half*4+lane] = (int16_t)tmp[1][lane];
                    out_soa[2*4+i][half*4+lane] = (int16_t)tmp[2][lane];
                    out_soa[3*4+i][half*4+lane] = (int16_t)tmp[3][lane];
                }
            }
        }

        /* scatter + add to prediction + clip */
        for( int lane = 0; lane < 8; lane++ )
        {
            int bx = aie128_lane_pos[base+lane][0];
            int by = aie128_lane_pos[base+lane][1];
            pixel *dst = p_dst + by * 4 * FDEC_STRIDE + bx * 4;
            for( int k = 0; k < 16; k++ )
            {
                int y = k >> 2, x = k & 3;
                dst[y*FDEC_STRIDE+x] = x264_clip_pixel( dst[y*FDEC_STRIDE+x] + out_soa[k][lane] );
            }
        }
    }
}

/* Dispatch-table adapter: signature matches x264_dct_function_t.add16x16_idct
 * so it can be mounted via h->dctf (no change to macroblock.c). */
void x264_add16x16_idct_aie128( pixel *p_dst, dctcoef dct[16][16] )
{
    x264_aie128_idct_16x16( dct, p_dst );
}

#else

void x264_add16x16_idct_aie128( pixel *p_dst, dctcoef dct[16][16] ) { (void)p_dst; (void)dct; }

#endif
