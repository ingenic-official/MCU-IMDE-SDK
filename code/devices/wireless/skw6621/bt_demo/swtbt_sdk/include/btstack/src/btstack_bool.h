/* Copyright (C) 2026 SeekwaveTech */

/*
 * btstack_bool.h
 *
 * Provide bool type */

#ifndef BTSTACK_BOOL_H
#define BTSTACK_BOOL_H

#if !defined(__cplusplus)

//
// Check for C99
// see: https://sourceforge.net/p/predef/wiki/Standards/
//
#if defined(__STDC__)
#   if defined(__STDC_VERSION__)
#     if (__STDC_VERSION__ >= 199901L)
#       define PREDEF_STANDARD_C_1999
#     endif
#  endif
#endif /* __STDC__ */

// Detecting C99 in Visual Studio requires to disable Microsoft Extensions (/Za) which causes other issues
// Workaround: if MSC, assume stdbool.h exists, which is true for Visual Studio 2022
#ifdef _MSC_VER
#define PREDEF_STANDARD_C_1999
#endif

// define boolean type - required for MISRA-C 2012 Essential Type System
#ifdef PREDEF_STANDARD_C_1999

// use <stdbool.h> if C99 or higher
#   include <stdbool.h>

#else /* PREDEF_STANDARD_C_1999 */

// backport for pre-c99 compilers or incorrect detection
#ifndef bool
#define bool unsigned char
#endif
#ifndef false
#define false 0
#endif
#ifndef true
#define true 1
#endif

#endif /* PREDEF_STANDARD_C_1999 */

#endif /* __cplusplus */

#endif /* BTSTACK_BOOL_H */
