/* STUB: ESP-IDF heap_caps 契约头.
 * AIC 平台无 SPIRAM/独立能力堆, 统一退化为标准 malloc/free 族实现,
 * 使栈源码 (osi/allocator.h 等) 零改动。CPU 端 heap_caps 语义由平台 malloc 承担。 */
#ifndef AIC_BTM_ESP_HEAP_CAPS_H
#define AIC_BTM_ESP_HEAP_CAPS_H

#include <stdlib.h>

#define MALLOC_CAP_DEFAULT		(1 << 0)
#define MALLOC_CAP_INTERNAL		(1 << 1)
#define MALLOC_CAP_SPIRAM		(1 << 2)
#define MALLOC_CAP_8BIT			(1 << 3)
#define MALLOC_CAP_32BIT		(1 << 4)
#define MALLOC_CAP_DMA			(1 << 5)

#define heap_caps_malloc(size, caps)			malloc(size)
#define heap_caps_calloc(n, size, caps)			calloc((n), (size))
#define heap_caps_realloc(ptr, size, caps)		realloc((ptr), (size))
#define heap_caps_free(ptr)				free(ptr)

/* ESP-IDF 的 *_prefer 变体: 按优先级尝试多个 caps 集, 本平台全部等价 malloc */
#define heap_caps_malloc_prefer(size, num, ...)		malloc(size)
#define heap_caps_calloc_prefer(n, size, num, ...)	calloc((n), (size))

#define heap_caps_get_free_size(caps)			0
#define heap_caps_get_largest_free_block(caps)		0

#endif /* AIC_BTM_ESP_HEAP_CAPS_H */
