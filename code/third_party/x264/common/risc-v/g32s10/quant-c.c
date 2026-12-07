#include "common/common.h"
#include "common/quant.h"
#include "quant.h"

#if HAVE_IM_SIMD_X264
#include <riscv_aie.h>

static inline aie_vint32_t broadcast_i32( int32_t value )
{
    aie_vuint32_t v = (aie_vuint32_t){ (uint32_t)value, 0, 0, 0 };
    return (aie_vint32_t)_aie128_repiw( v, 0 );
}

static inline int quant8( dctcoef *dct, const udctcoef *mf,
                          const udctcoef *bias )
{
    /* (|coef| + bias) * mf >> 16, exact match to the scalar C reference.
     * dct is int16, bias <= 32768, mf is uint16: the 32-bit product cannot
     * wrap, so use a logical shift (unsigned >>). */
    aie_vint16_t coeff = (aie_vint16_t)_aie128_lavh( dct, 0 );
    aie_vuint16_t mag   = (aie_vuint16_t)_aie128_absh( coeff );
    aie_vuint16_t mfv   = _aie128_lavh( (void *)mf, 0 );
    aie_vuint16_t biasv = _aie128_lavh( (void *)bias, 0 );

    aie_vint32_t lo   = (aie_vint32_t)_aie128_extuhl( mag );
    aie_vint32_t hi   = (aie_vint32_t)_aie128_extuhh( mag );
    aie_vint32_t mflo = (aie_vint32_t)_aie128_extuhl( mfv );
    aie_vint32_t mfhi = (aie_vint32_t)_aie128_extuhh( mfv );
    aie_vint32_t blo  = (aie_vint32_t)_aie128_extuhl( biasv );
    aie_vint32_t bhi  = (aie_vint32_t)_aie128_extuhh( biasv );

    aie_vuint32_t qlo = _aie128_srliw( (aie_vuint32_t)_aie128_mulw( _aie128_addw( lo, blo ), mflo ), 16 );
    aie_vuint32_t qhi = _aie128_srliw( (aie_vuint32_t)_aie128_mulw( _aie128_addw( hi, bhi ), mfhi ), 16 );

    int32_t q[8] __attribute__((aligned(64)));
    _aie128_savw( qlo, q, 0 );
    _aie128_savw( qhi, q + 4, 0 );

    int nz = 0;
    for( int i = 0; i < 8; i++ )
    {
        dct[i] = (dctcoef)(coeff[i] <= 0 ? -q[i] : q[i]);
        nz |= q[i];
    }
    return !!nz;
}

int x264_quant_4x4_aie128( dctcoef dct[16], udctcoef mf[16], udctcoef bias[16] )
{
    return quant8( dct, mf, bias ) | quant8( dct + 8, mf + 8, bias + 8 );
}

int x264_quant_4x4x4_aie128( dctcoef dct[4][16], udctcoef mf[16], udctcoef bias[16] )
{
    int mask = 0;
    for( int i = 0; i < 4; i++ )
        mask |= x264_quant_4x4_aie128( dct[i], mf, bias ) << i;
    return mask;
}

int x264_quant_4x4_dc_aie128( dctcoef dct[16], int mf, int bias )
{
    udctcoef mfv[16] __attribute__((aligned(64)));
    udctcoef biasv[16] __attribute__((aligned(64)));
    for( int i = 0; i < 16; i++ )
    {
        mfv[i] = (udctcoef)mf;
        biasv[i] = (udctcoef)bias;
    }
    return x264_quant_4x4_aie128( dct, mfv, biasv );
}

static inline void dequant8( dctcoef *dct, const int *mf, int shift )
{
    if( shift >= 0 )
        for( int i = 0; i < 8; i++ )
            dct[i] = (dctcoef)(dct[i] * mf[i] << shift);
    else
    {
        int round = 1 << (-shift - 1);
        for( int i = 0; i < 8; i++ )
            dct[i] = (dctcoef)((dct[i] * mf[i] + round) >> (-shift));
    }
}

void x264_dequant_4x4_aie128( dctcoef dct[16], int dequant_mf[6][16], int i_qp )
{
    int i_mf = i_qp % 6;
    int shift = i_qp / 6 - 4;
    dequant8( dct, dequant_mf[i_mf], shift );
    dequant8( dct + 8, dequant_mf[i_mf] + 8, shift );
}

void x264_dequant_4x4_dc_aie128( dctcoef dct[16], int dequant_mf[6][16], int i_qp )
{
    int i_mf = i_qp % 6;
    int shift = i_qp / 6 - 6;
    int mf = dequant_mf[i_mf][0];
    int values[16];
    for( int i = 0; i < 16; i++ )
        values[i] = mf;
    dequant8( dct, values, shift );
    dequant8( dct + 8, values + 8, shift );
}

#else

int x264_quant_4x4_aie128( dctcoef dct[16], udctcoef mf[16], udctcoef bias[16] )
{ (void)dct; (void)mf; (void)bias; return 0; }
int x264_quant_4x4x4_aie128( dctcoef dct[4][16], udctcoef mf[16], udctcoef bias[16] )
{ (void)dct; (void)mf; (void)bias; return 0; }
int x264_quant_4x4_dc_aie128( dctcoef dct[16], int mf, int bias )
{ (void)dct; (void)mf; (void)bias; return 0; }
void x264_dequant_4x4_aie128( dctcoef dct[16], int dequant_mf[6][16], int i_qp )
{ (void)dct; (void)dequant_mf; (void)i_qp; }
void x264_dequant_4x4_dc_aie128( dctcoef dct[16], int dequant_mf[6][16], int i_qp )
{ (void)dct; (void)dequant_mf; (void)i_qp; }

#endif
