#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <malloc.h>

/* include this head file only for cache sync */
//#include "tnpu_os_cache.h"
#include "hal_tnpu_ctl.h"
#include "tnpu_elf.h"
#include "tnpu_list.h"
#include "tnpu_loader.h"

#ifndef TNPU_DL_DEBUG
#define TNPU_DL_DEBUG                   0
#endif

#if TNPU_DL_DEBUG
#define TNPU_DL_PRINT(...)              do { printf("[TNPU] " __VA_ARGS__); } while (0)
#else
#define TNPU_DL_PRINT(...)              do { } while (0)
#endif

#define TNPU_ERR(...)                   do { printf("[TNPU] ERROR: " __VA_ARGS__); } while (0)

#define TNPU_PAGE_SIZE                  0x1000
#define TNPU_DL_NAME_MAX                32
#define TNPU_DL_MAX_DEPS                4

#define TNPU_R_RISCV_32                 1
#define TNPU_R_RISCV_RELATIVE           3
#define TNPU_R_RISCV_JUMP_SLOT          5

struct tnpu_dl_info {
	struct tnpu_list      node;
	unsigned int          paddr;
	unsigned int          size;
	unsigned int          ref_cnt;
	void                 *vaddr;

	Elf32_Dyn            *dyn;
	char                 *strtab;
	Elf32_Sym            *symtab;
	Elf32_Rela           *rela;
	unsigned int          sym_num;
	unsigned int          strtab_size;
	unsigned int          rela_num;

	unsigned int          need_lib_num;
	struct tnpu_dl_info  *need_lib[TNPU_DL_MAX_DEPS];
	char                  name[TNPU_DL_NAME_MAX];
};

struct tnpu_loader {
	struct tnpu_list dl_list;
};

static void *tnpu_mem_alloc(unsigned int size, unsigned int align,
		unsigned int *paddr_out)
{
	void *vaddr = memalign(align, size);

	if (vaddr == NULL)
		return NULL;

	*paddr_out = (unsigned int)(uintptr_t)vaddr;
	return vaddr;
}

static void tnpu_mem_free(void *vaddr)
{
	free(vaddr);
}

static unsigned int tnpu_dl_strnlen(const char *value, unsigned int max)
{
	unsigned int length = 0;

	while (length < max && value[length] != '\0')
		length++;
	return length;
}

static int tnpu_dl_range_valid(unsigned int offset, unsigned int size,
		unsigned int limit)
{
	return offset <= limit && size <= limit - offset;
}

static struct tnpu_dl_info *tnpu_dl_find_lib(struct tnpu_loader *loader,
		const char *name)
{
	struct tnpu_dl_info *lib;

	TNPU_LIST_FOR_EACH_ENTRY(lib, &loader->dl_list, node) {
		if (strcmp(name, lib->name) == 0)
			return lib;
	}

	return NULL;
}

static int tnpu_dl_symbol_supported(const Elf32_Sym *sym, const char *name)
{
	if (ELF32_ST_TYPE(sym->st_info) == STT_OBJECT &&
			ELF32_ST_BIND(sym->st_info) == STB_GLOBAL) {
		TNPU_ERR("unsupported global object: %s\n", name);
		return -1;
	}

	if (sym->st_value != 0 && ELF32_ST_TYPE(sym->st_info) != STT_FUNC) {
		TNPU_ERR("unsupported symbol type: %s\n", name);
		return -1;
	}

	return 0;
}

static const char *tnpu_dl_symbol_name(const struct tnpu_dl_info *lib,
		const Elf32_Sym *sym)
{
	unsigned int length;

	if (sym->st_name >= lib->strtab_size)
		return NULL;

	length = lib->strtab_size - sym->st_name;
	if (tnpu_dl_strnlen(lib->strtab + sym->st_name, length) == length)
		return NULL;

	return lib->strtab + sym->st_name;
}

