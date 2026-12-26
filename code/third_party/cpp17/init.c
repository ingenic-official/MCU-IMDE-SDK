#include "im_cpp17_runtime.h"

#include <stdlib.h>

extern void __libc_init_array(void);

/* The SDK uses its own reset code instead of GCC's crtbegin.o. */
__attribute__((visibility("hidden"))) void *__dso_handle = &__dso_handle;

/* Prebuilt libstdc++ can still throw e.g. std::bad_alloc. Stop before
 * entering an unwinder that is unsupported on the SDK targets.
 */
_Noreturn void __wrap___cxa_throw(void *exception, void *type, void (*destroy)(void *))
{
    (void)exception;
    (void)type;
    (void)destroy;
    abort();
}

_Noreturn void __wrap___cxa_rethrow(void)
{
    abort();
}

void imde_cpp17_init(void)
{
    __libc_init_array();
}
