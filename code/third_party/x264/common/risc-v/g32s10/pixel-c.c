#include "common/common.h"
#include "common/pixel.h"
#include "common/predict.h"
#include "pixel.h"
#include "predict.h"

#if HAVE_IM_SIMD_X264
#include <riscv_aie.h>

static inline int satd4x4_aie( const aie_vint16_t d[4], int base );
static inline int satd8x4_aie( const aie_vint16_t d[4] );
static inline void aie_predict_4x4_dc( pixel *dst );
static inline void aie_predict_8x8c_v( pixel *dst );
static inline void aie_predict_8x16c_v( pixel *dst );

static inline void load_diff8( const pixel *pix1, const pixel *pix2,
                               aie_vint16_t *lo, aie_vint16_t *hi )
{
    aie_vuint8_t a = _aie128_lavb( (void *)pix1, 0 );
    aie_vuint8_t b = _aie128_lavb( (void *)pix2, 0 );
    *lo = _aie128_subh( (aie_vint16_t)_aie128_extubl( a ),
                        (aie_vint16_t)_aie128_extubl( b ) );
    *hi = _aie128_subh( (aie_vint16_t)_aie128_extubh( a ),
                        (aie_vint16_t)_aie128_extubh( b ) );
}

static inline void load_pixels16( const pixel *src,
                                  aie_vint16_t *lo, aie_vint16_t *hi )
{
    aie_vuint8_t value = _aie128_lavb( (void *)src, 0 );
    *lo = (aie_vint16_t)_aie128_extubl( value );
    *hi = (aie_vint16_t)_aie128_extubh( value );
}

static inline aie_vuint8_t repeat_pixel16( pixel value )
{
    aie_vuint32_t source = (aie_vuint32_t){ PIXEL_SPLAT_X4( value ), 0, 0, 0 };
    return (aie_vuint8_t)_aie128_repiw( source, 0 );
}

static inline aie_vint16_t repeat_pixel8( pixel value )
{
    return (aie_vint16_t)_aie128_extubl( repeat_pixel16( value ) );
}

static inline void reduce_abs4( aie_vint16_t value, aie_vuint32_t *acc )
{
    aie_vuint16_t abs_value = (aie_vuint16_t)_aie128_absh( value );
    *acc = _aie128_addw( *acc, (aie_vuint32_t)_aie128_extuhl( abs_value ) );
}

static inline void reduce_abs8( aie_vint16_t value, aie_vuint32_t *acc )
{
    aie_vuint16_t abs_value = (aie_vuint16_t)_aie128_absh( value );
    aie_vuint32_t lo = (aie_vuint32_t)_aie128_extuhl( abs_value );
    aie_vuint32_t hi = (aie_vuint32_t)_aie128_extuhh( abs_value );
    *acc = _aie128_addw( *acc, _aie128_addw( lo, hi ) );
}

static inline uint32_t finish_sum( aie_vuint32_t acc )
{
    uint32_t sum[4] __attribute__((aligned(64)));
    _aie128_savw( acc, sum, 0 );
    return sum[0] + sum[1] + sum[2] + sum[3];
}

static inline uint32_t finish_sum_pair( aie_vuint32_t lo, aie_vuint32_t hi )
{
    return finish_sum( _aie128_addw( lo, hi ) );
}

static inline int sad_wxh( pixel *pix1, intptr_t stride1,
                           pixel *pix2, intptr_t stride2, int width, int height )
{
    aie_vuint32_t acc_lo = _aie128_liw( 0 );
    aie_vuint32_t acc_hi = _aie128_liw( 0 );
    for( int y = 0; y < height; y++ )
    {
        aie_vint16_t lo, hi;
        load_diff8( pix1, pix2, &lo, &hi );
        if( width <= 4 )
            reduce_abs4( lo, &acc_lo );
        else
        {
            reduce_abs8( lo, &acc_lo );
            if( width > 8 )
                reduce_abs8( hi, &acc_hi );
        }
        pix1 += stride1;
        pix2 += stride2;
    }
    return (int)finish_sum_pair( acc_lo, acc_hi );
}

static inline int sad_repeat_row( pixel *src, intptr_t stride,
                                  const pixel *ref, int width, int height )
{
    aie_vuint32_t acc_lo = _aie128_liw( 0 );
    aie_vuint32_t acc_hi = _aie128_liw( 0 );
    for( int y = 0; y < height; y++ )
    {
        aie_vint16_t lo, hi;
        load_diff8( src, ref, &lo, &hi );
        if( width <= 4 )
            reduce_abs4( lo, &acc_lo );
        else
        {
            reduce_abs8( lo, &acc_lo );
            if( width > 8 )
                reduce_abs8( hi, &acc_hi );
        }
        src += stride;
    }
    return (int)finish_sum_pair( acc_lo, acc_hi );
}

