#ifndef TNPU_LOADER_H
#define TNPU_LOADER_H

struct tnpu_loader;

struct tnpu_loader *tnpu_loader_create(void);
void tnpu_loader_destroy(struct tnpu_loader *loader);

/* The caller holds the service lock while using the loader. */
unsigned int tnpu_loader_load(struct tnpu_loader *loader,
		const char *name, const void *image);
void tnpu_loader_unload(struct tnpu_loader *loader, unsigned int paddr);

#endif /* TNPU_LOADER_H */
