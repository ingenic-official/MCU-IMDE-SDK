/*****************************************************************************
 * x264 移植配置头（手写，对应 x264 configure 生成的 config.h）
 *
 * 适配目标：g32s10x (RISC-V32) + FreeRTOS + newlib
 *   - 无汇编加速（x264 无 RISC-V 汇编后端，走纯 C 通用路径）
 *   - 无线程（无 pthread，单线程编码）
 *   - 8bit 单版本
 *
 * 位置说明：本文件放在 common/ 目录（而非源码根目录），利用
 *   #include "config.h" 双引号相对 include 优先当前文件目录的特性，
 *   避开与工程 include/config.h（kconfig 生成的 CONFIG_XXX 宏）的命名冲突。
 *
 * 注意：x264 的 C 代码中会直接引用某些 HAVE_xxx 宏（运行时 if，而非 #if），
 * 因此必须显式定义全部宏（开启=1 / 关闭=0），否则报 undeclared。
 *****************************************************************************/
#ifndef X264_CONFIG_H
#define X264_CONFIG_H

/* ===================== 位深（8bit 单版本） ===================== */
/* BIT_DEPTH / HIGH_BIT_DEPTH 由 Makefile CFLAGS 传入：
 *   -DBIT_DEPTH=8 -DHIGH_BIT_DEPTH=0                              */
#define HAVE_BITDEPTH8 1
#define HAVE_BITDEPTH10 0

/* ===================== newlib 标准库（开启） ===================== */
#define HAVE_MALLOC_H   1   /* malloc.h + memalign 对齐分配 */
#define HAVE_LOG2F      1   /* math.h 的 log2f */
#define HAVE_STRTOK_R   1   /* string.h 的 strtok_r */

/* ===================== 汇编加速（全部关闭，纯 C） ===================== */
#define HAVE_MMX        0
#define HAVE_ARMV6      0
#define HAVE_ARMV6T2    0
#define HAVE_NEON       0
#define HAVE_AARCH64    0
#define HAVE_ALTIVEC    0
#define HAVE_ALTIVEC_H  0
#define HAVE_MSA        0
#define HAVE_LSX        0
#define HAVE_VSX        0
#define HAVE_DOTPROD    0
#define HAVE_I8MM       0
#define HAVE_SVE        0
#define HAVE_SVE2       0
#define HAVE_RISCV64    0
#define HAVE_RVV        0

/* 君正 IM 平台向量加速（Ingenic 私有 SIMD 扩展，当前实现基于 128bit AIE 向量单元）。
 * 命名非最终版，待平台方案定型后再收敛 */
#ifndef HAVE_IM_SIMD_X264
#define HAVE_IM_SIMD_X264 0
#endif

#define HAVE_X86_INLINE_ASM   0
#define HAVE_ARM_INLINE_ASM   0
#define HAVE_VECTOREXT  0
#define HAVE_INTEL_DISPATCHER 0
#define HAVE_AS_ARCHEXT_DOTPROD_DIRECTIVE 0
#define HAVE_AS_ARCHEXT_I8MM_DIRECTIVE    0
#define HAVE_AS_ARCHEXT_SVE_DIRECTIVE     0
#define HAVE_AS_ARCHEXT_SVE2_DIRECTIVE    0

/* ===================== 线程（关闭，单线程） ===================== */
#define HAVE_THREAD         0
#define HAVE_POSIXTHREAD    0
#define HAVE_WIN32THREAD    0
#define HAVE_BEOSTHREAD     0

/* ===================== 系统能力（裸机 FreeRTOS，关闭） ===================== */
#define HAVE_MMAP       0
#define HAVE_THP        0
#define HAVE_CLOCK_GETTIME 0
#define HAVE_GETAUXVAL  0
#define HAVE_ELF_AUX_INFO 0
#define HAVE_SYSCONF    0
#define HAVE_CPU_COUNT  0
#define HAVE_SYNC_FETCH_AND_ADD 0
#define HAVE_OPENCL     0

/* ===================== 功能/授权（关闭） ===================== */
#define HAVE_GPL        0
#define HAVE_INTERLACED 0
#define HAVE_SWSCALE    0
#define HAVE_LAVF       0
#define HAVE_FFMS       0
#define HAVE_GPAC       0
#define HAVE_AVS        0
#define HAVE_LSMASH     0
#define HAVE_WINRT      0
#define HAVE_AS_FUNC    0

#endif /* X264_CONFIG_H */
