#include "hal_v0_boot.h"
#include "hal_v0_core.h"
#include "hal_v0_pma.h"

#include "im_config.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "im_cache.h"
#include "im_time.h"
#include "ll_v0.h"

#if defined(CONFIG_DRIVER_PM)
#include "hal_aon.h"
#endif

#define V0_BOOT_PMA_REGION_CACHED_NAPOT    0U
#define V0_BOOT_PMA_REGION_CACHED_HEAD     1U
#define V0_BOOT_PMA_REGION_UNCACHE         2U
#define V0_BOOT_PMA_REGION_CACHED_TAIL     3U
#define V0_BOOT_PMA_REGION_IO              4U
#define V0_BOOT_PMA_REGION_CACHED_HIGH     5U
#define V0_BOOT_PMA_NULL_GUARD_END         (4UL * 1024UL)
#define V0_BOOT_PMA_NAPOT_END              (8UL * 1024UL)
#define V0_BOOT_PMA_CACHE_END              (256UL * 1024UL * 1024UL)
#define V0_BOOT_PMA_IO_END                 (512UL * 1024UL * 1024UL)
#define V0_BOOT_PMA_ACCESSIBLE_END         0x80000000UL
#define V0_BOOT_PMA_FIRST_UNUSED_REGION    6U
#define V0_BOOT_PMA_REGION_COUNT           8U

extern const uint8_t g_g32s10_v0_image_start[];
extern const uint8_t g_g32s10_v0_image_end[];

#define V0_BOOT_IMAGE_TAG_LEPT    0x4C455054U

typedef struct {
    uint32_t code;
    uint32_t tag;
    uint32_t img_start;
    uint32_t entry;
    uint32_t img_end;
    uint32_t version;
    uint32_t data_from_host;
    uint32_t data_to_host;
    uint32_t uncache_addr;
    uint32_t uncache_size;
} v0_boot_image_header_t;

static const v0_boot_image_header_t *v0_boot_get_embedded_header(size_t *image_size_out)
{
    const v0_boot_image_header_t *header;
    size_t image_size;

    image_size = (size_t)(g_g32s10_v0_image_end - g_g32s10_v0_image_start);
    if (image_size_out != NULL) {
        *image_size_out = image_size;
    }
    if (image_size < sizeof(*header)) {
        return NULL;
    }

    header = (const v0_boot_image_header_t *)g_g32s10_v0_image_start;
    if (header->tag != V0_BOOT_IMAGE_TAG_LEPT) {
        return NULL;
    }

    return header;
}

/*
 * Layout of an embedded V0 image, detected from the image header itself: an
 * SRAM-only image deliberately leaves uncache_addr/size at 0 (pure SRAM PMA
 * layout, see startup/v0/startup.S), while an in-memory image describes a real
 * uncache window. Detecting it here keeps the V1 side free of any Kconfig that
 * would have to be kept in sync with the V0 build.
 */
static bool v0_boot_image_is_sram_only(const v0_boot_image_header_t *header)
{
    return (header->uncache_addr == 0U) && (header->uncache_size == 0U);
}