static inline int sad_constant( pixel *src, intptr_t stride, pixel value,
                                int width, int height )
{
    aie_vuint8_t ref = (aie_vuint8_t)_aie128_repib(
        (aie_vuint8_t){ value, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }, 0 );
    aie_vuint32_t acc_lo = _aie128_liw( 0 );
    aie_vuint32_t acc_hi = _aie128_liw( 0 );
    for( int y = 0; y < height; y++ )
    {
        aie_vuint8_t input = _aie128_lavb( src, 0 );
        aie_vint16_t lo = _aie128_subh( (aie_vint16_t)_aie128_extubl( input ),
                                        (aie_vint16_t)_aie128_extubl( ref ) );
        aie_vint16_t hi = _aie128_subh( (aie_vint16_t)_aie128_extubh( input ),
                                        (aie_vint16_t)_aie128_extubh( ref ) );
        if( width <= 4 )
            reduce_abs4( lo, &acc_lo );
        else
        {
            reduce_abs8( lo, &acc_lo );
            if( width > 8 )
                reduce_abs8( hi, &acc_hi );
        }
        src += stride;
    }
    return (int)finish_sum_pair( acc_lo, acc_hi );
}

static inline int sad_row_constants( pixel *src, intptr_t stride,
                                     const pixel *values, int width, int height )
{
    aie_vuint32_t acc_lo = _aie128_liw( 0 );
    aie_vuint32_t acc_hi = _aie128_liw( 0 );
    for( int y = 0; y < height; y++ )
    {
        int value = values[y];
        aie_vuint8_t ref = (aie_vuint8_t)_aie128_repib(
            (aie_vuint8_t){ (uint8_t)value, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }, 0 );
        aie_vuint8_t input = _aie128_lavb( src, 0 );
        aie_vint16_t lo = _aie128_subh( (aie_vint16_t)_aie128_extubl( input ),
                                        (aie_vint16_t)_aie128_extubl( ref ) );
        aie_vint16_t hi = _aie128_subh( (aie_vint16_t)_aie128_extubh( input ),
                                        (aie_vint16_t)_aie128_extubh( ref ) );
        if( width <= 4 )
            reduce_abs4( lo, &acc_lo );
        else
        {
            reduce_abs8( lo, &acc_lo );
            if( width > 8 )
                reduce_abs8( hi, &acc_hi );
        }
        src += stride;
    }
    return (int)finish_sum_pair( acc_lo, acc_hi );
}

static inline void sad_intra_16x16_x3( pixel *fenc, pixel *fdec, int r[3] )
{
    pixel left[16];
    for( int y = 0; y < 16; y++ )
        left[y] = fdec[-1 + y * FDEC_STRIDE];

    int dc_sum = 0;
    for( int i = 0; i < 16; i++ )
        dc_sum += left[i] + fdec[i - FDEC_STRIDE];
    pixel dc_value = (pixel)((dc_sum + 16) >> 5);
    aie_vuint8_t dc_row = repeat_pixel16( dc_value );
    aie_vint16_t dc_lo = (aie_vint16_t)_aie128_extubl( dc_row );
    aie_vint16_t dc_hi = (aie_vint16_t)_aie128_extubh( dc_row );
    aie_vint16_t top_lo, top_hi;
    load_pixels16( fdec - FDEC_STRIDE, &top_lo, &top_hi );

    aie_vuint32_t v_lo = _aie128_liw( 0 ), v_hi = _aie128_liw( 0 );
    aie_vuint32_t h_lo = _aie128_liw( 0 ), h_hi = _aie128_liw( 0 );
    aie_vuint32_t d_lo = _aie128_liw( 0 ), d_hi = _aie128_liw( 0 );
    for( int y = 0; y < 16; y++ )
    {
        aie_vint16_t src_lo, src_hi;
        load_pixels16( fenc + y * FENC_STRIDE, &src_lo, &src_hi );
        aie_vint16_t left_row = repeat_pixel8( left[y] );
        reduce_abs8( _aie128_subh( src_lo, top_lo ), &v_lo );
        reduce_abs8( _aie128_subh( src_hi, top_hi ), &v_hi );
        reduce_abs8( _aie128_subh( src_lo, left_row ), &h_lo );
        reduce_abs8( _aie128_subh( src_hi, left_row ), &h_hi );
        reduce_abs8( _aie128_subh( src_lo, dc_lo ), &d_lo );
        reduce_abs8( _aie128_subh( src_hi, dc_hi ), &d_hi );
    }

    r[0] = (int)finish_sum_pair( v_lo, v_hi );
    r[1] = (int)finish_sum_pair( h_lo, h_hi );
    r[2] = (int)finish_sum_pair( d_lo, d_hi );
    for( int y = 0; y < 16; y++ )
        _aie128_savb( dc_row, fdec + y * FDEC_STRIDE, 0 );
}

static inline void sad_intra_4x4_x3( pixel *fenc, pixel *fdec, int r[3] )
{
    pixel left[4];
    for( int y = 0; y < 4; y++ )
        left[y] = fdec[-1 + y * FDEC_STRIDE];
    int dc = left[0] + left[1] + left[2] + left[3] +
             fdec[-FDEC_STRIDE] + fdec[1-FDEC_STRIDE] +
             fdec[2-FDEC_STRIDE] + fdec[3-FDEC_STRIDE];
    uint32_t dc_row = PIXEL_SPLAT_X4( (dc + 4) >> 3 );

    aie_vuint32_t v = _aie128_liw( 0 ), h = _aie128_liw( 0 ), d = _aie128_liw( 0 );
    aie_vint16_t top = (aie_vint16_t)_aie128_extubl(
        _aie128_lavb( fdec - FDEC_STRIDE, 0 ) );
    aie_vint16_t dc_vector = repeat_pixel8( (pixel)((dc + 4) >> 3) );
    for( int y = 0; y < 4; y++ )
    {
        aie_vint16_t src = (aie_vint16_t)_aie128_extubl(
            _aie128_lavb( (void *)(fenc + y * FENC_STRIDE), 0 ) );
        reduce_abs4( _aie128_subh( src, top ), &v );
        reduce_abs4( _aie128_subh( src, repeat_pixel8( left[y] ) ), &h );
        reduce_abs4( _aie128_subh( src, dc_vector ), &d );
    }
    r[0] = (int)finish_sum( v );
    r[1] = (int)finish_sum( h );
    r[2] = (int)finish_sum( d );
    for( int y = 0; y < 4; y++ )
        M32( fdec + y * FDEC_STRIDE ) = dc_row;
}

