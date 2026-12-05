#ifndef CPU_MODULE_H
#define CPU_MODULE_H

#include <elf.h>
#include <stddef.h>

#include "im_cache.h"

struct module;

struct mod_arch_specific {
    void *r_mips_hi16_list;
};

static inline int apply_relocate(Elf32_Shdr *sechdrs,
                                 const char *strtab,
                                 unsigned int symindex,
                                 unsigned int relsec,
                                 struct module *me)
{
    (void)sechdrs;
    (void)strtab;
    (void)symindex;
    (void)relsec;
    (void)me;
    return -1;
}

static inline int apply_relocate_add(Elf32_Shdr *sechdrs,
                                     const char *strtab,
                                     unsigned int symindex,
                                     unsigned int relsec,
                                     struct module *me)
{
    (void)sechdrs;
    (void)strtab;
    (void)symindex;
    (void)relsec;
    (void)me;
    return -1;
}

static inline unsigned int arch_mod_section_prepend(struct module *mod,
                                                    unsigned int section)
{
    (void)mod;
    (void)section;
    return 0U;
}

static inline int module_arch_check(Elf32_Ehdr *hdr,
                                    Elf32_Shdr *sechdrs,
                                    char *secstrings,
                                    struct module *mod)
{
    (void)hdr;
    (void)sechdrs;
    (void)secstrings;
    (void)mod;
    return -1;
}

static inline unsigned long module_align(unsigned long size)
{
    return (size + 3UL) & ~3UL;
}

static inline void *module_alloc(unsigned long size)
{
    (void)size;
    return NULL;
}

static inline void module_free(void *data)
{
    (void)data;
}

static inline int module_finalize(const Elf32_Ehdr *hdr,
                                  const Elf32_Shdr *sechdrs,
                                  struct module *me)
{
    (void)hdr;
    (void)sechdrs;
    (void)me;
    return -1;
}

static inline void flush_module_icache(const struct module *mod)
{
    (void)mod;
    sys_cache_inst_invalidate_all();
}

#endif /* CPU_MODULE_H */