static error_code_t v0_boot_validate_marker(const v0_boot_image_header_t *header)
{
    uintptr_t marker_addr;
    const uintptr_t marker_size = HAL_IPC_REGS_MARKER_WORD_COUNT * sizeof(uint32_t);
    uintptr_t marker_end;
    uintptr_t uncache_addr;
    uintptr_t uncache_end;

    if ((header == NULL) || (header->data_to_host == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    marker_addr = (uintptr_t)header->data_to_host;

    /* SRAM-only images do not use the uncache window for the boot handshake. */
    if (v0_boot_image_is_sram_only(header)) {
        if ((marker_addr % sizeof(uint32_t)) != 0U) {
            return IM_ERR_INVALID_PARAM;
        }
        return IM_OK;
    }

    if ((header->uncache_addr == 0U) ||
        (header->uncache_size < marker_size)) {
        return IM_ERR_INVALID_PARAM;
    }

    uncache_addr = (uintptr_t)header->uncache_addr;
    marker_end = marker_addr + marker_size;
    uncache_end = uncache_addr + (uintptr_t)header->uncache_size;

    if ((marker_end <= marker_addr) || (uncache_end <= uncache_addr) ||
        ((marker_addr % sizeof(uint32_t)) != 0U) ||
        (marker_addr < uncache_addr) || (marker_end > uncache_end)) {
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

static error_code_t v0_boot_validate_header(const v0_boot_image_header_t *header,
                                            size_t image_size_bytes,
                                            size_t *copy_size_bytes_out)
{
    size_t copy_size_bytes;

    if ((header == NULL) || (copy_size_bytes_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    if ((header->img_start == 0U) || (header->entry == 0U) ||
        (header->img_end <= header->img_start)) {
        return IM_ERR_INVALID_PARAM;
    }

    copy_size_bytes = (size_t)(header->img_end - header->img_start);
    if ((copy_size_bytes == 0U) || (copy_size_bytes > image_size_bytes)) {
        return IM_ERR_INVALID_PARAM;
    }

    if (v0_boot_validate_marker(header) != IM_OK) {
        return IM_ERR_INVALID_PARAM;
    }

    *copy_size_bytes_out = copy_size_bytes;
    return IM_OK;
}

static void v0_boot_copy_image(uintptr_t destination,
                               const uint8_t *source,
                               size_t size_bytes)
{
    uint8_t *dst = (uint8_t *)destination;
    size_t index;

    for (index = 0U; index < size_bytes; index++) {
        dst[index] = source[index];
    }

    sys_cache_data_clean_by_addr(dst, size_bytes);
}

static volatile uint32_t *v0_boot_get_marker_words(uintptr_t marker_addr)
{
    return (volatile uint32_t *)marker_addr;
}

static void v0_boot_clear_marker(uintptr_t marker_addr)
{
    volatile uint32_t *marker = v0_boot_get_marker_words(marker_addr);

    marker[HAL_IPC_REGS_MARKER_INDEX_MAGIC] = 0U;
    marker[HAL_IPC_REGS_MARKER_INDEX_STATE] = 0U;
    marker[HAL_IPC_REGS_MARKER_INDEX_HEARTBEAT] = 0U;
    sys_cache_data_clean_invalidate_by_addr((const void *)marker_addr,
                                           HAL_IPC_REGS_MARKER_WORD_COUNT * sizeof(uint32_t));
}

static void v0_boot_configure_default_pma(uintptr_t uncache_addr, size_t uncache_size_bytes)
{
    uintptr_t uncache_end = uncache_addr + (uintptr_t)uncache_size_bytes;
    uint32_t region;

    (void)hal_v0_pma_set_region_napot(V0_BOOT_PMA_REGION_CACHED_NAPOT,
                                      V0_BOOT_PMA_NULL_GUARD_END,
                                      V0_BOOT_PMA_NAPOT_END - V0_BOOT_PMA_NULL_GUARD_END,
                                      true);

    if (uncache_size_bytes != 0U) {
        (void)hal_v0_pma_set_region(V0_BOOT_PMA_REGION_CACHED_HEAD,
                                    uncache_addr,
                                    true);
        (void)hal_v0_pma_set_region(V0_BOOT_PMA_REGION_UNCACHE,
                                    uncache_end,
                                    false);
    } else {
        (void)hal_v0_pma_clear_region(V0_BOOT_PMA_REGION_CACHED_HEAD);
        (void)hal_v0_pma_clear_region(V0_BOOT_PMA_REGION_UNCACHE);
    }

    (void)hal_v0_pma_set_region(V0_BOOT_PMA_REGION_CACHED_TAIL,
                                V0_BOOT_PMA_CACHE_END,
                                true);
    (void)hal_v0_pma_set_region(V0_BOOT_PMA_REGION_IO,
                                V0_BOOT_PMA_IO_END,
                                false);
    /* SRAM-only leaves the high cached region disabled (see the uncache branch
     * above: both fields are 0 for such an image). */
    if ((uncache_addr == 0U) && (uncache_size_bytes == 0U)) {
        (void)hal_v0_pma_clear_region(V0_BOOT_PMA_REGION_CACHED_HIGH);
    } else {
        (void)hal_v0_pma_set_region(V0_BOOT_PMA_REGION_CACHED_HIGH,
                                    V0_BOOT_PMA_ACCESSIBLE_END,
                                    true);
    }

    for (region = V0_BOOT_PMA_FIRST_UNUSED_REGION;
         region < V0_BOOT_PMA_REGION_COUNT;
         region++) {
        (void)hal_v0_pma_clear_region(region);
    }
}

static void v0_boot_clear_host_mailbox(void)
{
    v0_regs_t *regs = V0_CCU;

    ll_v0_mailbox_set_from_host(regs, 0U);
    ll_v0_fence();
    ll_v0_mailbox_set_to_host(regs, 0U);
    ll_v0_fence();
}

static void v0_boot_configure_release_mode(void)
{
    v0_regs_t *regs = V0_CCU;
    ll_v0_boot_enable_bus(regs);
    ll_v0_fence();
    ll_v0_boot_enable_ccu_irq(regs);
    ll_v0_fence();
}

static error_code_t v0_boot_release_core(const v0_boot_image_header_t *header)
{
    v0_regs_t *regs = V0_CCU;
    error_code_t ret;

    v0_boot_clear_host_mailbox();
    ll_v0_boot_set_entry(regs, header->entry);
    v0_boot_configure_release_mode();

    /* PMA must be valid before reset is released and V0 starts fetching. */
    v0_boot_configure_default_pma((uintptr_t)header->uncache_addr,
                                  (size_t)header->uncache_size);
    ll_v0_fence();

    ret = hal_v0_core_start();
    if (ret != IM_OK) {
        return ret;
    }

    ll_v0_mailbox_set_from_host(regs, header->entry);
    ll_v0_fence();
    return IM_OK;
}

static error_code_t v0_boot_wait_marker(uint32_t timeout_ms, hal_v0_boot_status_t *status_out)
{
    hal_v0_boot_status_t status = {0};
    uint32_t start_ms;
    error_code_t ret;

    if (timeout_ms == 0U) {
        if (status_out != NULL) {
            return hal_v0_boot_get_status(status_out);
        }
        return IM_OK;
    }

    start_ms = sys_time_get_ms();
    do {
        ret = hal_v0_boot_get_status(&status);
        if (ret != IM_OK) {
            return ret;
        }
        if ((status.magic == HAL_IPC_REGS_MARKER_MAGIC) &&
            (status.state == HAL_IPC_REGS_MARKER_STATE_REACHED)) {
            if (status_out != NULL) {
                *status_out = status;
            }
            return IM_OK;
        }
    } while ((uint32_t)(sys_time_get_ms() - start_ms) < timeout_ms);

    if (status_out != NULL) {
        *status_out = status;
    }
    return IM_ERR_TIMEOUT;
}

#if defined(CONFIG_DRIVER_PM)
static bool v0_boot_is_deep_or_hibernate_wake(void)
{
    uint32_t flag;

    flag = hal_aon_get_flag();
    return hal_aon_flag_is_mode(flag, HAL_AON_MODE_DEEP) ||
           hal_aon_flag_is_mode(flag, HAL_AON_MODE_HIBERNATE);
}
#endif

error_code_t hal_v0_boot_get_status(hal_v0_boot_status_t *status_out)
{
    const v0_boot_image_header_t *header;
    volatile uint32_t *marker;
    size_t image_size_bytes;
    size_t copy_size_bytes;
    error_code_t ret;

    if (status_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    header = v0_boot_get_embedded_header(&image_size_bytes);
    ret = v0_boot_validate_header(header,
                                  image_size_bytes,
                                  &copy_size_bytes);
    if (ret != IM_OK) {
        return ret;
    }

    marker = v0_boot_get_marker_words((uintptr_t)header->data_to_host);
    sys_cache_data_invalidate_by_addr((const void *)marker,
                                     HAL_IPC_REGS_MARKER_WORD_COUNT * sizeof(uint32_t));

    status_out->marker_addr = (uintptr_t)marker;
    status_out->magic = marker[HAL_IPC_REGS_MARKER_INDEX_MAGIC];
    status_out->state = marker[HAL_IPC_REGS_MARKER_INDEX_STATE];
    status_out->heartbeat = marker[HAL_IPC_REGS_MARKER_INDEX_HEARTBEAT];
    return IM_OK;
}

error_code_t hal_v0_boot_start_embedded(uint32_t timeout_ms, hal_v0_boot_status_t *status_out)
{
    const v0_boot_image_header_t *header;
    size_t image_size_bytes;
    size_t copy_size_bytes = 0U;
    error_code_t ret;

#if defined(CONFIG_DRIVER_PM)
    /* Deep/Hibernate wake is a V1 cold-start path while V0 remains alive.
     * Sample the BootROM-retained mode before touching the embedded image or
     * its marker: those addresses may not be usable at the earliest wake
     * point, and no V0 image operation is needed on this path. */
    if (v0_boot_is_deep_or_hibernate_wake()) {
        if (status_out != NULL) {
            status_out->marker_addr = 0U;
            status_out->magic = 0U;
            status_out->state = 0U;
            status_out->heartbeat = 0U;
        }
        return hal_aon_set_mode(HAL_AON_MODE_ACTIVE,
                                HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);
    }
#endif

    header = v0_boot_get_embedded_header(&image_size_bytes);
    ret = v0_boot_validate_header(header, image_size_bytes, &copy_size_bytes);
    if (ret != IM_OK) {
        return ret;
    }

    v0_regs_t *regs = V0_CCU;

    ll_v0_boot_hold_reset(regs);
    ll_v0_fence();
    sys_time_delay_us(10U);
    v0_boot_copy_image((uintptr_t)header->img_start,
                       g_g32s10_v0_image_start,
                       copy_size_bytes);
    v0_boot_clear_marker((uintptr_t)header->data_to_host);
    ret = v0_boot_release_core(header);
    if (ret != IM_OK) {
        return ret;
    }

    ret = v0_boot_wait_marker(timeout_ms, status_out);
    if (ret != IM_OK) {
        return ret;
    }

#if defined(CONFIG_DRIVER_PM)
    /* A cold V0 start consumes any stale Deep/Hibernate wake indication. */
    ret = hal_aon_set_mode(HAL_AON_MODE_ACTIVE,
                           HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);
    if (ret != IM_OK) {
        return ret;
    }
#endif

    return IM_OK;
}

error_code_t hal_v0_boot_stop(void)
{
    return hal_v0_core_stop();
}
