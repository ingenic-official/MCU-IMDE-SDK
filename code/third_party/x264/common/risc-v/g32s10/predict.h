#ifndef X264_IM_PREDICT_H
#define X264_IM_PREDICT_H

/* 注意：本头文件依赖调用方先包含 common.h（pixel 的定义），
 * 与 x86/predict.h、mips/predict.h 等官方平台头文件的做法一致。 */

#define x264_intra_predict_vert_16x16_aie128 x264_template(intra_predict_vert_16x16_aie128)
void x264_intra_predict_vert_16x16_aie128( pixel * );
#define x264_intra_predict_hor_16x16_aie128 x264_template(intra_predict_hor_16x16_aie128)
void x264_intra_predict_hor_16x16_aie128( pixel * );
#define x264_intra_predict_dc_16x16_aie128 x264_template(intra_predict_dc_16x16_aie128)
void x264_intra_predict_dc_16x16_aie128( pixel * );
#define x264_intra_predict_plane_16x16_aie128 x264_template(intra_predict_plane_16x16_aie128)
void x264_intra_predict_plane_16x16_aie128( pixel * );
#define x264_intra_predict_dc_left_16x16_aie128 x264_template(intra_predict_dc_left_16x16_aie128)
void x264_intra_predict_dc_left_16x16_aie128( pixel * );
#define x264_intra_predict_dc_top_16x16_aie128 x264_template(intra_predict_dc_top_16x16_aie128)
void x264_intra_predict_dc_top_16x16_aie128( pixel * );
#define x264_intra_predict_dc_128_16x16_aie128 x264_template(intra_predict_dc_128_16x16_aie128)
void x264_intra_predict_dc_128_16x16_aie128( pixel * );

#endif