static inline void sad_intra_8x8_edge_x3( pixel *fenc,
                                          const pixel edge[36], int r[3] )
{
    pixel left[8];
    for( int y = 0; y < 8; y++ )
        left[y] = edge[14-y];
    int dc_sum = 0;
    for( int i = 0; i < 8; i++ )
        dc_sum += left[i] + edge[16+i];
    aie_vint16_t top = (aie_vint16_t)_aie128_extubl(
        _aie128_lavb( edge + 16, 0 ) );
    aie_vint16_t dc = repeat_pixel8( (pixel)((dc_sum + 8) >> 4) );
    aie_vuint32_t v = _aie128_liw( 0 ), h = _aie128_liw( 0 ), d = _aie128_liw( 0 );
    for( int y = 0; y < 8; y++ )
    {
        aie_vint16_t src = (aie_vint16_t)_aie128_extubl(
            _aie128_lavb( fenc + y * FENC_STRIDE, 0 ) );
        reduce_abs8( _aie128_subh( src, top ), &v );
        reduce_abs8( _aie128_subh( src, repeat_pixel8( left[y] ) ), &h );
        reduce_abs8( _aie128_subh( src, dc ), &d );
    }
    r[0] = (int)finish_sum( v );
    r[1] = (int)finish_sum( h );
    r[2] = (int)finish_sum( d );
}

static inline aie_vint16_t repeat_chroma_pair( pixel left, pixel right )
{
    return (aie_vint16_t){ left, left, left, left,
                           right, right, right, right };
}

static inline void sad_intra_8x8c_x3( pixel *fenc, pixel *fdec, int r[3] )
{
    int s0 = 0, s1 = 0, s2 = 0, s3 = 0;
    for( int i = 0; i < 4; i++ )
    {
        s0 += fdec[i - FDEC_STRIDE];
        s1 += fdec[i + 4 - FDEC_STRIDE];
        s2 += fdec[-1 + i * FDEC_STRIDE];
        s3 += fdec[-1 + (i + 4) * FDEC_STRIDE];
    }
    pixel dc0 = (pixel)((s0 + s2 + 4) >> 3);
    pixel dc1 = (pixel)((s1 + 2) >> 2);
    pixel dc2 = (pixel)((s3 + 2) >> 2);
    pixel dc3 = (pixel)((s1 + s3 + 4) >> 3);
    aie_vint16_t top = (aie_vint16_t)_aie128_extubl(
        _aie128_lavb( fdec - FDEC_STRIDE, 0 ) );
    aie_vuint32_t v = _aie128_liw( 0 ), h = _aie128_liw( 0 ), d = _aie128_liw( 0 );
    for( int y = 0; y < 8; y++ )
    {
        aie_vint16_t src = (aie_vint16_t)_aie128_extubl(
            _aie128_lavb( fenc + y * FENC_STRIDE, 0 ) );
        pixel dl = y < 4 ? dc0 : dc2;
        pixel dr = y < 4 ? dc1 : dc3;
        reduce_abs8( _aie128_subh( src, top ), &v );
        reduce_abs8( _aie128_subh( src, repeat_pixel8( fdec[-1 + y * FDEC_STRIDE] ) ), &h );
        reduce_abs8( _aie128_subh( src, repeat_chroma_pair( dl, dr ) ), &d );
    }
    r[0] = (int)finish_sum( d );
    r[1] = (int)finish_sum( h );
    r[2] = (int)finish_sum( v );
    aie_predict_8x8c_v( fdec );
}

