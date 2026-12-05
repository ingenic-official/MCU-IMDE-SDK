#ifndef X264_IM_PIXEL_H
#define X264_IM_PIXEL_H

#define x264_pixel_sad_16x16_aie128 x264_template(pixel_sad_16x16_aie128)
int x264_pixel_sad_16x16_aie128( pixel *, intptr_t, pixel *, intptr_t );
#define x264_pixel_sad_16x8_aie128 x264_template(pixel_sad_16x8_aie128)
int x264_pixel_sad_16x8_aie128( pixel *, intptr_t, pixel *, intptr_t );
#define x264_pixel_sad_8x16_aie128 x264_template(pixel_sad_8x16_aie128)
int x264_pixel_sad_8x16_aie128( pixel *, intptr_t, pixel *, intptr_t );
#define x264_pixel_sad_8x8_aie128 x264_template(pixel_sad_8x8_aie128)
int x264_pixel_sad_8x8_aie128( pixel *, intptr_t, pixel *, intptr_t );
#define x264_pixel_sad_8x4_aie128 x264_template(pixel_sad_8x4_aie128)
int x264_pixel_sad_8x4_aie128( pixel *, intptr_t, pixel *, intptr_t );
#define x264_pixel_sad_4x8_aie128 x264_template(pixel_sad_4x8_aie128)
int x264_pixel_sad_4x8_aie128( pixel *, intptr_t, pixel *, intptr_t );
#define x264_pixel_sad_4x4_aie128 x264_template(pixel_sad_4x4_aie128)
int x264_pixel_sad_4x4_aie128( pixel *, intptr_t, pixel *, intptr_t );

#define x264_pixel_satd_16x16_aie128 x264_template(pixel_satd_16x16_aie128)
int x264_pixel_satd_16x16_aie128( pixel *, intptr_t, pixel *, intptr_t );
#define x264_pixel_satd_16x8_aie128 x264_template(pixel_satd_16x8_aie128)
int x264_pixel_satd_16x8_aie128( pixel *, intptr_t, pixel *, intptr_t );
#define x264_pixel_satd_8x16_aie128 x264_template(pixel_satd_8x16_aie128)
int x264_pixel_satd_8x16_aie128( pixel *, intptr_t, pixel *, intptr_t );
#define x264_pixel_satd_8x8_aie128 x264_template(pixel_satd_8x8_aie128)
int x264_pixel_satd_8x8_aie128( pixel *, intptr_t, pixel *, intptr_t );
#define x264_pixel_satd_8x4_aie128 x264_template(pixel_satd_8x4_aie128)
int x264_pixel_satd_8x4_aie128( pixel *, intptr_t, pixel *, intptr_t );
#define x264_pixel_satd_4x8_aie128 x264_template(pixel_satd_4x8_aie128)
int x264_pixel_satd_4x8_aie128( pixel *, intptr_t, pixel *, intptr_t );
#define x264_pixel_satd_4x4_aie128 x264_template(pixel_satd_4x4_aie128)
int x264_pixel_satd_4x4_aie128( pixel *, intptr_t, pixel *, intptr_t );

#define x264_pixel_sad_x3_16x16_aie128 x264_template(pixel_sad_x3_16x16_aie128)
void x264_pixel_sad_x3_16x16_aie128( pixel *, pixel *, pixel *, pixel *, intptr_t, int[3] );
#define x264_pixel_sad_x3_16x8_aie128 x264_template(pixel_sad_x3_16x8_aie128)
void x264_pixel_sad_x3_16x8_aie128( pixel *, pixel *, pixel *, pixel *, intptr_t, int[3] );
#define x264_pixel_sad_x3_8x16_aie128 x264_template(pixel_sad_x3_8x16_aie128)
void x264_pixel_sad_x3_8x16_aie128( pixel *, pixel *, pixel *, pixel *, intptr_t, int[3] );
#define x264_pixel_sad_x3_8x8_aie128 x264_template(pixel_sad_x3_8x8_aie128)
void x264_pixel_sad_x3_8x8_aie128( pixel *, pixel *, pixel *, pixel *, intptr_t, int[3] );
#define x264_pixel_sad_x3_8x4_aie128 x264_template(pixel_sad_x3_8x4_aie128)
void x264_pixel_sad_x3_8x4_aie128( pixel *, pixel *, pixel *, pixel *, intptr_t, int[3] );
#define x264_pixel_sad_x3_4x8_aie128 x264_template(pixel_sad_x3_4x8_aie128)
void x264_pixel_sad_x3_4x8_aie128( pixel *, pixel *, pixel *, pixel *, intptr_t, int[3] );
#define x264_pixel_sad_x3_4x4_aie128 x264_template(pixel_sad_x3_4x4_aie128)
void x264_pixel_sad_x3_4x4_aie128( pixel *, pixel *, pixel *, pixel *, intptr_t, int[3] );

