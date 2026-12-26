#include <string.h>
#include "bt_common.h"
#include "osi/allocator.h"
#include "rtos_port.h"

char * osi_strdup(const char *str)
{
	size_t size = strlen(str) + 1;
	char *new_string = (char *)osi_calloc(size);

	if (new_string == NULL) {
		return NULL;
	}
	memcpy(new_string, str, size);
	return new_string;
}

void * osi_malloc_func(size_t size)
{
	/* [BUGFIX] (共性回流): BLUEDROID 允许零长度属性分配; 部分 RTOS heap
	 * 对 malloc(0) 返回 NULL 并触发 malloc-failed 致命路径。仅在 OSI 边界
	 * 对齐 ESP 分配语义, 避免修改平台全局 malloc 行为。 */
	if (size == 0) {
		size = sizeof(void *);
	}
	return aicwf_rtos_malloc((uint32_t)size);
}

void * osi_calloc_func(size_t size)
{
	if (size == 0) {
		size = sizeof(void *);
	}
	return aicwf_rtos_calloc(1, (uint32_t)size);
}

void osi_free_func(void *ptr)
{
	aicwf_rtos_free(ptr);
}
