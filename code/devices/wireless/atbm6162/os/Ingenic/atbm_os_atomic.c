/**
 * @file atbm_os_atomic.c
 * @brief ATBM atomic and bit operations — adapted for proj platform.
 */
#include "atbm_os_atomic.h"
#include "os/os.h"

atbm_void atbm_atomic_set(atbm_atomic_t *at, int val)
{
    os_enter_critical();
    at->val = val;
    os_exit_critical();
}

int atbm_atomic_read(atbm_atomic_t *at)
{
    int val;
    os_enter_critical();
    val = at->val;
    os_exit_critical();
    return val;
}

int atbm_atomic_add_return(int val, atbm_atomic_t *at)
{
    int tmp;
    os_enter_critical();
    at->val += val;
    tmp = at->val;
    os_exit_critical();
    return tmp;
}

int atbm_atomic_xchg(atbm_atomic_t *v, int val)
{
    int tmp;
    os_enter_critical();
    tmp = v->val;
    v->val = val;
    os_exit_critical();
    return tmp;
}

int atbm_set_bit(int nr, atbm_uint32 *addr)
{
    int mask, retval;
    os_enter_critical();
    addr += nr >> 5;
    mask = 1 << (nr & 0x1f);
    retval = (mask & *addr) != 0;
    *addr |= mask;
    os_exit_critical();
    return retval;
}

int atbm_clear_bit(int nr, atbm_uint32 *addr)
{
    int mask, retval;
    os_enter_critical();
    addr += nr >> 5;
    mask = 1 << (nr & 0x1f);
    retval = (mask & *addr) != 0;
    *addr &= ~mask;
    os_exit_critical();
    return retval;
}

int atbm_test_bit(int nr, atbm_uint32 *addr)
{
    int mask;
    addr += nr >> 5;
    mask = 1 << (nr & 0x1f);
    return ((mask & *addr) != 0);
}

int atbm_find_first_zero_bit(atbm_uint32 *addr, int size)
{
    int i;
    for (i = 0; i < size; i++) {
        if (atbm_test_bit(i, addr) == 0) {
            return i;
        }
    }
    return -1;
}
