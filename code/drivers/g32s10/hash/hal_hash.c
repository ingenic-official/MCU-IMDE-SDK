#include "hal_hash.h"

#include <string.h>

#include "hal_cpm.h"
#include "im_check.h"
#include "im_log.h"
#include "ll_hash.h"

#define HASH_DMA_BLOCK_BYTES  HAL_HASH_DMA_BLOCK_BYTES
#define HASH_WORD_BYTES       4U

typedef struct {
    hash_hscr_sel_t select;
    bool input_little_endian;
    bool output_little_endian;
    uint32_t block_size_bytes;
    uint32_t digest_size_bytes;
} hash_alg_info_t;

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_HASH_ENABLE_DEBUG_HELPERS)
static void hash_dump_reg(const char *hash_name,
                          uint32_t offset,
                          const char *reg_name,
                          uint32_t value)
{
    IM_LOGI("%s[0x%03lx] %-8s = 0x%08lx",
            hash_name,
            (unsigned long)offset,
            reg_name,
            (unsigned long)value);
}

static void hash_dump_skipped_reg(const char *hash_name,
                                  uint32_t offset,
                                  const char *reg_name)
{
    IM_LOGI("%s[0x%03lx] %-8s = skipped",
            hash_name,
            (unsigned long)offset,
            reg_name);
}
#endif

bool hal_hash_alg_info_get(hal_hash_alg_t alg, hal_hash_alg_info_t *info)
{
    if (info == NULL) {
        return false;
    }

    memset(info, 0, sizeof(*info));
    switch (alg) {
    case HAL_HASH_ALG_MD5:
        info->block_size_bytes = 64U;
        info->digest_size_bytes = HAL_HASH_MD5_DIGEST_SIZE;
        info->length_size_bytes = 8U;
        return true;
    case HAL_HASH_ALG_SHA1:
        info->block_size_bytes = 64U;
        info->digest_size_bytes = HAL_HASH_SHA1_DIGEST_SIZE;
        info->length_size_bytes = 8U;
        return true;
    case HAL_HASH_ALG_SHA224:
        info->block_size_bytes = 64U;
        info->digest_size_bytes = HAL_HASH_SHA224_DIGEST_SIZE;
        info->length_size_bytes = 8U;
        return true;
    case HAL_HASH_ALG_SHA256:
        info->block_size_bytes = 64U;
        info->digest_size_bytes = HAL_HASH_SHA256_DIGEST_SIZE;
        info->length_size_bytes = 8U;
        return true;
    case HAL_HASH_ALG_SHA384:
        info->block_size_bytes = 128U;
        info->digest_size_bytes = HAL_HASH_SHA384_DIGEST_SIZE;
        info->length_size_bytes = 16U;
        return true;
    case HAL_HASH_ALG_SHA512:
        info->block_size_bytes = 128U;
        info->digest_size_bytes = HAL_HASH_SHA512_DIGEST_SIZE;
        info->length_size_bytes = 16U;
        return true;
    default:
        return false;
    }
}

static bool hash_hw_alg_info_get(hal_hash_alg_t alg, hash_alg_info_t *info)
{
    hal_hash_alg_info_t public_info;

    if (info == NULL) {
        return false;
    }
    if (!hal_hash_alg_info_get(alg, &public_info)) {
        return false;
    }

    memset(info, 0, sizeof(*info));
    info->block_size_bytes = public_info.block_size_bytes;
    info->digest_size_bytes = public_info.digest_size_bytes;
    switch (alg) {
    case HAL_HASH_ALG_MD5:
        info->select = HASH_HSCR_SEL_MD5;
        info->input_little_endian = true;
        info->output_little_endian = true;
        return true;
    case HAL_HASH_ALG_SHA1:
        info->select = HASH_HSCR_SEL_SHA1;
        return true;
    case HAL_HASH_ALG_SHA224:
        info->select = HASH_HSCR_SEL_SHA224;
        return true;
    case HAL_HASH_ALG_SHA256:
        info->select = HASH_HSCR_SEL_SHA256;
        return true;
    case HAL_HASH_ALG_SHA384:
        info->select = HASH_HSCR_SEL_SHA384;
        return true;
    case HAL_HASH_ALG_SHA512:
        info->select = HASH_HSCR_SEL_SHA512;
        return true;
    default:
        return false;
    }
}

