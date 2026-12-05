#include "hal_v0_pma.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ll_v0.h"

static inline bool hal_v0_pma_index_valid(uint32_t index)
{
    return index < HAL_V0_PMA_REGION_COUNT;
}

static inline bool hal_v0_pma_size_is_power_of_two(size_t size_bytes)
{
    return (size_bytes != 0U) && ((size_bytes & (size_bytes - 1U)) == 0U);
}

static inline bool hal_v0_pma_addr_is_granule_aligned(uintptr_t addr)
{
    return (addr & ((uintptr_t)HAL_V0_PMA_MIN_REGION_SIZE_BYTES - 1U)) == 0U;
}

static inline bool hal_v0_pma_napot_params_valid(uintptr_t start, size_t size_bytes)
{
    uintptr_t size = (uintptr_t)size_bytes;

    if ((size_bytes < HAL_V0_PMA_MIN_REGION_SIZE_BYTES) ||
        !hal_v0_pma_size_is_power_of_two(size_bytes)) {
        return false;
    }

    if ((start & (size - 1U)) != 0U) {
        return false;
    }

    return (start + size) > start;
}

static inline uintptr_t hal_v0_pma_decode_tor_end(uint32_t addr_value)
{
    return (uintptr_t)addr_value << 2U;
}

static inline bool hal_v0_pma_cfg_is_cached(uint32_t cfg_value)
{
    return (cfg_value & V0_PMA_CFG_C_MASK) != 0U;
}

error_code_t hal_v0_pma_init(void)
{
    uint32_t i;
    v0_regs_t *regs = V0_CCU;

    for (i = 0U; i < HAL_V0_PMA_REGION_COUNT; i++) {
        ll_v0_boot_set_pma_addr(regs, i, 0U);
        ll_v0_boot_set_pma_cfg(regs, i, 0U);
    }

    return IM_OK;
}

error_code_t hal_v0_pma_set_region_full(const hal_v0_pma_region_config_t *config)
{
    uint32_t addr_value;
    uint32_t cfg_value;
    v0_regs_t *regs = V0_CCU;

    if ((config == NULL) || !hal_v0_pma_index_valid(config->index) ||
        !hal_v0_pma_addr_is_granule_aligned(config->end)) {
        return IM_ERR_INVALID_PARAM;
    }

    addr_value = ll_v0_pma_encode_tor_addr(config->end);
    cfg_value = ll_v0_pma_encode_tor_cfg(config->readable,
                                         config->writable,
                                         config->executable,
                                         config->cached);

    ll_v0_boot_set_pma_cfg(regs, config->index, 0U);
    ll_v0_boot_set_pma_addr(regs, config->index, addr_value);
    ll_v0_boot_set_pma_cfg(regs, config->index, cfg_value);

    return IM_OK;
}

error_code_t hal_v0_pma_set_region(uint32_t index, uintptr_t end, bool cached)
{
    const hal_v0_pma_region_config_t config = {
        .index = index,
        .end = end,
        .readable = true,
        .writable = true,
        .executable = true,
        .cached = cached,
    };

    return hal_v0_pma_set_region_full(&config);
}

error_code_t hal_v0_pma_set_region_napot_full(const hal_v0_pma_napot_config_t *config)
{
    uint32_t addr_value;
    uint32_t cfg_value;
    v0_regs_t *regs = V0_CCU;

    if ((config == NULL) || !hal_v0_pma_index_valid(config->index) ||
        !hal_v0_pma_napot_params_valid(config->start, config->size_bytes)) {
        return IM_ERR_INVALID_PARAM;
    }

    addr_value = ll_v0_pma_encode_napot_addr(config->start,
                                             config->size_bytes);
    cfg_value = ll_v0_pma_encode_napot_cfg(config->readable,
                                           config->writable,
                                           config->executable,
                                           config->cached);

    ll_v0_boot_set_pma_cfg(regs, config->index, 0U);
    ll_v0_boot_set_pma_addr(regs, config->index, addr_value);
    ll_v0_boot_set_pma_cfg(regs, config->index, cfg_value);

    return IM_OK;
}

error_code_t hal_v0_pma_set_region_napot(uint32_t index,
                                         uintptr_t start,
                                         size_t size_bytes,
                                         bool cached)
{
    const hal_v0_pma_napot_config_t config = {
        .index = index,
        .start = start,
        .size_bytes = size_bytes,
        .readable = true,
        .writable = true,
        .executable = true,
        .cached = cached,
    };

    return hal_v0_pma_set_region_napot_full(&config);
}

error_code_t hal_v0_pma_clear_region(uint32_t index)
{
    if (!hal_v0_pma_index_valid(index)) {
        return IM_ERR_INVALID_PARAM;
    }

    v0_regs_t *regs = V0_CCU;

    ll_v0_boot_set_pma_cfg(regs, index, 0U);
    ll_v0_boot_set_pma_addr(regs, index, 0U);

    return IM_OK;
}

error_code_t hal_v0_pma_get_region(uint32_t index,
                                   uintptr_t *end_out,
                                   bool *cached_out)
{
    uint32_t addr_value;
    uint32_t cfg_value;

    if (!hal_v0_pma_index_valid(index)) {
        return IM_ERR_INVALID_PARAM;
    }

    v0_regs_t *regs = V0_CCU;

    addr_value = ll_v0_pma_get_addr(regs, index);
    cfg_value = ll_v0_pma_get_cfg(regs, index);

    if (end_out != NULL) {
        *end_out = hal_v0_pma_decode_tor_end(addr_value);
    }
    if (cached_out != NULL) {
        *cached_out = hal_v0_pma_cfg_is_cached(cfg_value);
    }

    return IM_OK;
}
