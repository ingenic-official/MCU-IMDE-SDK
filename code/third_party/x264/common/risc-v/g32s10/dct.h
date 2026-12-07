#ifndef X264_IM_DCT_H
#define X264_IM_DCT_H

/* 注意：本头文件依赖调用方先包含 common.h（pixel/dctcoef 的定义），
 * 与 x86/dct.h、mips/pixel.h 等官方平台头文件的做法一致。 */

#define x264_add16x16_idct_aie128 x264_template(add16x16_idct_aie128)
void x264_add16x16_idct_aie128( pixel *p_dst, dctcoef dct[16][16] );

#endif
