/**************************************************************************************************************
 * altobeam RTOS wifi hmac source code
 *
 * Copyright (c) 2018, altobeam.inc   All rights reserved.
 *
 *  The source code contains proprietary information of AltoBeam, and shall not be distributed,
 *  copied, reproduced, or disclosed in whole or in part without prior written permission of AltoBeam.
*****************************************************************************************************************/


#ifndef ATBM_OS_MEM_H
#define ATBM_OS_MEM_H
#include "atbm_type.h"
#include <stdlib.h>
#include <memory.h>
extern void *atbm_wifi_zalloc(unsigned int size);
extern void *atbm_realloc(void *ptr, atbm_size_t size);

#define atbm_kmalloc(x,y)   malloc(x)
#define atbm_kzalloc(x,y)   atbm_wifi_zalloc(x)
#define atbm_kfree          free
#define atbm_memcpy         memcpy
#define atbm_memset         memset
#define atbm_memmove  		memmove

int atbm_memcmp(atbm_uint8* dest ,atbm_uint8* src,atbm_uint32 Len);
void *atbm_memdup(const void *src, atbm_size_t len);

static inline void * atbm_realloc_array(void *ptr, size_t nmemb, size_t size)
{
	if (size && nmemb > (~(size_t) 0) / size)
		return NULL;
	return atbm_realloc(ptr, nmemb * size);
}
static inline void * atbm_calloc(size_t count, size_t size)
{
    void *ptr;
    size_t total_size;

    total_size = count * size;
    ptr = malloc(total_size);
    if (ptr != NULL)
    {
        memset(ptr, 0, total_size);
    }
    return ptr;
}

#endif /* ATBM_OS_MEM_H */
