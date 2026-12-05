#include "common/common.h"
#include "common/pixel.h"
#include "predict.h"

#if HAVE_IM_SIMD_X264
#include <riscv_aie.h>

/* 16x16 帧内预测实现（原在 pixel-c.c 内，按官方 mips/predict-c.c 的模块划分拆出） */

static inline void aie_predict_16x16_v( pixel *dst )
{
    aie_vuint8_t top = _aie128_lavb( dst - FDEC_STRIDE, 0 );
    for( int y = 0; y < 16; y++ )
        _aie128_savb( top, dst + y * FDEC_STRIDE, 0 );
}

static inline void aie_predict_16x16_h( pixel *dst )
{
    for( int y = 0; y < 16; y++ )
    {
        uint32_t value = PIXEL_SPLAT_X4( dst[-1] );
        aie_vuint32_t source = (aie_vuint32_t){ value, 0, 0, 0 };
        aie_vuint8_t row = (aie_vuint8_t)_aie128_repiw( source, 0 );
        _aie128_savb( row, dst, 0 );
        dst += FDEC_STRIDE;
    }
}

static inline void aie_predict_16x16_dc( pixel *dst )
{
    int dc = 0;
    for( int i = 0; i < 16; i++ )
        dc += dst[-1 + i * FDEC_STRIDE] + dst[i - FDEC_STRIDE];
    pixel value = (pixel)((dc + 16) >> 5);
    aie_vuint32_t source = (aie_vuint32_t){ PIXEL_SPLAT_X4( value ), 0, 0, 0 };
    aie_vuint8_t row = (aie_vuint8_t)_aie128_repiw( source, 0 );
    for( int y = 0; y < 16; y++ )
        _aie128_savb( row, dst + y * FDEC_STRIDE, 0 );
}

static inline void aie_predict_16x16_dc_left( pixel *dst )
{
    int dc = 0;
    for( int i = 0; i < 16; i++ )
        dc += dst[-1 + i * FDEC_STRIDE];
    pixel value = (pixel)((dc + 8) >> 4);
    aie_vuint32_t source = (aie_vuint32_t){ PIXEL_SPLAT_X4( value ), 0, 0, 0 };
    aie_vuint8_t row = (aie_vuint8_t)_aie128_repiw( source, 0 );
    for( int y = 0; y < 16; y++ )
        _aie128_savb( row, dst + y * FDEC_STRIDE, 0 );
}

static inline void aie_predict_16x16_dc_top( pixel *dst )
{
    int dc = 0;
    for( int i = 0; i < 16; i++ )
        dc += dst[i - FDEC_STRIDE];
    pixel value = (pixel)((dc + 8) >> 4);
    aie_vuint32_t source = (aie_vuint32_t){ PIXEL_SPLAT_X4( value ), 0, 0, 0 };
    aie_vuint8_t row = (aie_vuint8_t)_aie128_repiw( source, 0 );
    for( int y = 0; y < 16; y++ )
        _aie128_savb( row, dst + y * FDEC_STRIDE, 0 );
}

static inline void aie_predict_16x16_dc_128( pixel *dst )
{
    aie_vuint32_t source = (aie_vuint32_t){ PIXEL_SPLAT_X4( 128 ), 0, 0, 0 };
    aie_vuint8_t row = (aie_vuint8_t)_aie128_repiw( source, 0 );
    for( int y = 0; y < 16; y++ )
        _aie128_savb( row, dst + y * FDEC_STRIDE, 0 );
}

static inline void aie_predict_16x16_p( pixel *dst )
{
    int H = 0, V = 0;
    for( int i = 0; i <= 7; i++ )
    {
        H += ( i + 1 ) * ( dst[8 + i - FDEC_STRIDE] - dst[6 - i - FDEC_STRIDE] );
        V += ( i + 1 ) * ( dst[-1 + (8 + i) * FDEC_STRIDE] - dst[-1 + (6 - i) * FDEC_STRIDE] );
    }

    int a = 16 * ( dst[-1 + 15 * FDEC_STRIDE] + dst[15 - FDEC_STRIDE] );
    int b = ( 5 * H + 32 ) >> 6;
    int c = ( 5 * V + 32 ) >> 6;
    int i00 = a - b * 7 - c * 7 + 16;
    pixel row_pixels[16] __attribute__((aligned(64)));

    for( int y = 0; y < 16; y++ )
    {
        int pix = i00;
        for( int x = 0; x < 16; x++ )
        {
            row_pixels[x] = x264_clip_pixel( pix >> 5 );
            pix += b;
        }
        _aie128_savb( (aie_vuint8_t)_aie128_lavb( row_pixels, 0 ),
                      dst + y * FDEC_STRIDE, 0 );
        i00 += c;
    }
}

/* predict 模块对外 API */

void x264_intra_predict_vert_16x16_aie128( pixel *dst ) { aie_predict_16x16_v( dst ); }
void x264_intra_predict_hor_16x16_aie128( pixel *dst ) { aie_predict_16x16_h( dst ); }
void x264_intra_predict_dc_16x16_aie128( pixel *dst ) { aie_predict_16x16_dc( dst ); }
void x264_intra_predict_plane_16x16_aie128( pixel *dst ) { aie_predict_16x16_p( dst ); }
void x264_intra_predict_dc_left_16x16_aie128( pixel *dst ) { aie_predict_16x16_dc_left( dst ); }
void x264_intra_predict_dc_top_16x16_aie128( pixel *dst ) { aie_predict_16x16_dc_top( dst ); }
void x264_intra_predict_dc_128_16x16_aie128( pixel *dst ) { aie_predict_16x16_dc_128( dst ); }

#endif