static error_code_t hash_handle_check(const hal_hash_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_STATE_CHECK_RETURN(handle->in_use, IM_ERR_NOT_READY);
    IM_HAL_INTERNAL_CHECK_RETURN(handle->instance != NULL, IM_ERR_INVALID_PARAM);
    return IM_OK;
}

static void hash_local_interrupts_disable(hash_regs_t *instance)
{
    ll_hash_disable_ord_interrupt(instance);
    ll_hash_disable_mrd_interrupt(instance);
}

static void hash_controller_configure(hal_hash_handle_t *handle,
                                      const hash_alg_info_t *info)
{
    hash_regs_t *instance = handle->instance;

    ll_hash_disable(instance);
    hash_local_interrupts_disable(instance);
    ll_hash_clear_status(instance, HASH_HSSR_DONE_MASK);
    ll_hash_set_algorithm(instance, info->select);
    if (info->input_little_endian) {
        ll_hash_set_input_little_endian(instance);
    } else {
        ll_hash_set_input_big_endian(instance);
    }
    if (info->output_little_endian) {
        ll_hash_set_output_little_endian(instance);
    } else {
        ll_hash_set_output_big_endian(instance);
    }
    if (handle->mode == HAL_HASH_MODE_DMA) {
        ll_hash_enable_dma(instance);
    } else {
        ll_hash_disable_dma(instance);
    }
    ll_hash_enable(instance);
}