static void tnpu_dl_free(struct tnpu_dl_info *lib)
{
	if (lib == NULL)
		return;

	//tnpu_cache_invalidate_range(lib->vaddr, lib->size);
	tnpu_mem_free(lib->vaddr);
	free(lib);
}

static void tnpu_dl_release_lib(struct tnpu_dl_info *lib)
{
	unsigned int i;

	if (lib == NULL || lib->ref_cnt == 0)
		return;

	lib->ref_cnt--;
	TNPU_DL_PRINT("unload: %s paddr=0x%x ref=%u\n",
			lib->name, lib->paddr, lib->ref_cnt);
	if (lib->ref_cnt != 0)
		return;

	tnpu_list_del(&lib->node);
	for (i = 0; i < lib->need_lib_num; i++)
		tnpu_dl_release_lib(lib->need_lib[i]);
	tnpu_dl_free(lib);
}

unsigned int tnpu_loader_load(struct tnpu_loader *loader,
		const char *name, const void *image)
{
	const unsigned char *raw = image;
	const Elf32_Ehdr *ehdr = (const Elf32_Ehdr *)raw;
	const Elf32_Phdr *phdr;
	struct tnpu_dl_info *lib = NULL;
	unsigned int needed_offsets[TNPU_DL_MAX_DEPS];
	unsigned int load_end = 0;
	unsigned int dynamic_vaddr = 0;
	unsigned int dynamic_size = 0;
	unsigned int strtab_vaddr = 0;
	unsigned int symtab_vaddr = 0;
	unsigned int hash_vaddr = 0;
	unsigned int rela_vaddr = 0;
	unsigned int rela_size = 0;
	unsigned int rela_ent = 0;
	unsigned int needed_count = 0;
	unsigned int name_length;
	unsigned int i;
	int base_load = 0;
	int dynamic_seen = 0;

	name_length = tnpu_dl_strnlen(name, TNPU_DL_NAME_MAX);
	if (name_length == TNPU_DL_NAME_MAX) {
		TNPU_ERR("library name is too long\n");
		return 0;
	}

	lib = tnpu_dl_find_lib(loader, name);
	if (lib != NULL) {
		lib->ref_cnt++;
		TNPU_DL_PRINT("%s already loaded, ref=%u\n", name, lib->ref_cnt);
		return lib->paddr;
	}

	if (memcmp(ehdr->e_ident, ELFMAG, SELFMAG) != 0 ||
			ehdr->e_ident[EI_CLASS] != ELFCLASS32 ||
			ehdr->e_ident[EI_DATA] != ELFDATA2LSB ||
			ehdr->e_type != ET_DYN || ehdr->e_machine != EM_RISCV ||
			ehdr->e_phentsize != sizeof(*phdr) || ehdr->e_phnum == 0) {
		TNPU_ERR("invalid ELF image: %s\n", name);
		return 0;
	}

	phdr = (const Elf32_Phdr *)(raw + ehdr->e_phoff);
	for (i = 0; i < ehdr->e_phnum; i++, phdr++) {
		if (phdr->p_type == PT_LOAD) {
			if (phdr->p_filesz > phdr->p_memsz ||
					phdr->p_vaddr > 0xffffffff - phdr->p_memsz) {
				TNPU_ERR("invalid PT_LOAD: %s\n", name);
				return 0;
			}
			if (phdr->p_vaddr == 0)
				base_load = 1;
			if (phdr->p_vaddr + phdr->p_memsz > load_end)
				load_end = phdr->p_vaddr + phdr->p_memsz;
		} else if (phdr->p_type == PT_DYNAMIC) {
			if (dynamic_seen || phdr->p_filesz == 0 ||
					phdr->p_filesz > phdr->p_memsz ||
					phdr->p_vaddr > 0xffffffff - phdr->p_filesz) {
				TNPU_ERR("invalid PT_DYNAMIC: %s\n", name);
				return 0;
			}
			dynamic_seen = 1;
			dynamic_vaddr = phdr->p_vaddr;
			dynamic_size = phdr->p_filesz;
		}
	}

	if (!base_load || !dynamic_seen || load_end == 0 ||
			dynamic_vaddr > load_end ||
			dynamic_size > load_end - dynamic_vaddr) {
		TNPU_ERR("invalid load layout: %s\n", name);
		return 0;
	}

	lib = calloc(1, sizeof(*lib));
	if (lib == NULL) {
		TNPU_ERR("allocate library state failed: %s\n", name);
		return 0;
	}

	memcpy(lib->name, name, name_length + 1);
	if (load_end > 0xffffffff - (TNPU_PAGE_SIZE - 1U)) {
		TNPU_ERR("invalid library size: %s\n", name);
		goto error;
	}
	lib->size = (load_end + TNPU_PAGE_SIZE - 1U) &
			~(TNPU_PAGE_SIZE - 1U);
	lib->ref_cnt = 1;

	/* p3: TNPU-visible executable memory (CPU pointer + device address). */
	lib->vaddr = tnpu_mem_alloc(lib->size, TNPU_PAGE_SIZE, &lib->paddr);
	if (lib->vaddr == NULL || lib->paddr == 0) {
		TNPU_ERR("allocate 0x%x bytes failed: %s\n", lib->size, name);
		if (lib->vaddr != NULL) {
			tnpu_mem_free(lib->vaddr);
			lib->vaddr = NULL;
		}
		goto error;
	}
	memset(lib->vaddr, 0, lib->size);

	phdr = (const Elf32_Phdr *)(raw + ehdr->e_phoff);
	for (i = 0; i < ehdr->e_phnum; i++, phdr++) {
		if (phdr->p_type == PT_LOAD)
			memcpy((unsigned char *)lib->vaddr + phdr->p_vaddr,
				raw + phdr->p_offset, phdr->p_filesz);
	}

	lib->dyn = (Elf32_Dyn *)((unsigned char *)lib->vaddr +
			dynamic_vaddr);
	for (i = 0; i < dynamic_size / sizeof(Elf32_Dyn); i++) {
		Elf32_Dyn *dyn = &lib->dyn[i];

		if (dyn->d_tag == DT_NULL)
			break;
		switch (dyn->d_tag) {
		case DT_NEEDED:
			if (needed_count == TNPU_DL_MAX_DEPS) {
				TNPU_ERR("too many dependencies: %s\n", name);
				goto error;
			}
			needed_offsets[needed_count++] = dyn->d_un.d_val;
			break;
		case DT_HASH:
			hash_vaddr = dyn->d_un.d_ptr;
			break;
		case DT_STRTAB:
			strtab_vaddr = dyn->d_un.d_ptr;
			break;
		case DT_STRSZ:
			lib->strtab_size = dyn->d_un.d_val;
			break;
		case DT_SYMTAB:
			symtab_vaddr = dyn->d_un.d_ptr;
			break;
		case DT_RELA:
			rela_vaddr = dyn->d_un.d_ptr;
			break;
		case DT_RELASZ:
			rela_size = dyn->d_un.d_val;
			break;
		case DT_RELAENT:
			rela_ent = dyn->d_un.d_val;
			break;
		default:
			break;
		}
	}

	if (dynamic_size % sizeof(Elf32_Dyn) != 0 ||
			i == dynamic_size / sizeof(Elf32_Dyn) || strtab_vaddr == 0 ||
			lib->strtab_size == 0 || symtab_vaddr == 0 ||
			!tnpu_dl_range_valid(strtab_vaddr, lib->strtab_size,
					lib->size) ||
			!tnpu_dl_range_valid(symtab_vaddr, sizeof(Elf32_Sym),
					lib->size)) {
		TNPU_ERR("invalid dynamic tables: %s\n", name);
		goto error;
	}

	lib->strtab = (char *)lib->vaddr + strtab_vaddr;
	lib->symtab = (Elf32_Sym *)((unsigned char *)lib->vaddr +
			symtab_vaddr);
	if (hash_vaddr != 0 && tnpu_dl_range_valid(hash_vaddr, 8,
			lib->size)) {
		lib->sym_num = *(unsigned int *)((unsigned char *)lib->vaddr +
				hash_vaddr + sizeof(unsigned int));
	} else if (ehdr->e_shoff != 0 && ehdr->e_shnum != 0 &&
			ehdr->e_shentsize == sizeof(Elf32_Shdr)) {
		const Elf32_Shdr *shdr = (const Elf32_Shdr *)(raw + ehdr->e_shoff);

		for (i = 0; i < ehdr->e_shnum; i++, shdr++) {
			if (shdr->sh_type == SHT_DYNSYM &&
					shdr->sh_addr == symtab_vaddr &&
					shdr->sh_entsize == sizeof(Elf32_Sym) &&
					shdr->sh_size % shdr->sh_entsize == 0) {
				lib->sym_num = shdr->sh_size / shdr->sh_entsize;
				break;
			}
		}
	}

	if (lib->sym_num == 0 || lib->sym_num >
			(lib->size - symtab_vaddr) / sizeof(Elf32_Sym)) {
		TNPU_ERR("invalid dynamic symbol count: %s\n", name);
		goto error;
	}

	if (rela_size != 0) {
		if ((rela_ent != 0 && rela_ent != sizeof(Elf32_Rela)) ||
				rela_vaddr == 0 || rela_size % sizeof(Elf32_Rela) != 0 ||
				!tnpu_dl_range_valid(rela_vaddr, rela_size, lib->size)) {
			TNPU_ERR("invalid RELA table: %s\n", name);
			goto error;
		}
		lib->rela = (Elf32_Rela *)((unsigned char *)lib->vaddr +
				rela_vaddr);
		lib->rela_num = rela_size / sizeof(Elf32_Rela);
	}

	for (i = 0; i < needed_count; i++) {
		const char *dependency_name;
		unsigned int length;

		if (needed_offsets[i] >= lib->strtab_size) {
			TNPU_ERR("invalid DT_NEEDED index: %s\n", name);
			goto error;
		}
		length = lib->strtab_size - needed_offsets[i];
		dependency_name = lib->strtab + needed_offsets[i];
		if (tnpu_dl_strnlen(dependency_name, length) == length) {
			TNPU_ERR("unterminated DT_NEEDED: %s\n", name);
			goto error;
		}
		lib->need_lib[i] = tnpu_dl_find_lib(loader, dependency_name);
		if (lib->need_lib[i] == NULL) {
			TNPU_ERR("load %s before %s\n", dependency_name, name);
			goto error;
		}
		lib->need_lib_num++;
	}

	for (unsigned int rela_index = 0; rela_index < lib->rela_num;
			rela_index++) {
		Elf32_Rela *rela = &lib->rela[rela_index];
		unsigned int *target;
		Elf32_Sym *sym;
		const char *symbol_name;
		unsigned int address = 0;

		if (!tnpu_dl_range_valid(rela->r_offset, sizeof(*target),
				lib->size)) {
			TNPU_ERR("invalid relocation offset: %s\n", lib->name);
			goto error;
		}

		target = (unsigned int *)((unsigned char *)lib->vaddr +
				rela->r_offset);
		switch (ELF32_R_TYPE(rela->r_info)) {
		case TNPU_R_RISCV_RELATIVE:
			*target = lib->paddr + (unsigned int)rela->r_addend;
			continue;
		case TNPU_R_RISCV_32:
		case TNPU_R_RISCV_JUMP_SLOT:
			break;
		default:
			TNPU_ERR("unsupported relocation %u: %s\n",
					(unsigned int)ELF32_R_TYPE(rela->r_info),
					lib->name);
			goto error;
		}

		if (ELF32_R_SYM(rela->r_info) >= lib->sym_num) {
			TNPU_ERR("invalid relocation symbol: %s\n", lib->name);
			goto error;
		}

		sym = &lib->symtab[ELF32_R_SYM(rela->r_info)];
		symbol_name = tnpu_dl_symbol_name(lib, sym);
		if (symbol_name == NULL) {
			TNPU_ERR("invalid symbol name: %s\n", lib->name);
			goto error;
		}

		if (sym->st_shndx != SHN_UNDEF) {
			if (tnpu_dl_symbol_supported(sym, symbol_name) != 0)
				goto error;
			*target = lib->paddr + sym->st_value;
			continue;
		}

		for (unsigned int dependency_index = 0;
				dependency_index < lib->need_lib_num && address == 0;
				dependency_index++) {
			struct tnpu_dl_info *dependency =
					lib->need_lib[dependency_index];

			for (unsigned int symbol_index = 1;
					symbol_index < dependency->sym_num; symbol_index++) {
				Elf32_Sym *dependency_sym =
						&dependency->symtab[symbol_index];
				const char *dependency_name;

				if (dependency_sym->st_shndx == SHN_UNDEF ||
						dependency_sym->st_value == 0)
					continue;
				dependency_name = tnpu_dl_symbol_name(dependency,
						dependency_sym);
				if (dependency_name == NULL ||
						strcmp(dependency_name, symbol_name) != 0)
					continue;
				if (tnpu_dl_symbol_supported(dependency_sym,
						symbol_name) != 0)
					goto error;
				address = dependency->paddr + dependency_sym->st_value;
				break;
			}
		}

		if (address == 0) {
			TNPU_ERR("unresolved symbol %s: %s\n", symbol_name,
					lib->name);
			goto error;
		}
		*target = address;
	}

	/* P3 owns host cache policy; P2 only owns TNPU-visible memory. */
	//tnpu_cache_sync_for_device(lib->vaddr, lib->size);
	//tnpu_cache_sync_instruction(lib->vaddr, lib->size);

	for (i = 0; i < lib->need_lib_num; i++)
		lib->need_lib[i]->ref_cnt++;

	tnpu_list_init(&lib->node);
	tnpu_list_add_tail(&lib->node, &loader->dl_list);
	TNPU_DL_PRINT("tnpu loaded %s, paddr=0x%x size=0x%x syms=%u relocs=%u deps=%u\n",
			lib->name, lib->paddr, lib->size, lib->sym_num,
			lib->rela_num, lib->need_lib_num);
	return lib->paddr;

error:
	if (lib != NULL) {
		if (lib->vaddr != NULL)
			tnpu_dl_free(lib);
		else
			free(lib);
	}
	return 0;
}

