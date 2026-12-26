/* STUB: btc_spp.c VFS includes; drop when ESP SPP VFS path is ifdef'd out. */
#ifndef ADAPT_ESP_VFS_H
#define ADAPT_ESP_VFS_H

#include <stddef.h>
#include "esp_err.h"

#ifndef _SSIZE_T_DEFINED
typedef int ssize_t;
#define _SSIZE_T_DEFINED
#endif

#define ESP_VFS_FLAG_DEFAULT 0

typedef int esp_vfs_id_t;

typedef struct {
	int flags;
	ssize_t (*write)(int fd, const void *data, size_t size);
	int (*open)(const char *path, int flags, int mode);
	int (*fstat)(int fd, void *st);
	int (*close)(int fd);
	ssize_t (*read)(int fd, void *dst, size_t size);
	int (*fcntl)(int fd, int cmd, int arg);
} esp_vfs_t;

static inline esp_err_t
esp_vfs_register_with_id(const esp_vfs_t *vfs, void *ctx, esp_vfs_id_t *vfs_id)
{
	(void)vfs;
	(void)ctx;
	if (vfs_id != NULL) {
		*vfs_id = 0;
	}
	return ESP_OK;
}

static inline esp_err_t
esp_vfs_unregister_with_id(esp_vfs_id_t vfs_id)
{
	(void)vfs_id;
	return ESP_OK;
}

static inline esp_err_t
esp_vfs_register_fd(esp_vfs_id_t vfs_id, int *fd)
{
	(void)vfs_id;
	if (fd != NULL) {
		*fd = -1;
	}
	return ESP_FAIL;
}

static inline esp_err_t
esp_vfs_unregister_fd(esp_vfs_id_t vfs_id, int fd)
{
	(void)vfs_id;
	(void)fd;
	return ESP_OK;
}

#endif