error_code_t hal_hash_init(hal_hash_handle_t *handle,
                           const hal_hash_config_t *config)
{
    hash_alg_info_t info;

    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(config->instance != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(ll_hash_is_supported_instance(config->instance),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((uint32_t)config->mode < (uint32_t)HAL_HASH_MODE_COUNT,
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((config->mode != HAL_HASH_MODE_DMA) ||
                              ((config->dma_source_phys_addr != 0U) &&
                               (config->dma_source_phys_addr <= UINT32_MAX) &&
                               ((config->dma_source_phys_addr %
                                 HAL_HASH_DMA_BUFFER_ALIGN_BYTES) == 0U)),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hash_hw_alg_info_get(config->alg, &info), IM_ERR_INVALID_PARAM);
    IM_HAL_STATE_CHECK_RETURN(!handle->in_use, IM_ERR_BUSY);

    memset(handle, 0, sizeof(*handle));
    handle->instance = config->instance;
    handle->alg = config->alg;
    handle->mode = config->mode;
    handle->block_size_bytes = info.block_size_bytes;
    handle->digest_size_bytes = info.digest_size_bytes;
    handle->error_code = IM_OK;
    handle->in_use = true;

    handle->clock_enabled = false;
    if (hal_cpm_clk_enable(HAL_CPM_ID_GATE_SC_HASH) != IM_OK) {
        memset(handle, 0, sizeof(*handle));
        return IM_ERR_HARDWARE;
    }
    handle->clock_enabled = true;
    handle->state = HAL_HASH_STATE_READY;

    if (handle->mode == HAL_HASH_MODE_DMA) {
        ll_hash_set_dma_source_addr(handle->instance,
                                    (uint32_t)config->dma_source_phys_addr);
    }
    hash_controller_configure(handle, &info);
    return IM_OK;
}

error_code_t hal_hash_callback_register(hal_hash_handle_t *handle,
                                        hal_hash_callback_type_t type,
                                        hal_hash_callback_t callback)
{
    error_code_t ret = hash_handle_check(handle);

    if (ret != IM_OK) {
        return ret;
    }
    if ((uint32_t)type >= (uint32_t)HAL_HASH_CALLBACK_COUNT) {
        return IM_ERR_INVALID_PARAM;
    }
    if (handle->state == HAL_HASH_STATE_WAITING) {
        return IM_ERR_BUSY;
    }

    if (type == HAL_HASH_CALLBACK_CPU_DONE) {
        handle->cpu_done_callback = callback;
    } else {
        handle->dma_done_callback = callback;
    }
    return IM_OK;
}

error_code_t hal_hash_user_data_set(hal_hash_handle_t *handle, void *user_data)
{
    error_code_t ret = hash_handle_check(handle);

    if (ret != IM_OK) {
        return ret;
    }
    if (handle->state == HAL_HASH_STATE_WAITING) {
        return IM_ERR_BUSY;
    }

    handle->user_data = user_data;
    return IM_OK;
}

error_code_t hal_hash_round_start(hal_hash_handle_t *handle)
{
    error_code_t ret = hash_handle_check(handle);

    if (ret != IM_OK) {
        return ret;
    }
    if ((handle->state != HAL_HASH_STATE_READY) &&
        (handle->state != HAL_HASH_STATE_ACTIVE)) {
        return (handle->state == HAL_HASH_STATE_WAITING) ? IM_ERR_BUSY : IM_ERR_NOT_READY;
    }

    hash_local_interrupts_disable(handle->instance);
    ll_hash_clear_status(handle->instance, HASH_HSSR_DONE_MASK);
    if (handle->mode == HAL_HASH_MODE_DMA) {
        ll_hash_enable_dma(handle->instance);
    } else {
        ll_hash_disable_dma(handle->instance);
    }
    ll_hash_enable(handle->instance);
    ll_hash_start_new_round(handle->instance);
    handle->error_code = IM_OK;
    handle->state = HAL_HASH_STATE_ACTIVE;
    return IM_OK;
}

error_code_t hal_hash_cpu_block_start(hal_hash_handle_t *handle,
                                      const uint32_t *input_words,
                                      uint32_t word_count)
{
    uint32_t index;
    uint32_t required_words;
    error_code_t ret = hash_handle_check(handle);

    if (ret != IM_OK) {
        return ret;
    }
    if ((handle->mode != HAL_HASH_MODE_CPU) || (input_words == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (handle->state != HAL_HASH_STATE_ACTIVE) {
        return (handle->state == HAL_HASH_STATE_WAITING) ? IM_ERR_BUSY : IM_ERR_NOT_READY;
    }
    if (handle->cpu_done_callback == NULL) {
        return IM_ERR_NOT_READY;
    }

    required_words = handle->block_size_bytes / HASH_WORD_BYTES;
    if (word_count != required_words) {
        return IM_ERR_INVALID_PARAM;
    }

    ll_hash_clear_ord(handle->instance);
    ll_hash_enable_ord_interrupt(handle->instance);
    handle->state = HAL_HASH_STATE_WAITING;
    for (index = 0U; index < word_count; index++) {
        ll_hash_write_data(handle->instance, input_words[index]);
    }

    return IM_OK;
}

error_code_t hal_hash_dma_segment_start(hal_hash_handle_t *handle,
                                        uint32_t word_count,
                                        uint32_t dma_block_count)
{
    uint64_t size_bytes;
    error_code_t ret = hash_handle_check(handle);

    if (ret != IM_OK) {
        return ret;
    }
    if (handle->mode != HAL_HASH_MODE_DMA) {
        return IM_ERR_INVALID_PARAM;
    }
    if (handle->state != HAL_HASH_STATE_ACTIVE) {
        return (handle->state == HAL_HASH_STATE_WAITING) ? IM_ERR_BUSY : IM_ERR_NOT_READY;
    }
    if (handle->dma_done_callback == NULL) {
        return IM_ERR_NOT_READY;
    }
    if ((word_count == 0U) || (dma_block_count == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    size_bytes = (uint64_t)word_count * HASH_WORD_BYTES;
    if ((size_bytes != ((uint64_t)dma_block_count * HASH_DMA_BLOCK_BYTES)) ||
        ((size_bytes % handle->block_size_bytes) != 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    ll_hash_clear_mrd(handle->instance);
    ll_hash_enable_mrd_interrupt(handle->instance);
    ll_hash_set_dma_transfer_words(handle->instance, word_count);
    ll_hash_set_dma_block_count(handle->instance, dma_block_count);

    /* Completion may arrive immediately after DMAS. Publish WAITING first so
     * the IRQ handler always acknowledges and clears that completion. */
    handle->state = HAL_HASH_STATE_WAITING;
    ll_hash_start_dma_transfer(handle->instance);

    return IM_OK;
}

error_code_t hal_hash_digest_read(hal_hash_handle_t *handle,
                                  uint32_t *output_words,
                                  uint32_t output_word_count)
{
    uint32_t required_words;
    uint32_t index;
    error_code_t ret = hash_handle_check(handle);

    if (ret != IM_OK) {
        return ret;
    }
    if ((output_words == NULL) || (handle->state != HAL_HASH_STATE_ACTIVE)) {
        return IM_ERR_INVALID_PARAM;
    }

    required_words = handle->digest_size_bytes / HASH_WORD_BYTES;
    if (output_word_count != required_words) {
        return IM_ERR_INVALID_PARAM;
    }

    for (index = 0U; index < required_words; index++) {
        output_words[index] = ll_hash_read_digest_word(handle->instance);
    }

    ll_hash_disable(handle->instance);
    return IM_OK;
}

void hal_hash_irq_handler(hal_hash_handle_t *handle)
{
    uint32_t status;
    uint32_t expected_status;
    error_code_t completion_status;

    if ((handle == NULL) || !handle->in_use || (handle->instance == NULL) ||
        (handle->state != HAL_HASH_STATE_WAITING)) {
        return;
    }

    status = ll_hash_get_status(handle->instance);
    if (status == 0U) {
        return;
    }

    expected_status = (handle->mode == HAL_HASH_MODE_DMA) ?
                      HASH_HSSR_MRD_MASK : HASH_HSSR_ORD_MASK;
    completion_status = ((status & expected_status) != 0U) ? IM_OK : IM_ERR_IO;
    ll_hash_clear_status(handle->instance, status);
    if (handle->mode == HAL_HASH_MODE_DMA) {
        ll_hash_disable_mrd_interrupt(handle->instance);
    } else {
        ll_hash_disable_ord_interrupt(handle->instance);
    }

    handle->error_code = completion_status;
    handle->state = (completion_status == IM_OK) ?
                    HAL_HASH_STATE_ACTIVE : HAL_HASH_STATE_ERROR;
    if (handle->mode == HAL_HASH_MODE_DMA) {
        if (handle->dma_done_callback != NULL) {
            handle->dma_done_callback(handle, completion_status, handle->user_data);
        }
    } else {
        if (handle->cpu_done_callback != NULL) {
            handle->cpu_done_callback(handle, completion_status, handle->user_data);
        }
    }
}

error_code_t hal_hash_abort(hal_hash_handle_t *handle)
{
    hash_alg_info_t info;
    error_code_t ret = hash_handle_check(handle);

    if (ret != IM_OK) {
        return ret;
    }
    if (!hash_hw_alg_info_get(handle->alg, &info)) {
        handle->state = HAL_HASH_STATE_ERROR;
        return IM_ERR_INVALID_PARAM;
    }

    hash_local_interrupts_disable(handle->instance);
    ll_hash_disable_dma(handle->instance);
    ll_hash_disable(handle->instance);
    ll_hash_clear_status(handle->instance, HASH_HSSR_DONE_MASK);
    hash_controller_configure(handle, &info);
    handle->error_code = IM_OK;
    handle->state = HAL_HASH_STATE_READY;
    return IM_OK;
}

error_code_t hal_hash_deinit(hal_hash_handle_t *handle)
{
    error_code_t ret = hash_handle_check(handle);

    if (ret != IM_OK) {
        return ret;
    }

    hash_local_interrupts_disable(handle->instance);
    ll_hash_disable_dma(handle->instance);
    ll_hash_disable(handle->instance);
    ll_hash_clear_status(handle->instance, HASH_HSSR_DONE_MASK);
    if (handle->clock_enabled) {
        (void)hal_cpm_clk_disable(HAL_CPM_ID_GATE_SC_HASH);
    }
    memset(handle, 0, sizeof(*handle));
    return IM_OK;
}

error_code_t hal_hash_regs_dump(const hal_hash_handle_t *handle)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_HASH_ENABLE_DEBUG_HELPERS)
    hash_regs_t *hashx;
    const char *name;

    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(handle->instance != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(ll_hash_is_supported_instance(handle->instance),
                              IM_ERR_INVALID_PARAM);

    hashx = handle->instance;
    name = (hashx == HASH) ? "HASH" : "HASH?";

    IM_LOGI("%s register dump begin", name);
    IM_LOGI("%s addr:   0x%08lx", name, (unsigned long)(uintptr_t)hashx);
    hash_dump_reg(name, 0x000U, "HSCR", hashx->hscr);
    hash_dump_reg(name, 0x004U, "HSSR", hashx->hssr);
    hash_dump_reg(name, 0x008U, "HSINTEN", hashx->hsinten);
    hash_dump_reg(name, 0x00CU, "HSSA", hashx->hssa);
    hash_dump_reg(name, 0x010U, "HSTC", hashx->hstc);
    hash_dump_reg(name, 0x014U, "HSBNUM", hashx->hsbnum);
    hash_dump_skipped_reg(name, 0x018U, "HSDI");
    hash_dump_skipped_reg(name, 0x01CU, "HSDO");
    hash_dump_skipped_reg(name, 0x020U, "HSCG");
    IM_LOGI("%s register dump end", name);
    return IM_OK;
#else
    (void)handle;
    return IM_ERR_UNSUPPORTED;
#endif
}
