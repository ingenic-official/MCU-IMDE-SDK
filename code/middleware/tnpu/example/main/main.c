/* TNPU driver example: init -> load x2 -> submit -> check -> unload -> deinit,
 * printing [TNPU_ADD3] PASS on success. */
#include <malloc.h>
#include <stdio.h>

#include "tnpu_base.h"

#include "libarry_add.h"
#include "libtnpu_c.h"

#define ADD3_LEN         3
#define ADD3_CACHE_LINE  32
#define ADD3_LINE_INTS   (ADD3_CACHE_LINE / (int)sizeof(int))
#define ADD3_BUF_INTS    (3 * ADD3_LINE_INTS)

int main(void)
{
    int *buf = NULL;
    int *a;
    int *b;
    int *c;
    unsigned int nlibc_paddr = 0;
    unsigned int lib_paddr = 0;
    unsigned int task_id = 0;
    int ret = -1;
    int i;

    if (tnpu_init() != 0) {
        printf("[TNPU_ADD3] init failed\n");
        goto out;
    }

    buf = memalign(ADD3_CACHE_LINE, ADD3_BUF_INTS * sizeof(*buf));
    if (buf == NULL) {
        printf("[TNPU_ADD3] allocate buffer failed\n");
        goto out;
    }
    a = buf;
    b = buf + ADD3_LINE_INTS;
    c = buf + 2 * ADD3_LINE_INTS;

    a[0] = 1;
    a[1] = 2;
    a[2] = 3;
    b[0] = 4;
    b[1] = 5;
    b[2] = 6;
    c[0] = 0;
    c[1] = 0;
    c[2] = 0;

    printf("[TNPU_ADD3] a={%d,%d,%d} b={%d,%d,%d}\n",
            a[0], a[1], a[2], b[0], b[1], b[2]);

    nlibc_paddr = tnpu_load("libtnpu_c.so", libtnpu_c_so);
    if (nlibc_paddr == 0) {
        printf("[TNPU_ADD3] load libtnpu_c.so failed\n");
        goto out;
    }

    lib_paddr = tnpu_load("libarry_add.so", libarry_add_so);
    if (lib_paddr == 0) {
        printf("[TNPU_ADD3] load libarry_add.so failed\n");
        goto out;
    }

    if (tnpu_submit(0, lib_paddr + LIBARRY_ADD_ADD_ARRAYS_OFFSET,
            (unsigned int)(unsigned long)a,
            (unsigned int)(unsigned long)b,
            (unsigned int)(unsigned long)c,
            ADD3_LEN, &task_id) != 0) {
        printf("[TNPU_ADD3] submit failed\n");
        goto out;
    }

    printf("[TNPU_ADD3] c={%d,%d,%d}\n", c[0], c[1], c[2]);

    for (i = 0; i < ADD3_LEN; i++) {
        if (c[i] != a[i] + b[i]) {
            printf("[TNPU_ADD3] mismatch at %d: c=%d expect=%d\n",
                    i, c[i], a[i] + b[i]);
            goto out;
        }
    }
    ret = 0;

out:
    if (lib_paddr != 0)
        tnpu_unload(lib_paddr);
    if (nlibc_paddr != 0)
        tnpu_unload(nlibc_paddr);
    free(buf);

    if (ret == 0)
        printf("[TNPU_ADD3] PASS task=%u nlibc=0x%x lib=0x%x\n",
                task_id, nlibc_paddr, lib_paddr);
    else
        printf("[TNPU_ADD3] FAIL\n");

    tnpu_deinit();

    return ret;
}