#define x264_pixel_satd_x3_16x16_aie128 x264_template(pixel_satd_x3_16x16_aie128)
void x264_pixel_satd_x3_16x16_aie128( pixel *, pixel *, pixel *, pixel *, intptr_t, int[3] );
#define x264_pixel_satd_x3_16x8_aie128 x264_template(pixel_satd_x3_16x8_aie128)
void x264_pixel_satd_x3_16x8_aie128( pixel *, pixel *, pixel *, pixel *, intptr_t, int[3] );
#define x264_pixel_satd_x3_8x16_aie128 x264_template(pixel_satd_x3_8x16_aie128)
void x264_pixel_satd_x3_8x16_aie128( pixel *, pixel *, pixel *, pixel *, intptr_t, int[3] );
#define x264_pixel_satd_x3_8x8_aie128 x264_template(pixel_satd_x3_8x8_aie128)
void x264_pixel_satd_x3_8x8_aie128( pixel *, pixel *, pixel *, pixel *, intptr_t, int[3] );
#define x264_pixel_satd_x3_8x4_aie128 x264_template(pixel_satd_x3_8x4_aie128)
void x264_pixel_satd_x3_8x4_aie128( pixel *, pixel *, pixel *, pixel *, intptr_t, int[3] );
#define x264_pixel_satd_x3_4x8_aie128 x264_template(pixel_satd_x3_4x8_aie128)
void x264_pixel_satd_x3_4x8_aie128( pixel *, pixel *, pixel *, pixel *, intptr_t, int[3] );
#define x264_pixel_satd_x3_4x4_aie128 x264_template(pixel_satd_x3_4x4_aie128)
void x264_pixel_satd_x3_4x4_aie128( pixel *, pixel *, pixel *, pixel *, intptr_t, int[3] );

#define x264_intra_satd_x3_16x16_aie128 x264_template(intra_satd_x3_16x16_aie128)
void x264_intra_satd_x3_16x16_aie128( pixel *, pixel *, int[3] );
#define x264_intra_sad_x3_16x16_aie128 x264_template(intra_sad_x3_16x16_aie128)
void x264_intra_sad_x3_16x16_aie128( pixel *, pixel *, int[3] );
#define x264_intra_satd_x3_4x4_aie128 x264_template(intra_satd_x3_4x4_aie128)
void x264_intra_satd_x3_4x4_aie128( pixel *, pixel *, int[3] );
#define x264_intra_sad_x3_4x4_aie128 x264_template(intra_sad_x3_4x4_aie128)
void x264_intra_sad_x3_4x4_aie128( pixel *, pixel *, int[3] );
#define x264_intra_satd_x3_8x8_aie128 x264_template(intra_satd_x3_8x8_aie128)
void x264_intra_satd_x3_8x8_aie128( pixel *, pixel[36], int[3] );
#define x264_intra_sad_x3_8x8_aie128 x264_template(intra_sad_x3_8x8_aie128)
void x264_intra_sad_x3_8x8_aie128( pixel *, pixel[36], int[3] );
#define x264_intra_satd_x3_8x8c_aie128 x264_template(intra_satd_x3_8x8c_aie128)
void x264_intra_satd_x3_8x8c_aie128( pixel *, pixel *, int[3] );
#define x264_intra_sad_x3_8x8c_aie128 x264_template(intra_sad_x3_8x8c_aie128)
void x264_intra_sad_x3_8x8c_aie128( pixel *, pixel *, int[3] );
#define x264_intra_satd_x3_8x16c_aie128 x264_template(intra_satd_x3_8x16c_aie128)
void x264_intra_satd_x3_8x16c_aie128( pixel *, pixel *, int[3] );
#define x264_intra_sad_x3_8x16c_aie128 x264_template(intra_sad_x3_8x16c_aie128)
void x264_intra_sad_x3_8x16c_aie128( pixel *, pixel *, int[3] );

#endif