static inline void sad_intra_8x16c_x3( pixel *fenc, pixel *fdec, int r[3] )
{
    int s0 = 0, s1 = 0, s2 = 0, s3 = 0, s4 = 0, s5 = 0;
    for( int i = 0; i < 4; i++ )
    {
        s0 += fdec[i - FDEC_STRIDE];
        s1 += fdec[i + 4 - FDEC_STRIDE];
        s2 += fdec[-1 + i * FDEC_STRIDE];
        s3 += fdec[-1 + (i + 4) * FDEC_STRIDE];
        s4 += fdec[-1 + (i + 8) * FDEC_STRIDE];
        s5 += fdec[-1 + (i + 12) * FDEC_STRIDE];
    }
    pixel dc0 = (pixel)((s0 + s2 + 4) >> 3);
    pixel dc1 = (pixel)((s1 + 2) >> 2);
    pixel dc2 = (pixel)((s3 + 2) >> 2);
    pixel dc3 = (pixel)((s1 + s3 + 4) >> 3);
    pixel dc4 = (pixel)((s4 + 2) >> 2);
    pixel dc5 = (pixel)((s1 + s4 + 4) >> 3);
    pixel dc6 = (pixel)((s5 + 2) >> 2);
    pixel dc7 = (pixel)((s1 + s5 + 4) >> 3);
    aie_vint16_t top = (aie_vint16_t)_aie128_extubl(
        _aie128_lavb( fdec - FDEC_STRIDE, 0 ) );
    aie_vuint32_t v = _aie128_liw( 0 ), h = _aie128_liw( 0 ), d = _aie128_liw( 0 );
    for( int y = 0; y < 16; y++ )
    {
        aie_vint16_t src = (aie_vint16_t)_aie128_extubl(
            _aie128_lavb( fenc + y * FENC_STRIDE, 0 ) );
        pixel dl, dr;
        if( y < 4 ) { dl = dc0; dr = dc1; }
        else if( y < 8 ) { dl = dc2; dr = dc3; }
        else if( y < 12 ) { dl = dc4; dr = dc5; }
        else { dl = dc6; dr = dc7; }
        reduce_abs8( _aie128_subh( src, top ), &v );
        reduce_abs8( _aie128_subh( src, repeat_pixel8( fdec[-1 + y * FDEC_STRIDE] ) ), &h );
        reduce_abs8( _aie128_subh( src, repeat_chroma_pair( dl, dr ) ), &d );
    }
    r[0] = (int)finish_sum( d );
    r[1] = (int)finish_sum( h );
    r[2] = (int)finish_sum( v );
    aie_predict_8x16c_v( fdec );
}

static inline void satd_intra_8x8c_x3( pixel *fenc, pixel *fdec, int r[3] )
{
    int s0 = 0, s1 = 0, s2 = 0, s3 = 0;
    for( int i = 0; i < 4; i++ )
    {
        s0 += fdec[i - FDEC_STRIDE];
        s1 += fdec[i + 4 - FDEC_STRIDE];
        s2 += fdec[-1 + i * FDEC_STRIDE];
        s3 += fdec[-1 + (i + 4) * FDEC_STRIDE];
    }
    pixel dc0 = (pixel)((s0 + s2 + 4) >> 3);
    pixel dc1 = (pixel)((s1 + 2) >> 2);
    pixel dc2 = (pixel)((s3 + 2) >> 2);
    pixel dc3 = (pixel)((s1 + s3 + 4) >> 3);
    aie_vint16_t top = (aie_vint16_t)_aie128_extubl(
        _aie128_lavb( fdec - FDEC_STRIDE, 0 ) );
    int satd_v = 0, satd_h = 0, satd_dc = 0;
    for( int y = 0; y < 8; y += 4 )
    {
        aie_vint16_t dv[4], dh[4], dd[4];
        for( int yy = 0; yy < 4; yy++ )
        {
            aie_vint16_t src = (aie_vint16_t)_aie128_extubl(
                _aie128_lavb( (void *)(fenc + (y + yy) * FENC_STRIDE), 0 ) );
            pixel dl = y < 4 ? dc0 : dc2;
            pixel dr = y < 4 ? dc1 : dc3;
            dv[yy] = _aie128_subh( src, top );
            dh[yy] = _aie128_subh( src, repeat_pixel8( fdec[-1 + (y + yy) * FDEC_STRIDE] ) );
            dd[yy] = _aie128_subh( src, repeat_chroma_pair( dl, dr ) );
        }
        satd_v += satd8x4_aie( dv );
        satd_h += satd8x4_aie( dh );
        satd_dc += satd8x4_aie( dd );
    }
    r[0] = satd_dc;
    r[1] = satd_h;
    r[2] = satd_v;
    aie_predict_8x8c_v( fdec );
}

static inline void satd_intra_8x16c_x3( pixel *fenc, pixel *fdec, int r[3] )
{
    int s0 = 0, s1 = 0, s2 = 0, s3 = 0, s4 = 0, s5 = 0;
    for( int i = 0; i < 4; i++ )
    {
        s0 += fdec[i - FDEC_STRIDE];
        s1 += fdec[i + 4 - FDEC_STRIDE];
        s2 += fdec[-1 + i * FDEC_STRIDE];
        s3 += fdec[-1 + (i + 4) * FDEC_STRIDE];
        s4 += fdec[-1 + (i + 8) * FDEC_STRIDE];
        s5 += fdec[-1 + (i + 12) * FDEC_STRIDE];
    }
    pixel dc0 = (pixel)((s0 + s2 + 4) >> 3);
    pixel dc1 = (pixel)((s1 + 2) >> 2);
    pixel dc2 = (pixel)((s3 + 2) >> 2);
    pixel dc3 = (pixel)((s1 + s3 + 4) >> 3);
    pixel dc4 = (pixel)((s4 + 2) >> 2);
    pixel dc5 = (pixel)((s1 + s4 + 4) >> 3);
    pixel dc6 = (pixel)((s5 + 2) >> 2);
    pixel dc7 = (pixel)((s1 + s5 + 4) >> 3);
    aie_vint16_t top = (aie_vint16_t)_aie128_extubl(
        _aie128_lavb( fdec - FDEC_STRIDE, 0 ) );
    int satd_v = 0, satd_h = 0, satd_dc = 0;
    for( int y = 0; y < 16; y += 4 )
    {
        aie_vint16_t dv[4], dh[4], dd[4];
        for( int yy = 0; yy < 4; yy++ )
        {
            aie_vint16_t src = (aie_vint16_t)_aie128_extubl(
                _aie128_lavb( fenc + (y + yy) * FENC_STRIDE, 0 ) );
            pixel dl, dr;
            int row = y >> 2;
            if( row == 0 ) { dl = dc0; dr = dc1; }
            else if( row == 1 ) { dl = dc2; dr = dc3; }
            else if( row == 2 ) { dl = dc4; dr = dc5; }
            else { dl = dc6; dr = dc7; }
            dv[yy] = _aie128_subh( src, top );
            dh[yy] = _aie128_subh( src, repeat_pixel8( fdec[-1 + (y + yy) * FDEC_STRIDE] ) );
            dd[yy] = _aie128_subh( src, repeat_chroma_pair( dl, dr ) );
        }
        satd_v += satd8x4_aie( dv );
        satd_h += satd8x4_aie( dh );
        satd_dc += satd8x4_aie( dd );
    }
    r[0] = satd_dc;
    r[1] = satd_h;
    r[2] = satd_v;
    aie_predict_8x16c_v( fdec );
}

