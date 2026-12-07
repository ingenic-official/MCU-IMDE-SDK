/* RISC-V configuration for the G32S10 freestanding firmware build. */
#ifndef LIBSAMPLERATE_CONFIG_RISCV32_H
#define LIBSAMPLERATE_CONFIG_RISCV32_H

/* The platform-independent type, endian, and package settings are shared. */
#include "config_mips.h"

#undef GCC_MAJOR_VERSION
#define GCC_MAJOR_VERSION 12

/* The firmware link does not currently include libm. Use float_cast.h's
 * portable cast fallback instead of emitting lrint/lrintf references. */
#undef HAVE_LIBM
#define HAVE_LIBM 0
#undef HAVE_LRINT
#define HAVE_LRINT 0
#undef HAVE_LRINTF
#define HAVE_LRINTF 0

#endif /* LIBSAMPLERATE_CONFIG_RISCV32_H */
