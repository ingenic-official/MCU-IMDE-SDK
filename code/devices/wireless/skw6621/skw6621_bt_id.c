/**
 * @file skw6621_bt_id.c
 * @brief Derive a stable per-chip Bluetooth identity from EFUSE CHIP_ID.
 */
#include "skw6621_bt_id.h"

#include <stdio.h>
#include <string.h>

#include "im_config.h"
#include "im_log.h"
#include "os/mutex.h"
#if defined(CONFIG_DRIVER_EFUSE)
#include "hal_cpm.h"
#include "hal_efuse.h"
#endif

#define SKW6621_BT_ID_CHIP_ID_SIZE 12U
#define SKW6621_BT_ID_ADDR_SIZE    6U
/* "AA:BB:CC:DD:EE:FF" plus the NUL terminator. */
#define SKW6621_BT_ID_STRING_SIZE  18U

static uint8_t s_chip_id[SKW6621_BT_ID_CHIP_ID_SIZE];
static uint8_t s_public_display[SKW6621_BT_ID_ADDR_SIZE];
static uint8_t s_public_hci[SKW6621_BT_ID_ADDR_SIZE];
static uint8_t s_le_random[SKW6621_BT_ID_ADDR_SIZE];
static error_code_t s_load_result;
static int s_loaded; /* 1 = derived, -1 = failed, 0 = not tried */
static struct mutex s_lock;
static int s_lock_ready;

void skw6621_bt_id_init(void)
{
    if (s_lock_ready) {
        return;
    }
    os_mutex_init(&s_lock);
    s_lock_ready = 1;
}

#if defined(CONFIG_DRIVER_EFUSE)
static error_code_t skw6621_bt_id_chip_id_read(void)
{
    hal_efuse_handle_t handle;
    bool gate_was_enabled = false;
    uint32_t rate_hz = 0U;
    error_code_t ret;
    error_code_t cleanup_ret;

    memset(&handle, 0, sizeof(handle));

    ret = hal_cpm_clk_is_enabled(HAL_CPM_ID_GATE_EFUSE, &gate_was_enabled);
    if (ret != IM_OK) {
        return ret;
    }
    if (!gate_was_enabled) {
        ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_EFUSE);
        if (ret != IM_OK) {
            return ret;
        }
    }

    ret = hal_efuse_handle_init(&handle, hal_efuse_get_instance(), NULL);
    if (ret == IM_OK) {
        ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_H2CLK, &rate_hz);
    }
    if ((ret == IM_OK) && (rate_hz == 0U)) {
        ret = IM_ERR_NOT_READY;
    }
    if (ret == IM_OK) {
        ret = hal_efuse_set_timing(&handle, rate_hz);
    }
    if (ret == IM_OK) {
        ret = hal_efuse_read_segment(&handle, HAL_EFUSE_SEGMENT_CHIP_ID,
                                     s_chip_id, sizeof(s_chip_id));
    }

    if (handle.is_initialized) {
        cleanup_ret = hal_efuse_handle_deinit(&handle);
        if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
            ret = cleanup_ret;
        }
    }
    if (!gate_was_enabled) {
        cleanup_ret = hal_cpm_clk_disable(HAL_CPM_ID_GATE_EFUSE);
        if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
            ret = cleanup_ret;
        }
    }
    return ret;
}
#else
static error_code_t skw6621_bt_id_chip_id_read(void)
{
    return IM_ERR_UNSUPPORTED;
}
#endif /* CONFIG_DRIVER_EFUSE */

/* Fill the HCI-order, display-order and LE random forms from
 * s_public_display[]. */
static error_code_t skw6621_bt_id_derive_addresses(void)
{
    unsigned int i;

    /* display[0] may be forced non-zero by a mask; if the rest is zero the
     * source carries no identity and every chip would derive the same
     * address. */
    if ((s_public_display[1] | s_public_display[2] | s_public_display[3] |
         s_public_display[4] | s_public_display[5]) == 0U) {
        return IM_ERR_NOT_READY;
    }

    for (i = 0U; i < SKW6621_BT_ID_ADDR_SIZE; i++) {
        /* bd_addr_t is printed MSB-first; the driver load config wants the
         * HCI byte order (addr[0] = lowest byte). */
        s_public_hci[SKW6621_BT_ID_ADDR_SIZE - 1U - i] = s_public_display[i];
        s_le_random[i] = s_public_display[i];
    }
    /* Static random address: top two bits of the most significant byte set.
     * The low 46 bits keep the derived value, so chips stay distinguishable. */
    s_le_random[0] |= 0xC0U;
    return IM_OK;
}

