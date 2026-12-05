#ifndef X264_IM_QUANT_H
#define X264_IM_QUANT_H

#define x264_quant_4x4_aie128 x264_template(quant_4x4_aie128)
int x264_quant_4x4_aie128( dctcoef dct[16], udctcoef mf[16], udctcoef bias[16] );
#define x264_quant_4x4x4_aie128 x264_template(quant_4x4x4_aie128)
int x264_quant_4x4x4_aie128( dctcoef dct[4][16], udctcoef mf[16], udctcoef bias[16] );
#define x264_quant_4x4_dc_aie128 x264_template(quant_4x4_dc_aie128)
int x264_quant_4x4_dc_aie128( dctcoef dct[16], int mf, int bias );
#define x264_dequant_4x4_aie128 x264_template(dequant_4x4_aie128)
void x264_dequant_4x4_aie128( dctcoef dct[16], int dequant_mf[6][16], int i_qp );
#define x264_dequant_4x4_dc_aie128 x264_template(dequant_4x4_dc_aie128)
void x264_dequant_4x4_dc_aie128( dctcoef dct[16], int dequant_mf[6][16], int i_qp );

#endif