struct tnpu_loader *tnpu_loader_create(void)
{
	struct tnpu_loader *loader;

	loader = calloc(1, sizeof(*loader));
	if (loader == NULL)
		return NULL;
	tnpu_list_init(&loader->dl_list);
	return loader;
}

void tnpu_loader_destroy(struct tnpu_loader *loader)
{
	struct tnpu_dl_info *lib;

	if (loader == NULL)
		return;
	while (!tnpu_list_empty(&loader->dl_list)) {
		lib = TNPU_LIST_ENTRY(loader->dl_list.next,
				struct tnpu_dl_info, node);
		tnpu_list_del(&lib->node);
		tnpu_dl_free(lib);
	}
	free(loader);
}

void tnpu_loader_unload(struct tnpu_loader *loader, unsigned int paddr)
{
	struct tnpu_dl_info *lib;

	if (loader == NULL || paddr == 0)
		return;

	lib = NULL;
	for (struct tnpu_list *node = loader->dl_list.next;
			node != &loader->dl_list; node = node->next) {
		struct tnpu_dl_info *item = TNPU_LIST_ENTRY(node,
				struct tnpu_dl_info, node);

		if (item->paddr == paddr) {
			lib = item;
			break;
		}
	}
	if (lib == NULL)
		TNPU_ERR("library not found: paddr=0x%x\n", paddr);
	else
		tnpu_dl_release_lib(lib);
}
