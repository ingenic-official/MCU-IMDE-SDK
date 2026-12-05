#ifndef PORTCONTEXT_H
#define PORTCONTEXT_H

#include "im_config.h"

#if defined(CONFIG_BUILD_CORE_V1)
#include "portcontext_v1.h"
#elif defined(CONFIG_BUILD_CORE_V0)
#include "portcontext_v0.h"
#else
#error No supported core context selected.
#endif

#if defined(__ASSEMBLER__)
.macro PORTCONTEXT_SAVE_EXCEPTION_INFO base
    csrr    t0, mcause
    sw      t0, MCAUSE_OFFSET(\base)
    csrr    t0, mtval
    sw      t0, MTVAL_OFFSET(\base)
    addi    t0, \base, PORTCONTEXT_CONTEXT_SIZE
    sw      t0, ORIGINAL_SP_OFFSET(\base)
    sw      x3, GP_OFFSET(\base)
    sw      x4, TP_OFFSET(\base)
.endm
#endif

#endif /* PORTCONTEXT_H */
