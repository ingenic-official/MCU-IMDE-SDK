/******************************************************************************
 *
 *  Copyright (C) 2014 Google, Inc.
 *
 *  Licensed under the Apache License, Version 2.0 (the "License");
 *  you may not use this file except in compliance with the License.
 *  You may obtain a copy of the License at:
 *
 *  http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Unless required by applicable law or agreed to in writing, software
 *  distributed under the License is distributed on an "AS IS" BASIS,
 *  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *  See the License for the specific language governing permissions and
 *  limitations under the License.
 *
 *  Ported to RTOS (adapt/osi); API compatible with ESP-IDF osi.
 *
 ******************************************************************************/

#ifndef _ALLOCATOR_H_
#define _ALLOCATOR_H_

#include <stddef.h>
#include "bt_common.h"

char *osi_strdup(const char *str);

void *osi_malloc_func(size_t size);
void *osi_calloc_func(size_t size);
void osi_free_func(void *ptr);

/* [BUGFIX] (共性回流): 所有 OSI 内存操作统一经过 AIC RTOS 适配边界,
 * 避免 CONFIG_RTOS_RESLIST 下分配与释放绕过资源跟踪。 */
#define osi_malloc_base(size) osi_malloc_func((size))
#define osi_calloc_base(size) osi_calloc_func((size))
#define osi_malloc(size)      osi_malloc_func((size))
#define osi_calloc(size)      osi_calloc_func((size))
#define osi_free(p)           osi_free_func((p))

#define FREE_AND_RESET(a)   \
do {                        \
    if (a) {                \
        osi_free(a);        \
        a = NULL;           \
    }                       \
} while (0)

#endif
