#ifndef CPU_LDS_SYMBOL_H
#define CPU_LDS_SYMBOL_H

#include "im_types.h"

#define __VECTORS_SIZE 0x80U

extern unsigned int __ro_start;
extern unsigned int __ro_end;
extern unsigned int __bss_start;
extern unsigned int __bss_end;
extern unsigned int __start;
extern unsigned int _user_stack_start;
extern unsigned int _user_stack_end;
extern unsigned int _irq_stack_start;
extern unsigned int _irq_stack_end;
extern unsigned int _user_heap_start;
extern unsigned int _user_heap_end;
extern unsigned int _mapped_rtosdata_size;

#define __text_start __ro_start
#define __text_end   __ro_end

#define TEXT_SEGMENT_START ((uintptr_t)&__ro_start)
#define TEXT_SEGMENT_END   ((uintptr_t)&__ro_end)
#define IS_IN_TEXT_SEGMENT(addr) \
    (((uintptr_t)(addr) >= TEXT_SEGMENT_START) && \
     ((uintptr_t)(addr) <= TEXT_SEGMENT_END))
#define IS_HALFWORD_ALIGNED(addr) (((uintptr_t)(addr) & 0x1UL) == 0UL)
#define IS_WORD_ALIGNED(addr)     (((uintptr_t)(addr) & 0x3UL) == 0UL)

#endif /* CPU_LDS_SYMBOL_H */