static inline int satd4x4_aie( const aie_vint16_t d[4], int base )
{
    aie_vint16_t s0 = _aie128_addh( d[0], d[1] );
    aie_vint16_t d0 = _aie128_subh( d[0], d[1] );
    aie_vint16_t s1 = _aie128_addh( d[2], d[3] );
    aie_vint16_t d1 = _aie128_subh( d[2], d[3] );
    aie_vint16_t t0 = _aie128_addh( s0, s1 );
    aie_vint16_t t1 = _aie128_addh( d0, d1 );
    aie_vint16_t t2 = _aie128_subh( s0, s1 );
    aie_vint16_t t3 = _aie128_subh( d0, d1 );
    aie_vint16_t t[4] = { t0, t1, t2, t3 };
    int sum = 0;
    /* The second transform runs across columns within each row. */
    for( int y = 0; y < 4; y++ )
    {
        int a0 = t[y][base] + t[y][base + 1];
        int a1 = t[y][base] - t[y][base + 1];
        int a2 = t[y][base + 2] + t[y][base + 3];
        int a3 = t[y][base + 2] - t[y][base + 3];
        sum += abs( a0 + a2 ) + abs( a1 + a3 ) +
               abs( a0 - a2 ) + abs( a1 - a3 );
    }
    return sum >> 1;
}

static inline int satd8x4_aie( const aie_vint16_t d[4] )
{
    return satd4x4_aie( d, 0 ) + satd4x4_aie( d, 4 );
}

static inline int satd_wxh( pixel *pix1, intptr_t stride1,
                            pixel *pix2, intptr_t stride2, int width, int height )
{
    int sum = 0;
    for( int y = 0; y < height; y += 4 )
        for( int x = 0; x < width; x += 8 )
        {
            aie_vint16_t d[4];
            for( int yy = 0; yy < 4; yy++ )
            {
                aie_vint16_t hi;
                load_diff8( pix1 + (y + yy) * stride1 + x,
                            pix2 + (y + yy) * stride2 + x, &d[yy], &hi );
            }
            sum += width - x >= 8 ? satd8x4_aie( d ) : satd4x4_aie( d, 0 );
        }
    return sum;
}

static inline void satd_intra_16x16_x3( pixel *fenc, pixel *fdec, int r[3] )
{
    aie_vint16_t top_lo, top_hi;
    load_pixels16( fdec - FDEC_STRIDE, &top_lo, &top_hi );

    int dc_sum = 0;
    for( int i = 0; i < 16; i++ )
        dc_sum += fdec[-1 + i * FDEC_STRIDE] + fdec[i - FDEC_STRIDE];
    aie_vint16_t dc = repeat_pixel8( (pixel)((dc_sum + 16) >> 5) );

    int satd_v = 0, satd_h = 0, satd_dc = 0;
    for( int y = 0; y < 16; y += 4 )
    {
        aie_vint16_t src_lo[4], src_hi[4];
        aie_vint16_t v_lo[4], v_hi[4];
        aie_vint16_t h_lo[4], h_hi[4];
        aie_vint16_t dc_lo[4], dc_hi[4];

        for( int yy = 0; yy < 4; yy++ )
        {
            load_pixels16( fenc + (y + yy) * FENC_STRIDE,
                           &src_lo[yy], &src_hi[yy] );
            v_lo[yy] = top_lo;
            v_hi[yy] = top_hi;
            h_lo[yy] = repeat_pixel8( fdec[-1 + (y + yy) * FDEC_STRIDE] );
            h_hi[yy] = h_lo[yy];
            dc_lo[yy] = dc;
            dc_hi[yy] = dc;
        }

        aie_vint16_t dv_lo[4], dv_hi[4];
        aie_vint16_t dh_lo[4], dh_hi[4];
        aie_vint16_t dd_lo[4], dd_hi[4];
        for( int yy = 0; yy < 4; yy++ )
        {
            dv_lo[yy] = _aie128_subh( src_lo[yy], v_lo[yy] );
            dv_hi[yy] = _aie128_subh( src_hi[yy], v_hi[yy] );
            dh_lo[yy] = _aie128_subh( src_lo[yy], h_lo[yy] );
            dh_hi[yy] = _aie128_subh( src_hi[yy], h_hi[yy] );
            dd_lo[yy] = _aie128_subh( src_lo[yy], dc_lo[yy] );
            dd_hi[yy] = _aie128_subh( src_hi[yy], dc_hi[yy] );
        }
        satd_v += satd8x4_aie( dv_lo );
        satd_v += satd8x4_aie( dv_hi );
        satd_h += satd8x4_aie( dh_lo );
        satd_h += satd8x4_aie( dh_hi );
        satd_dc += satd8x4_aie( dd_lo );
        satd_dc += satd8x4_aie( dd_hi );
    }

    r[0] = satd_v;
    r[1] = satd_h;
    r[2] = satd_dc;
    x264_intra_predict_dc_16x16_aie128( fdec );
}

