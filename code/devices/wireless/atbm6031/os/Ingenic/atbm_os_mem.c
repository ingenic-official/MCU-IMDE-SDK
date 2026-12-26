/**************************************************************************************************************
 * altobeam RTOS wifi hmac source code
 *
 * Copyright (c) 2018, altobeam.inc   All rights reserved.
 *
 *  The source code contains proprietary information of AltoBeam, and shall not be distributed,
 *  copied, reproduced, or disclosed in whole or in part without prior written permission of AltoBeam.
*****************************************************************************************************************/
#include "atbm_hal.h"
#include "atbm_os_mem.h"
void *atbm_wifi_zalloc(unsigned int size)
{
	atbm_void *mem = ATBM_NULL;

	mem = (atbm_void*)atbm_kmalloc(size,0);

	if(mem != ATBM_NULL){
		atbm_memset(mem,0,size);
	}

	return mem;
}

void *atbm_realloc(void *ptr, atbm_size_t size)
{
	if(ptr){
		atbm_kfree(ptr);
	}
	return atbm_kmalloc(size, 0);
}

int atbm_memcmp(atbm_uint8* dest ,atbm_uint8* src,atbm_uint32 Len)
{
	atbm_uint32 i;

	for (i=0;i<Len;i++) {
		if( dest[i] != src[i] ) {
		    if(dest[i] > src[i]) {
		        return 1;
		    } else {
		        return -1;
		    }
	    }
	}
	return 0;
}

void *atbm_memdup(const void *src, atbm_size_t len)
{
    void *mem;

    if (src == ATBM_NULL) {
        return ATBM_NULL;
    }
    mem = atbm_kmalloc((unsigned int)len, 0);
    if (mem != ATBM_NULL) {
        atbm_memcpy(mem, src, (unsigned int)len);
    }
    return mem;
}
