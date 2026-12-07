#ifndef MICROPY_INCLUDED_G32S10_MPCONFIGPORT_H
#define MICROPY_INCLUDED_G32S10_MPCONFIGPORT_H

#include <stdint.h>
#include <alloca.h>

#define MICROPY_CONFIG_ROM_LEVEL            (MICROPY_CONFIG_ROM_LEVEL_BASIC_FEATURES)
#define MICROPY_LONGINT_IMPL                (MICROPY_LONGINT_IMPL_LONGLONG)

#define MICROPY_NLR_SETJMP                  (1)
#define MICROPY_ENABLE_COMPILER             (1)
#define MICROPY_ENABLE_GC                   (1)
#define MICROPY_ENABLE_FINALISER            (1)
#define MICROPY_ENABLE_REPL_HELPERS         (1)
#define MICROPY_HELPER_REPL                 (1)
#define MICROPY_REPL_AUTO_INDENT            (1)
#define MICROPY_ENABLE_SOURCE_LINE          (1)
#define MICROPY_ERROR_REPORTING             (MICROPY_ERROR_REPORTING_TERSE)

#define MICROPY_PY_BUILTINS_INPUT           (1)
#define MICROPY_PY_BUILTINS_OPEN            (1)
#define MICROPY_PY_GC                       (1)
#define MICROPY_PY_IO                       (1)
#define MICROPY_PY_IO_IOBASE                (1)
#define MICROPY_PY_IO_BYTESIO               (1)
#define MICROPY_PY_IO_BUFFEREDWRITER        (0)
#define MICROPY_PY_OS                       (0)
#define MICROPY_PY_SYS                      (1)
#if defined(MICROPY_G32S10_ASYNCIO)
#define MICROPY_PY_ASYNCIO                  (1)
#define MICROPY_PY_SELECT                   (1)
#define MICROPY_PY_SYS_STDFILES             (1)
#else
#define MICROPY_PY_SYS_STDFILES             (0)
#endif
#define MICROPY_PY_TIME                     (1)

#define MICROPY_READER_POSIX                (1)

#define MICROPY_MODULE_FROZEN_MPY           (0)
#define MICROPY_MODULE_FROZEN_STR           (0)

#define MICROPY_ALLOC_PATH_MAX              (256)
#define MICROPY_MALLOC_USES_ALLOCATED_SIZE  (0)
#define MICROPY_KBD_EXCEPTION               (0)
#define MICROPY_PY_SYS_PLATFORM             "g32s10"

#define MICROPY_HW_BOARD_NAME               "g32s10"
#define MICROPY_HW_MCU_NAME                 "g32s10"

typedef int mp_int_t;
typedef unsigned int mp_uint_t;
typedef long mp_off_t;

#define MP_STATE_PORT MP_STATE_VM

#define MICROPY_PORT_ROOT_POINTERS \
    const char *readline_hist[8];

#endif /* MICROPY_INCLUDED_G32S10_MPCONFIGPORT_H */
