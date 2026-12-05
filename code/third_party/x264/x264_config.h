/*****************************************************************************
 * x264 导出配置头（手写，对应 x264 configure 生成的 x264_config.h）
 * 被 x264.h 通过 #include "x264_config.h" 引入，放源码根目录（与 x264.h 同级）。
 *****************************************************************************/
#ifndef X264_X264_CONFIG_H
#define X264_X264_CONFIG_H

#define X264_GPL           0
#define X264_INTERLACED    0
#define X264_BIT_DEPTH     8
#define X264_CHROMA_FORMAT 0   /* 0 = all，实际只编译 8bit / I420 */

#define X264_VERSION       " r165"
#define X264_POINTVER      "0.165.0"

#endif /* X264_X264_CONFIG_H */