static error_code_t skw6621_bt_id_derive(void)
{
    unsigned int i;
    int all_zero = 1;

    for (i = 0U; i < SKW6621_BT_ID_CHIP_ID_SIZE; i++) {
        if (s_chip_id[i] != 0U) {
            all_zero = 0;
            break;
        }
    }
    if (all_zero) {
        return IM_ERR_NOT_READY;
    }

    /* Same CHIP_ID bytes the Ethernet adapter uses for its MAC; the other
     * bytes are fixed fields and would make addresses collide across chips. */
    s_public_display[0] = (uint8_t)((s_chip_id[2] & 0xFEU) | 0x02U);
    s_public_display[1] = s_chip_id[3];
    s_public_display[2] = s_chip_id[8];
    s_public_display[3] = s_chip_id[9];
    s_public_display[4] = s_chip_id[10];
    s_public_display[5] = s_chip_id[11];

    return skw6621_bt_id_derive_addresses();
}

/* Caller holds s_lock. */
static error_code_t skw6621_bt_id_load_locked(void)
{
    error_code_t ret;

    if (s_loaded > 0) {
        return IM_OK;
    }
    if (s_loaded < 0) {
        return s_load_result;
    }

    ret = skw6621_bt_id_chip_id_read();
    if (ret == IM_OK) {
        ret = skw6621_bt_id_derive();
    }
    s_load_result = ret;
    s_loaded = (ret == IM_OK) ? 1 : -1;
    if (ret != IM_OK) {
        IM_LOGW("[skw6621] BT identity unavailable, chip id read failed (%d)",
                (int)ret);
    }
    return ret;
}

const uint8_t *skw6621_bt_id_get_public_addr(void)
{
    const uint8_t *addr;

    if (!s_lock_ready) {
        return NULL;
    }

    os_mutex_lock(&s_lock);
    addr = (skw6621_bt_id_load_locked() == IM_OK) ? s_public_hci : NULL;
    os_mutex_unlock(&s_lock);
    return addr;
}

void skw6621_bt_id_use_controller_addr(const uint8_t display_addr[SKW6621_BT_ID_ADDR_SIZE])
{
    if ((display_addr == NULL) || !s_lock_ready) {
        return;
    }

    os_mutex_lock(&s_lock);
    if (s_loaded == 0) {
        (void)skw6621_bt_id_load_locked();
    }
    /* EFUSE already provided an identity: the controller address is the one we
     * wrote, so there is nothing to substitute. */
    if (s_loaded > 0) {
        os_mutex_unlock(&s_lock);
        return;
    }

    memcpy(s_public_display, display_addr, SKW6621_BT_ID_ADDR_SIZE);
    if (skw6621_bt_id_derive_addresses() == IM_OK) {
        s_load_result = IM_OK;
        s_loaded = 1;
    }
    os_mutex_unlock(&s_lock);
}

const uint8_t *skw6621_bt_id_get_le_random_addr(void)
{
    const uint8_t *addr;

    if (!s_lock_ready) {
        return NULL;
    }

    os_mutex_lock(&s_lock);
    addr = (skw6621_bt_id_load_locked() == IM_OK) ? s_le_random : NULL;
    os_mutex_unlock(&s_lock);
    return addr;
}

error_code_t skw6621_bt_id_get_public_string(char *public_string_out, size_t size)
{
    error_code_t ret;
    int written;

    if ((public_string_out == NULL) || (size < SKW6621_BT_ID_STRING_SIZE)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!s_lock_ready) {
        return IM_ERR_NOT_READY;
    }

    os_mutex_lock(&s_lock);
    ret = skw6621_bt_id_load_locked();
    if (ret == IM_OK) {
        written = snprintf(public_string_out, size, "%02X:%02X:%02X:%02X:%02X:%02X",
                           s_public_display[0], s_public_display[1],
                           s_public_display[2], s_public_display[3],
                           s_public_display[4], s_public_display[5]);
        if ((written < 0) || ((size_t)written >= size)) {
            ret = IM_ERR_INVALID_PARAM;
        }
    }
    os_mutex_unlock(&s_lock);
    return ret;
}
