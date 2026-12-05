# x264 软件编码库（RISC-V32 / 8bit / 单线程；支持纯 C 及可选 AIE128 加速）
# -Ithird_party/x264 已在 package/third_party/x264/x264.mk 全局加入
# -DBIT_DEPTH=8 -DHIGH_BIT_DEPTH=0 : 8bit 单版本（仅本目录，生成 x264_8_xxx 符号）

CFLAGS += -DBIT_DEPTH=8 -DHIGH_BIT_DEPTH=0


# ---- 君正 IM 平台向量加速（开关见 common/config.h 的 HAVE_IM_SIMD_X264）----
src-y += common/risc-v/g32s10/dct-c.c
src-y += common/risc-v/g32s10/pixel-c.c
src-y += common/risc-v/g32s10/quant-c.c
src-y += common/risc-v/g32s10/predict-c.c

# ---- 位深无关（编译一次）----
src-y += common/osdep.c
src-y += common/base.c
src-y += common/cpu.c
src-y += common/tables.c
src-y += encoder/api.c

# ---- 位深模板化（8bit）----
src-y += common/mc.c
src-y += common/predict.c
src-y += common/pixel.c
src-y += common/macroblock.c
src-y += common/frame.c
src-y += common/dct.c
src-y += common/cabac.c
src-y += common/common.c
src-y += common/rectangle.c
src-y += common/set.c
src-y += common/quant.c
src-y += common/deblock.c
src-y += common/vlc.c
src-y += common/mvpred.c
src-y += common/bitstream.c
src-y += encoder/analyse.c
src-y += encoder/me.c
src-y += encoder/ratecontrol.c
src-y += encoder/set.c
src-y += encoder/macroblock.c
src-y += encoder/cabac.c
src-y += encoder/cavlc.c
src-y += encoder/encoder.c
src-y += encoder/lookahead.c