static inline void satd_intra_4x4_x3( pixel *fenc, pixel *fdec, int r[3] )
{
    aie_vint16_t top, dc;
    aie_vuint8_t top_bytes = _aie128_lavb( fdec - FDEC_STRIDE, 0 );
    top = (aie_vint16_t)_aie128_extubl( top_bytes );

    int dc_sum = fdec[-1] + fdec[-1 + FDEC_STRIDE] +
                 fdec[-1 + 2 * FDEC_STRIDE] + fdec[-1 + 3 * FDEC_STRIDE] +
                 fdec[-FDEC_STRIDE] + fdec[1 - FDEC_STRIDE] +
                 fdec[2 - FDEC_STRIDE] + fdec[3 - FDEC_STRIDE];
    dc = repeat_pixel8( (pixel)((dc_sum + 4) >> 3) );

    aie_vint16_t dv[4], dh[4], dd[4];
    for( int y = 0; y < 4; y++ )
    {
        aie_vuint8_t source = _aie128_lavb( fenc + y * FENC_STRIDE, 0 );
        aie_vint16_t src = (aie_vint16_t)_aie128_extubl( source );
        aie_vint16_t hor = repeat_pixel8( fdec[-1 + y * FDEC_STRIDE] );
        dv[y] = _aie128_subh( src, top );
        dh[y] = _aie128_subh( src, hor );
        dd[y] = _aie128_subh( src, dc );
    }

    r[0] = satd4x4_aie( dv, 0 );
    r[1] = satd4x4_aie( dh, 0 );
    r[2] = satd4x4_aie( dd, 0 );
    aie_predict_4x4_dc( fdec );
}

static inline void satd_intra_8x8_edge_x3( pixel *fenc,
                                           const pixel edge[36], int r[3] )
{
    aie_vint16_t top, dc;
    aie_vuint8_t top_bytes = _aie128_lavb( edge + 16, 0 );
    top = (aie_vint16_t)_aie128_extubl( top_bytes );
    int dc_sum = 0;
    for( int i = 0; i < 8; i++ )
        dc_sum += edge[7 + i] + edge[16 + i];
    dc = repeat_pixel8( (pixel)((dc_sum + 8) >> 4) );

    int satd_v = 0, satd_h = 0, satd_dc = 0;
    for( int y = 0; y < 8; y += 4 )
    {
        aie_vint16_t dv[4], dh[4], dd[4];
        for( int yy = 0; yy < 4; yy++ )
        {
            aie_vuint8_t source = _aie128_lavb(
                fenc + (y + yy) * FENC_STRIDE, 0 );
            aie_vint16_t src = (aie_vint16_t)_aie128_extubl( source );
            aie_vint16_t hor = repeat_pixel8( edge[14 - y - yy] );
            dv[yy] = _aie128_subh( src, top );
            dh[yy] = _aie128_subh( src, hor );
            dd[yy] = _aie128_subh( src, dc );
        }
        satd_v += satd8x4_aie( dv );
        satd_h += satd8x4_aie( dh );
        satd_dc += satd8x4_aie( dd );
    }
    r[0] = satd_v;
    r[1] = satd_h;
    r[2] = satd_dc;
}

static inline void aie_predict_4x4_v( pixel *dst )
{
    uint32_t row = M32( dst - FDEC_STRIDE );
    for( int y = 0; y < 4; y++ )
        M32( dst + y * FDEC_STRIDE ) = row;
}

static inline void aie_predict_4x4_h( pixel *dst )
{
    for( int y = 0; y < 4; y++ )
    {
        uint32_t value = PIXEL_SPLAT_X4( dst[-1] );
        M32( dst ) = value;
        dst += FDEC_STRIDE;
    }
}

static inline void aie_predict_4x4_dc( pixel *dst )
{
    int dc = dst[-1] + dst[-1 + FDEC_STRIDE] + dst[-1 + 2 * FDEC_STRIDE] +
             dst[-1 + 3 * FDEC_STRIDE] + dst[-FDEC_STRIDE] + dst[1-FDEC_STRIDE] +
             dst[2-FDEC_STRIDE] + dst[3-FDEC_STRIDE];
    uint32_t value = PIXEL_SPLAT_X4( (dc + 4) >> 3 );
    for( int y = 0; y < 4; y++ )
    {
        M32( dst ) = value;
        dst += FDEC_STRIDE;
    }
}

static inline void aie_predict_8x8_edge_v( pixel *dst, const pixel edge[36] )
{
    uint32_t top0 = M32( edge + 16 );
    uint32_t top1 = M32( edge + 20 );
    for( int y = 0; y < 8; y++ )
    {
        M32( dst ) = top0;
        M32( dst + 4 ) = top1;
        dst += FDEC_STRIDE;
    }
}

static inline void aie_predict_8x8_edge_h( pixel *dst, const pixel edge[36] )
{
    for( int y = 0; y < 8; y++ )
    {
        uint32_t row = PIXEL_SPLAT_X4( edge[14-y] );
        M32( dst ) = row;
        M32( dst + 4 ) = row;
        dst += FDEC_STRIDE;
    }
}

static inline void aie_predict_8x8_edge_dc( pixel *dst, const pixel edge[36] )
{
    int sum = 0;
    for( int i = 0; i < 8; i++ )
        sum += edge[7+i] + edge[16+i];
    uint32_t row = PIXEL_SPLAT_X4( (sum + 8) >> 4 );
    for( int y = 0; y < 8; y++ )
    {
        M32( dst ) = row;
        M32( dst + 4 ) = row;
        dst += FDEC_STRIDE;
    }
}

static inline void aie_predict_8x8c_v( pixel *dst )
{
    uint32_t top0 = M32( dst - FDEC_STRIDE );
    uint32_t top1 = M32( dst - FDEC_STRIDE + 4 );
    for( int y = 0; y < 8; y++ )
    {
        M32( dst ) = top0;
        M32( dst + 4 ) = top1;
        dst += FDEC_STRIDE;
    }
}

static inline void aie_predict_8x8c_h( pixel *dst )
{
    for( int y = 0; y < 8; y++ )
    {
        uint32_t row = PIXEL_SPLAT_X4( dst[-1] );
        M32( dst ) = row;
        M32( dst + 4 ) = row;
        dst += FDEC_STRIDE;
    }
}

static inline void aie_predict_8x8c_dc( pixel *dst )
{
    int s0 = 0, s1 = 0, s2 = 0, s3 = 0;
    for( int i = 0; i < 4; i++ )
    {
        s0 += dst[i - FDEC_STRIDE];
        s1 += dst[i + 4 - FDEC_STRIDE];
        s2 += dst[-1 + i * FDEC_STRIDE];
        s3 += dst[-1 + (i + 4) * FDEC_STRIDE];
    }
    uint32_t dc0 = PIXEL_SPLAT_X4( (s0 + s2 + 4) >> 3 );
    uint32_t dc1 = PIXEL_SPLAT_X4( (s1 + 2) >> 2 );
    uint32_t dc2 = PIXEL_SPLAT_X4( (s3 + 2) >> 2 );
    uint32_t dc3 = PIXEL_SPLAT_X4( (s1 + s3 + 4) >> 3 );
    for( int y = 0; y < 4; y++ )
    {
        M32( dst ) = dc0;
        M32( dst + 4 ) = dc1;
        dst += FDEC_STRIDE;
    }
    for( int y = 0; y < 4; y++ )
    {
        M32( dst ) = dc2;
        M32( dst + 4 ) = dc3;
        dst += FDEC_STRIDE;
    }
}

static inline void aie_predict_8x16c_v( pixel *dst )
{
    uint32_t top0 = M32( dst - FDEC_STRIDE );
    uint32_t top1 = M32( dst - FDEC_STRIDE + 4 );
    for( int y = 0; y < 16; y++ )
    {
        M32( dst ) = top0;
        M32( dst + 4 ) = top1;
        dst += FDEC_STRIDE;
    }
}

static inline void aie_predict_8x16c_h( pixel *dst )
{
    for( int y = 0; y < 16; y++ )
    {
        uint32_t row = PIXEL_SPLAT_X4( dst[-1] );
        M32( dst ) = row;
        M32( dst + 4 ) = row;
        dst += FDEC_STRIDE;
    }
}

static inline void aie_predict_8x16c_dc( pixel *dst )
{
    int s0 = 0, s1 = 0, s2 = 0, s3 = 0, s4 = 0, s5 = 0;
    for( int i = 0; i < 4; i++ )
    {
        s0 += dst[i - FDEC_STRIDE];
        s1 += dst[i + 4 - FDEC_STRIDE];
        s2 += dst[-1 + i * FDEC_STRIDE];
        s3 += dst[-1 + (i + 4) * FDEC_STRIDE];
        s4 += dst[-1 + (i + 8) * FDEC_STRIDE];
        s5 += dst[-1 + (i + 12) * FDEC_STRIDE];
    }
    uint32_t dc0 = PIXEL_SPLAT_X4( (s0 + s2 + 4) >> 3 );
    uint32_t dc1 = PIXEL_SPLAT_X4( (s1 + 2) >> 2 );
    uint32_t dc2 = PIXEL_SPLAT_X4( (s3 + 2) >> 2 );
    uint32_t dc3 = PIXEL_SPLAT_X4( (s1 + s3 + 4) >> 3 );
    uint32_t dc4 = PIXEL_SPLAT_X4( (s4 + 2) >> 2 );
    uint32_t dc5 = PIXEL_SPLAT_X4( (s1 + s4 + 4) >> 3 );
    uint32_t dc6 = PIXEL_SPLAT_X4( (s5 + 2) >> 2 );
    uint32_t dc7 = PIXEL_SPLAT_X4( (s1 + s5 + 4) >> 3 );
    const uint32_t dc[8] = { dc0, dc1, dc2, dc3, dc4, dc5, dc6, dc7 };
    for( int y = 0; y < 16; y++ )
    {
        M32( dst ) = dc[(y >> 2) * 2];
        M32( dst + 4 ) = dc[(y >> 2) * 2 + 1];
        dst += FDEC_STRIDE;
    }
}

#define AIE_SAD(W,H) \
int x264_pixel_sad_##W##x##H##_aie128( pixel *a, intptr_t sa, pixel *b, intptr_t sb ) \
{ return sad_wxh( a, sa, b, sb, W, H ); }
#define AIE_SATD(W,H) \
int x264_pixel_satd_##W##x##H##_aie128( pixel *a, intptr_t sa, pixel *b, intptr_t sb ) \
{ return satd_wxh( a, sa, b, sb, W, H ); }
AIE_SAD(16,16) AIE_SAD(16,8) AIE_SAD(8,16) AIE_SAD(8,8)
AIE_SAD(8,4) AIE_SAD(4,8) AIE_SAD(4,4)
AIE_SATD(16,16) AIE_SATD(16,8) AIE_SATD(8,16) AIE_SATD(8,8)
AIE_SATD(8,4) AIE_SATD(4,8) AIE_SATD(4,4)

#define AIE_X3(NAME,W,H) \
void x264_pixel_##NAME##_x3_##W##x##H##_aie128( pixel *fenc, pixel *p0, pixel *p1, pixel *p2, intptr_t stride, int r[3] ) \
{ \
    r[0] = x264_pixel_##NAME##_##W##x##H##_aie128( fenc, FENC_STRIDE, p0, stride ); \
    r[1] = x264_pixel_##NAME##_##W##x##H##_aie128( fenc, FENC_STRIDE, p1, stride ); \
    r[2] = x264_pixel_##NAME##_##W##x##H##_aie128( fenc, FENC_STRIDE, p2, stride ); \
}
#define AIE_X3_ALL(NAME) \
    AIE_X3(NAME,16,16) AIE_X3(NAME,16,8) AIE_X3(NAME,8,16) AIE_X3(NAME,8,8) \
    AIE_X3(NAME,8,4) AIE_X3(NAME,4,8) AIE_X3(NAME,4,4)
AIE_X3_ALL(sad) AIE_X3_ALL(satd)

#define AIE_INTRA_16(NAME,MODE) \
    x264_predict_16x16_##MODE##_c( fdec ); \
    r[0] = x264_pixel_##NAME##_16x16_aie128( fenc, FENC_STRIDE, fdec, FDEC_STRIDE );
#define AIE_INTRA_4(NAME,MODE) \
    x264_predict_4x4_##MODE##_c( fdec ); \
    r[0] = x264_pixel_##NAME##_4x4_aie128( fenc, FENC_STRIDE, fdec, FDEC_STRIDE );

void x264_intra_satd_x3_16x16_aie128( pixel *fenc, pixel *fdec, int r[3] )
{
    satd_intra_16x16_x3( fenc, fdec, r );
}
void x264_intra_sad_x3_16x16_aie128( pixel *fenc, pixel *fdec, int r[3] )
{
    sad_intra_16x16_x3( fenc, fdec, r );
}
void x264_intra_satd_x3_4x4_aie128( pixel *fenc, pixel *fdec, int r[3] )
{
    satd_intra_4x4_x3( fenc, fdec, r );
}
void x264_intra_sad_x3_4x4_aie128( pixel *fenc, pixel *fdec, int r[3] )
{
    sad_intra_4x4_x3( fenc, fdec, r );
}

void x264_intra_satd_x3_8x8_aie128( pixel *fenc, pixel edge[36], int r[3] )
{
    satd_intra_8x8_edge_x3( fenc, edge, r );
}
void x264_intra_sad_x3_8x8_aie128( pixel *fenc, pixel edge[36], int r[3] )
{
    sad_intra_8x8_edge_x3( fenc, edge, r );
}

void x264_intra_satd_x3_8x8c_aie128( pixel *fenc, pixel *fdec, int r[3] )
{
    satd_intra_8x8c_x3( fenc, fdec, r );
}
void x264_intra_sad_x3_8x8c_aie128( pixel *fenc, pixel *fdec, int r[3] )
{
    sad_intra_8x8c_x3( fenc, fdec, r );
}
void x264_intra_satd_x3_8x16c_aie128( pixel *fenc, pixel *fdec, int r[3] )
{
    satd_intra_8x16c_x3( fenc, fdec, r );
}
void x264_intra_sad_x3_8x16c_aie128( pixel *fenc, pixel *fdec, int r[3] )
{
    sad_intra_8x16c_x3( fenc, fdec, r );
}


#else

#define AIE_STUB_SAD(W,H) \
int x264_pixel_sad_##W##x##H##_aie128( pixel *a, intptr_t sa, pixel *b, intptr_t sb ) { (void)a;(void)sa;(void)b;(void)sb; return 0; }
#define AIE_STUB_SATD(W,H) \
int x264_pixel_satd_##W##x##H##_aie128( pixel *a, intptr_t sa, pixel *b, intptr_t sb ) { (void)a;(void)sa;(void)b;(void)sb; return 0; }
AIE_STUB_SAD(16,16) AIE_STUB_SAD(16,8) AIE_STUB_SAD(8,16) AIE_STUB_SAD(8,8) AIE_STUB_SAD(8,4) AIE_STUB_SAD(4,8) AIE_STUB_SAD(4,4)
AIE_STUB_SATD(16,16) AIE_STUB_SATD(16,8) AIE_STUB_SATD(8,16) AIE_STUB_SATD(8,8) AIE_STUB_SATD(8,4) AIE_STUB_SATD(4,8) AIE_STUB_SATD(4,4)

#endif
