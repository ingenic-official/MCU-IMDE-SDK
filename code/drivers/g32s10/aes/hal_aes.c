#include "hal_aes.h"

#include <string.h>

#include "asm/barrier.h"
#include "hal_cpm.h"
#include "im_check.h"
#include "im_log.h"
#include "im_time.h"

#define AES_WORD_BYTES          4U
#define AES_POLL_INTERVAL_US    10U

static error_code_t aes_handle_check(const hal_aes_handle_t *haes)
{
    IM_HAL_PARAM_CHECK_RETURN(haes != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_STATE_CHECK_RETURN(haes->in_use, IM_ERR_NOT_READY);
    IM_HAL_INTERNAL_CHECK_RETURN(haes->instance != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_INTERNAL_CHECK_RETURN(ll_aes_is_instance(haes->instance), IM_ERR_INVALID_PARAM);
    return IM_OK;
}

static bool aes_page_size_is_valid(hal_aes_page_size_t page_size)
{
    return (page_size == HAL_AES_PAGE_SIZE_DONT_CARE) ||
           (page_size == HAL_AES_PAGE_SIZE_1KB) ||
           (page_size == HAL_AES_PAGE_SIZE_2KB) ||
           (page_size == HAL_AES_PAGE_SIZE_4KB) ||
           (page_size == HAL_AES_PAGE_SIZE_8KB) ||
           (page_size == HAL_AES_PAGE_SIZE_16KB);
}

static bool aes_direction_is_valid(hal_aes_direction_t direction)
{
    return (direction == HAL_AES_DIRECTION_ENCRYPT) ||
           (direction == HAL_AES_DIRECTION_DECRYPT);
}

static bool aes_key_length_is_valid(hal_aes_key_length_t key_length)
{
    return (key_length == HAL_AES_KEY_LENGTH_128) ||
           (key_length == HAL_AES_KEY_LENGTH_192) ||
           (key_length == HAL_AES_KEY_LENGTH_256);
}

static bool aes_mode_is_valid(hal_aes_mode_t mode)
{
    return (mode == HAL_AES_MODE_ECB) ||
           (mode == HAL_AES_MODE_CBC) ||
           (mode == HAL_AES_MODE_CTR);
}

static bool aes_endian_is_valid(hal_aes_endian_t endian)
{
    return (endian == HAL_AES_ENDIAN_BIG) || (endian == HAL_AES_ENDIAN_LITTLE);
}

static bool aes_key_source_is_valid(hal_aes_key_source_t key_source)
{
    return (key_source == HAL_AES_KEY_SOURCE_SOFTWARE) ||
           (key_source == HAL_AES_KEY_SOURCE_EFUSE);
}

static bool aes_efuse_key_mode_is_valid(hal_aes_efuse_key_mode_t mode)
{
    return (mode == HAL_AES_EFUSE_KEY_MODE_0) ||
           (mode == HAL_AES_EFUSE_KEY_MODE_1) ||
           (mode == HAL_AES_EFUSE_KEY_MODE_2) ||
           (mode == HAL_AES_EFUSE_KEY_MODE_3);
}

static bool aes_efuse_needs_reg_key(hal_aes_key_length_t key_length,
                                    hal_aes_efuse_key_mode_t mode)
{
    /* Only AES-256 modes 0/1/2 combine ekey_fusion with a 16-byte register key. */
    return (key_length == HAL_AES_KEY_LENGTH_256) &&
           (mode != HAL_AES_EFUSE_KEY_MODE_3);
}

static size_t aes_key_size_bytes(hal_aes_key_length_t key_length)
{
    switch (key_length) {
    case HAL_AES_KEY_LENGTH_128:
        return AES_KEY_128_WORDS * sizeof(uint32_t);
    case HAL_AES_KEY_LENGTH_192:
        return AES_KEY_192_WORDS * sizeof(uint32_t);
    case HAL_AES_KEY_LENGTH_256:
        return AES_KEY_256_WORDS * sizeof(uint32_t);
    default:
        return 0U;
    }
}

static uint32_t aes_get_u32(const uint8_t *data, hal_aes_endian_t endian)
{
    if (endian == HAL_AES_ENDIAN_LITTLE) {
        return ((uint32_t)data[3] << 24U) |
               ((uint32_t)data[2] << 16U) |
               ((uint32_t)data[1] << 8U) |
               ((uint32_t)data[0]);
    }

    return ((uint32_t)data[0] << 24U) |
           ((uint32_t)data[1] << 16U) |
           ((uint32_t)data[2] << 8U) |
           ((uint32_t)data[3]);
}

static void aes_put_u32(uint8_t *data, uint32_t word, hal_aes_endian_t endian)
{
    if (endian == HAL_AES_ENDIAN_LITTLE) {
        data[0] = (uint8_t)word;
        data[1] = (uint8_t)(word >> 8U);
        data[2] = (uint8_t)(word >> 16U);
        data[3] = (uint8_t)(word >> 24U);
        return;
    }

    data[0] = (uint8_t)(word >> 24U);
    data[1] = (uint8_t)(word >> 16U);
    data[2] = (uint8_t)(word >> 8U);
    data[3] = (uint8_t)word;
}

static void aes_clear_status_if_set(aes_regs_t *instance)
{
    uint32_t status = instance->assr;

    if ((status & AES_ASSR_AESD_MASK) != 0U) {
        ll_aes_clear_cpu_done(instance);
    }
    if ((status & AES_ASSR_DMAD_MASK) != 0U) {
        ll_aes_clear_dma_done(instance);
    }
    if ((status & AES_ASSR_EKEY_RDD_MASK) != 0U) {
        ll_aes_clear_efuse_key_read_done(instance);
    }
    if ((status & AES_ASSR_EID_RDD_MASK) != 0U) {
        ll_aes_clear_efuse_id_read_done(instance);
    }
}

static void aes_local_interrupts_disable(aes_regs_t *instance)
{
    ll_aes_disable_cpu_done_irq(instance);
    ll_aes_disable_dma_done_irq(instance);
    ll_aes_disable_efuse_key_read_done_irq(instance);
    ll_aes_disable_efuse_id_read_done_irq(instance);
}

static void aes_apply_base_config(const hal_aes_handle_t *haes)
{
    ll_aes_disable(haes->instance);
    aes_local_interrupts_disable(haes->instance);
    aes_clear_status_if_set(haes->instance);
    ll_aes_set_page_size(haes->instance, (aes_ascr_page_size_t)haes->config.page_size);
    ll_aes_set_input_endian(haes->instance, (aes_endian_t)haes->config.input_endian);
    ll_aes_set_output_endian(haes->instance, (aes_endian_t)haes->config.output_endian);
    ll_aes_disable_dma(haes->instance);
    ll_aes_enable(haes->instance);
}

static error_code_t aes_validate_key_source(hal_aes_key_source_t key_source,
                                            hal_aes_key_length_t key_length,
                                            const uint8_t *key,
                                            size_t key_size_bytes,
                                            hal_aes_efuse_key_mode_t efuse_key_mode)
{
    IM_HAL_PARAM_CHECK_RETURN(aes_key_source_is_valid(key_source), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(aes_key_length_is_valid(key_length), IM_ERR_INVALID_PARAM);

    if (key_source == HAL_AES_KEY_SOURCE_SOFTWARE) {
        IM_HAL_PARAM_CHECK_RETURN(key != NULL, IM_ERR_INVALID_PARAM);
        IM_HAL_PARAM_CHECK_RETURN(key_size_bytes == aes_key_size_bytes(key_length),
                                  IM_ERR_INVALID_PARAM);
        return IM_OK;
    }

    IM_HAL_PARAM_CHECK_RETURN(aes_efuse_key_mode_is_valid(efuse_key_mode),
                              IM_ERR_INVALID_PARAM);

    if (aes_efuse_needs_reg_key(key_length, efuse_key_mode)) {
        /* AES-256 mode 0/1/2: a 16-byte register key is mandatory. */
        IM_HAL_PARAM_CHECK_RETURN(key != NULL, IM_ERR_INVALID_PARAM);
        IM_HAL_PARAM_CHECK_RETURN(key_size_bytes == AES_KEY_128_WORDS * sizeof(uint32_t),
                                  IM_ERR_INVALID_PARAM);
    } else {
        /* AES-128/192, and AES-256 mode 3: no register key is allowed. */
        IM_HAL_PARAM_CHECK_RETURN(key == NULL, IM_ERR_INVALID_PARAM);
        IM_HAL_PARAM_CHECK_RETURN(key_size_bytes == 0U, IM_ERR_INVALID_PARAM);
    }

    return IM_OK;
}

static error_code_t aes_validate_common(hal_aes_direction_t direction,
                                        hal_aes_mode_t mode,
                                        hal_aes_key_length_t key_length,
                                        hal_aes_key_source_t key_source,
                                        const uint8_t *key,
                                        size_t key_size_bytes,
                                        hal_aes_efuse_key_mode_t efuse_key_mode,
                                        const uint8_t *iv)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(aes_direction_is_valid(direction), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(aes_mode_is_valid(mode), IM_ERR_INVALID_PARAM);
    if (mode == HAL_AES_MODE_CTR) {
        return IM_ERR_UNSUPPORTED;
    }
    ret = aes_validate_key_source(key_source, key_length, key, key_size_bytes, efuse_key_mode);
    if (ret != IM_OK) {
        return ret;
    }
    if (mode == HAL_AES_MODE_CBC) {
        IM_HAL_PARAM_CHECK_RETURN(iv != NULL, IM_ERR_INVALID_PARAM);
    }

    return IM_OK;
}

static void aes_write_key(const hal_aes_handle_t *haes,
                          const uint8_t *key,
                          hal_aes_key_length_t key_length)
{
    uint32_t index;
    uint32_t key_words = (uint32_t)(aes_key_size_bytes(key_length) / sizeof(uint32_t));

    for (index = 0U; index < key_words; index++) {
        ll_aes_write_key(haes->instance,
                         aes_get_u32(&key[index * AES_WORD_BYTES], HAL_AES_ENDIAN_BIG));
    }
}

/* Write the 16-byte register key used by AES-256 mode 0/1/2 (efuse + reg_key). */
static void aes_write_efuse_reg_key(const hal_aes_handle_t *haes,
                                    const uint8_t *reg_key)
{
    uint32_t index;

    for (index = 0U; index < AES_KEY_128_WORDS; index++) {
        uint32_t word = 0U;

        if (reg_key != NULL) {
            word = aes_get_u32(&reg_key[index * AES_WORD_BYTES],
                               HAL_AES_ENDIAN_BIG);
        }
        ll_aes_write_key(haes->instance, word);
    }
}

static void aes_write_iv(const hal_aes_handle_t *haes, const uint8_t *iv)
{
    uint32_t index;

    for (index = 0U; index < AES_IV_WORDS; index++) {
        ll_aes_write_iv(haes->instance,
                        aes_get_u32(&iv[index * AES_WORD_BYTES], HAL_AES_ENDIAN_BIG));
    }
    ll_aes_init_iv(haes->instance);
}

static void aes_write_cpu_input(const hal_aes_handle_t *haes, const uint8_t *input)
{
    uint32_t index;

    for (index = 0U; index < AES_BLOCK_SIZE_WORDS; index++) {
        ll_aes_write_data_input(haes->instance,
                                aes_get_u32(&input[index * AES_WORD_BYTES],
                                            haes->config.input_endian));
    }
}

static void aes_apply_direction_mode_key(const hal_aes_handle_t *haes,
                                         hal_aes_direction_t direction,
                                         hal_aes_mode_t mode,
                                         hal_aes_key_length_t key_length,
                                         hal_aes_key_source_t key_source,
                                         const uint8_t *key,
                                         hal_aes_efuse_key_mode_t efuse_key_mode,
                                         bool id_fusion_enable,
                                         const uint8_t *iv)
{
    if (direction == HAL_AES_DIRECTION_DECRYPT) {
        ll_aes_select_decrypt(haes->instance);
    } else {
        ll_aes_select_encrypt(haes->instance);
    }

    ll_aes_set_mode(haes->instance, (aes_ascr_mode_t)mode);
    ll_aes_set_key_length(haes->instance, (aes_ascr_key_length_t)key_length);

    if (key_source == HAL_AES_KEY_SOURCE_EFUSE) {
        ll_aes_set_efuse_key_mode(haes->instance, (aes_ascr_efuse_key_mode_t)efuse_key_mode);
        if (id_fusion_enable) {
            ll_aes_enable_id_fusion(haes->instance);
        } else {
            ll_aes_disable_id_fusion(haes->instance);
        }
        ll_aes_use_efuse_key(haes->instance);
        /* Only AES-256 mode 0/1/2 uses a register key alongside efuse. */
        if (aes_efuse_needs_reg_key(key_length, efuse_key_mode)) {
            aes_write_efuse_reg_key(haes, key);
        }
        ll_aes_start_key_expansion(haes->instance);
    } else {
        ll_aes_disable_id_fusion(haes->instance);
        ll_aes_use_software_key(haes->instance);
        aes_write_key(haes, key, key_length);
        ll_aes_start_key_expansion(haes->instance);
    }

    if ((mode == HAL_AES_MODE_CBC) && (iv != NULL)) {
        aes_write_iv(haes, iv);
    }
}

static void aes_apply_efuse_request(const hal_aes_handle_t *haes,
                                    const hal_aes_efuse_request_t *request)
{
    ll_aes_set_efuse_key_mode(haes->instance,
                              (aes_ascr_efuse_key_mode_t)request->efuse_key_mode);
    if (request->id_fusion_enable) {
        ll_aes_enable_id_fusion(haes->instance);
    } else {
        ll_aes_disable_id_fusion(haes->instance);
    }
}

void hal_aes_config_struct_init(hal_aes_config_t *config)
{
    if (config == NULL) {
        return;
    }

    memset(config, 0, sizeof(*config));
    config->instance = AES;
    config->page_size = HAL_AES_PAGE_SIZE_4KB;
    config->input_endian = HAL_AES_ENDIAN_BIG;
    config->output_endian = HAL_AES_ENDIAN_BIG;
}

error_code_t hal_aes_init(hal_aes_handle_t *haes,
                          const hal_aes_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(haes != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(config->instance != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(ll_aes_is_instance(config->instance), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(aes_page_size_is_valid(config->page_size), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(aes_endian_is_valid(config->input_endian), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(aes_endian_is_valid(config->output_endian), IM_ERR_INVALID_PARAM);
    IM_HAL_STATE_CHECK_RETURN(!haes->in_use, IM_ERR_BUSY);

    memset(haes, 0, sizeof(*haes));
    haes->instance = config->instance;
    haes->config = *config;
    haes->error_code = IM_OK;
    haes->in_use = true;

    /* The AES module clock must be running before any register access below. */
    haes->clock_enabled = false;
    if (hal_cpm_clk_enable(HAL_CPM_ID_GATE_AES) != IM_OK) {
        memset(haes, 0, sizeof(*haes));
        return IM_ERR_HARDWARE;
    }
    haes->clock_enabled = true;
    haes->state = HAL_AES_STATE_READY;

    aes_apply_base_config(haes);
    return IM_OK;
}

error_code_t hal_aes_callback_register(hal_aes_handle_t *haes,
                                       hal_aes_callback_type_t type,
                                       hal_aes_callback_t callback)
{
    error_code_t ret = aes_handle_check(haes);

    if (ret != IM_OK) {
        return ret;
    }
    IM_HAL_PARAM_CHECK_RETURN((uint32_t)type < (uint32_t)HAL_AES_CALLBACK_COUNT,
                              IM_ERR_INVALID_PARAM);
    IM_HAL_STATE_CHECK_RETURN(haes->state == HAL_AES_STATE_READY, IM_ERR_BUSY);

    switch (type) {
    case HAL_AES_CALLBACK_CPU_DONE:
        haes->cpu_done_callback = callback;
        break;
    case HAL_AES_CALLBACK_DMA_DONE:
        haes->dma_done_callback = callback;
        break;
    case HAL_AES_CALLBACK_EKEYRD_DONE:
        haes->ekeyrd_done_callback = callback;
        break;
    case HAL_AES_CALLBACK_EIDRD_DONE:
        haes->eidrd_done_callback = callback;
        break;
    default:
        return IM_ERR_INVALID_PARAM;
    }
    return IM_OK;
}

error_code_t hal_aes_user_data_set(hal_aes_handle_t *haes,
                                   void *user_data)
{
    error_code_t ret = aes_handle_check(haes);

    if (ret != IM_OK) {
        return ret;
    }
    IM_HAL_STATE_CHECK_RETURN(haes->state == HAL_AES_STATE_READY, IM_ERR_BUSY);

    haes->user_data = user_data;
    return IM_OK;
}

error_code_t hal_aes_cpu_block_start(hal_aes_handle_t *haes,
                                     const hal_aes_cpu_block_t *block)
{
    error_code_t ret = aes_handle_check(haes);

    if (ret != IM_OK) {
        return ret;
    }
    IM_HAL_PARAM_CHECK_RETURN(block != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(block->input != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_STATE_CHECK_RETURN(haes->state == HAL_AES_STATE_READY, IM_ERR_BUSY);

    ret = aes_validate_common(block->direction,
                              block->mode,
                              block->key_length,
                              block->key_source,
                              block->key,
                              block->key_size_bytes,
                              block->efuse_key_mode,
                              block->iv);
    if (ret != IM_OK) {
        return ret;
    }

    aes_local_interrupts_disable(haes->instance);
    aes_clear_status_if_set(haes->instance);
    ll_aes_disable_dma(haes->instance);
    aes_apply_direction_mode_key(haes,
                                 block->direction,
                                 block->mode,
                                 block->key_length,
                                 block->key_source,
                                 block->key,
                                 block->efuse_key_mode,
                                 block->id_fusion_enable,
                                 block->iv);
    aes_write_cpu_input(haes, block->input);
    ll_aes_enable_cpu_done_irq(haes->instance);
    haes->error_code = IM_OK;
    haes->state = HAL_AES_STATE_WAITING_CPU;
    ll_aes_start_cpu(haes->instance);
    return IM_OK;
}

error_code_t hal_aes_dma_segment_start(hal_aes_handle_t *haes,
                                       const hal_aes_dma_segment_t *segment)
{
    error_code_t ret = aes_handle_check(haes);
    uint32_t word_count;
    uint32_t block_count;

    if (ret != IM_OK) {
        return ret;
    }
    IM_HAL_PARAM_CHECK_RETURN(segment != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(segment->src_phys_addr != 0U, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(segment->dst_phys_addr != 0U, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(segment->byte_count != 0U, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((segment->byte_count % HAL_AES_BLOCK_SIZE_BYTES) == 0U,
                              IM_ERR_INVALID_PARAM);
    IM_HAL_STATE_CHECK_RETURN(haes->state == HAL_AES_STATE_READY, IM_ERR_BUSY);

    ret = aes_validate_common(segment->direction,
                              segment->mode,
                              segment->key_length,
                              segment->key_source,
                              segment->key,
                              segment->key_size_bytes,
                              segment->efuse_key_mode,
                              segment->iv);
    if (ret != IM_OK) {
        return ret;
    }

    word_count = segment->byte_count / AES_WORD_BYTES;
    block_count = segment->byte_count / HAL_AES_DMA_BLOCK_BYTES;

    aes_local_interrupts_disable(haes->instance);
    aes_clear_status_if_set(haes->instance);
    ll_aes_enable_dma(haes->instance);
    aes_apply_direction_mode_key(haes,
                                 segment->direction,
                                 segment->mode,
                                 segment->key_length,
                                 segment->key_source,
                                 segment->key,
                                 segment->efuse_key_mode,
                                 segment->id_fusion_enable,
                                 segment->iv);
    ll_aes_set_source_addr(haes->instance, (uint32_t)segment->src_phys_addr);
    ll_aes_set_destination_addr(haes->instance, (uint32_t)segment->dst_phys_addr);
    ll_aes_set_source_transfer_count(haes->instance, word_count);
    ll_aes_set_destination_transfer_count(haes->instance, word_count);
    ll_aes_set_block_count(haes->instance, block_count);
    ll_aes_enable_dma_done_irq(haes->instance);
    haes->error_code = IM_OK;
    haes->state = HAL_AES_STATE_WAITING_DMA;
    ll_aes_start_dma(haes->instance);
    return IM_OK;
}

static void aes_dma_segment_window_pack(const hal_aes_dma_segment_t *segment,
                                        uint32_t *window_words)
{
    if ((segment == NULL) || (window_words == NULL)) {
        return;
    }

    window_words[0] = (uint32_t)segment->src_phys_addr;              /* ASSA */
    window_words[1] = segment->byte_count / AES_WORD_BYTES;          /* ASSTC */
    window_words[2] = (uint32_t)segment->dst_phys_addr;              /* ASDA */
    window_words[3] = segment->byte_count / AES_WORD_BYTES;          /* ASDTC */
    window_words[4] = segment->byte_count / HAL_AES_DMA_BLOCK_BYTES; /* ASBNUM */
}

error_code_t hal_aes_dma_segment_prepare(hal_aes_handle_t *haes,
                                         const hal_aes_dma_segment_t *segment,
                                         hal_aes_dma_segment_window_t *window)
{
    error_code_t ret = aes_handle_check(haes);

    if (ret != IM_OK) {
        return ret;
    }
    IM_HAL_PARAM_CHECK_RETURN(segment != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(window != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(segment->src_phys_addr != 0U, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(segment->dst_phys_addr != 0U, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(segment->byte_count != 0U, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((segment->byte_count % HAL_AES_BLOCK_SIZE_BYTES) == 0U,
                              IM_ERR_INVALID_PARAM);
    IM_HAL_STATE_CHECK_RETURN(haes->state == HAL_AES_STATE_READY, IM_ERR_BUSY);

    ret = aes_validate_common(segment->direction,
                              segment->mode,
                              segment->key_length,
                              segment->key_source,
                              segment->key,
                              segment->key_size_bytes,
                              segment->efuse_key_mode,
                              segment->iv);
    if (ret != IM_OK) {
        return ret;
    }

    window->address = &haes->instance->assa;
    aes_dma_segment_window_pack(segment, window->words);

    aes_local_interrupts_disable(haes->instance);
    aes_clear_status_if_set(haes->instance);
    ll_aes_enable_dma(haes->instance);
    aes_apply_direction_mode_key(haes,
                                 segment->direction,
                                 segment->mode,
                                 segment->key_length,
                                 segment->key_source,
                                 segment->key,
                                 segment->efuse_key_mode,
                                 segment->id_fusion_enable,
                                 segment->iv);
    return IM_OK;
}

error_code_t hal_aes_dma_segment_window_write(
    hal_aes_handle_t *haes,
    const hal_aes_dma_segment_window_t *window)
{
    error_code_t ret = aes_handle_check(haes);

    if (ret != IM_OK) {
        return ret;
    }
    IM_HAL_PARAM_CHECK_RETURN(window != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(window->address != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_STATE_CHECK_RETURN(haes->state == HAL_AES_STATE_READY, IM_ERR_NOT_READY);

    /* Register order: ASSA/ASSTC/ASDA/ASDTC/ASBNUM, ADDR before TC. */
    for (uint32_t index = 0U; index < HAL_AES_DMA_SEGMENT_WINDOW_WORDS; index++) {
        window->address[index] = window->words[index];
    }

    /* Make the five words reach the AES registers before the kick starts DMA. */
    wmb();

    return IM_OK;
}

error_code_t hal_aes_dma_segment_kick(hal_aes_handle_t *haes)
{
    error_code_t ret = aes_handle_check(haes);

    if (ret != IM_OK) {
        return ret;
    }
    IM_HAL_STATE_CHECK_RETURN(haes->state == HAL_AES_STATE_READY, IM_ERR_NOT_READY);

    ll_aes_enable_dma_done_irq(haes->instance);
    haes->error_code = IM_OK;
    haes->state = HAL_AES_STATE_WAITING_DMA;
    ll_aes_start_dma(haes->instance);
    return IM_OK;
}

error_code_t hal_aes_efuse_key_read_start(hal_aes_handle_t *haes,
                                          const hal_aes_efuse_request_t *request)
{
    error_code_t ret = aes_handle_check(haes);

    if (ret != IM_OK) {
        return ret;
    }
    IM_HAL_PARAM_CHECK_RETURN(request != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(aes_efuse_key_mode_is_valid(request->efuse_key_mode),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_STATE_CHECK_RETURN(haes->state == HAL_AES_STATE_READY, IM_ERR_BUSY);

    aes_local_interrupts_disable(haes->instance);
    aes_clear_status_if_set(haes->instance);
    aes_apply_efuse_request(haes, request);
    ll_aes_enable_efuse_key_read_done_irq(haes->instance);
    haes->error_code = IM_OK;
    haes->state = HAL_AES_STATE_WAITING_EKEYRD;
    ll_aes_start_efuse_key_read(haes->instance);
    return IM_OK;
}

error_code_t hal_aes_efuse_id_read_start(hal_aes_handle_t *haes,
                                         const hal_aes_efuse_request_t *request)
{
    error_code_t ret = aes_handle_check(haes);

    if (ret != IM_OK) {
        return ret;
    }
    IM_HAL_PARAM_CHECK_RETURN(request != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(aes_efuse_key_mode_is_valid(request->efuse_key_mode),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_STATE_CHECK_RETURN(haes->state == HAL_AES_STATE_READY, IM_ERR_BUSY);

    aes_local_interrupts_disable(haes->instance);
    aes_clear_status_if_set(haes->instance);
    aes_apply_efuse_request(haes, request);
    ll_aes_enable_efuse_id_read_done_irq(haes->instance);
    haes->error_code = IM_OK;
    haes->state = HAL_AES_STATE_WAITING_EIDRD;
    ll_aes_start_efuse_id_read(haes->instance);
    return IM_OK;
}

error_code_t hal_aes_efuse_reset_read_wait(hal_aes_handle_t *haes,
                                           uint32_t timeout_us)
{
    error_code_t ret = aes_handle_check(haes);
    uint64_t start_us;

    if (ret != IM_OK) {
        return ret;
    }
    if (haes->efuse_reset_state_cleared) {
        haes->error_code = IM_ERR_NOT_READY;
        return IM_ERR_NOT_READY;
    }
    if (ll_aes_is_efuse_key_reset_done(haes->instance)) {
        return IM_OK;
    }
    if (timeout_us == 0U) {
        return IM_ERR_TIMEOUT;
    }
    IM_HAL_STATE_CHECK_RETURN(sys_time_is_initialized(), IM_ERR_NOT_READY);

    start_us = sys_time_get_us();
    do {
        if (ll_aes_is_efuse_key_reset_done(haes->instance)) {
            return IM_OK;
        }
        sys_time_delay_us(AES_POLL_INTERVAL_US);
    } while ((sys_time_get_us() - start_us) < timeout_us);

    haes->error_code = IM_ERR_TIMEOUT;
    return IM_ERR_TIMEOUT;
}

error_code_t hal_aes_efuse_state_clear(hal_aes_handle_t *haes)
{
    error_code_t ret = aes_handle_check(haes);

    if (ret != IM_OK) {
        return ret;
    }
    IM_HAL_STATE_CHECK_RETURN(haes->state == HAL_AES_STATE_READY, IM_ERR_BUSY);

    ll_aes_clear_efuse_key(haes->instance);
    haes->efuse_reset_state_cleared = true;
    return IM_OK;
}

error_code_t hal_aes_cpu_result_read(hal_aes_handle_t *haes,
                                     uint8_t *output,
                                     size_t output_size)
{
    error_code_t ret = aes_handle_check(haes);
    uint32_t index;

    if (ret != IM_OK) {
        return ret;
    }
    IM_HAL_PARAM_CHECK_RETURN(output != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(output_size >= HAL_AES_BLOCK_SIZE_BYTES, IM_ERR_INVALID_PARAM);
    IM_HAL_STATE_CHECK_RETURN(haes->state == HAL_AES_STATE_READY, IM_ERR_NOT_READY);

    for (index = 0U; index < AES_BLOCK_SIZE_WORDS; index++) {
        aes_put_u32(&output[index * AES_WORD_BYTES],
                    ll_aes_read_data_output(haes->instance),
                    haes->config.output_endian);
    }
    return IM_OK;
}

void hal_aes_irq_handler(hal_aes_handle_t *haes)
{
    uint32_t status;

    if ((haes == NULL) || !haes->in_use || (haes->instance == NULL)) {
        return;
    }

    status = ll_aes_get_enabled_irq_status(haes->instance);

    if ((haes->state == HAL_AES_STATE_WAITING_EKEYRD) &&
        ((status & AES_ASSR_EKEY_RDD_MASK) != 0U)) {
        haes->error_code = IM_OK;
        haes->state = HAL_AES_STATE_READY;
        ll_aes_disable_efuse_key_read_done_irq(haes->instance);
        ll_aes_clear_efuse_key_read_done(haes->instance);
        if (haes->ekeyrd_done_callback != NULL) {
            haes->ekeyrd_done_callback(haes, IM_OK, haes->user_data);
        }
    }

    if ((haes->state == HAL_AES_STATE_WAITING_EIDRD) &&
        ((status & AES_ASSR_EID_RDD_MASK) != 0U)) {
        haes->error_code = IM_OK;
        haes->state = HAL_AES_STATE_READY;
        ll_aes_disable_efuse_id_read_done_irq(haes->instance);
        ll_aes_clear_efuse_id_read_done(haes->instance);
        if (haes->eidrd_done_callback != NULL) {
            haes->eidrd_done_callback(haes, IM_OK, haes->user_data);
        }
    }

    if ((haes->state == HAL_AES_STATE_WAITING_CPU) &&
        ((status & AES_ASSR_AESD_MASK) != 0U)) {
        haes->error_code = IM_OK;
        haes->state = HAL_AES_STATE_READY;
        ll_aes_disable_cpu_done_irq(haes->instance);
        ll_aes_clear_cpu_done(haes->instance);
        if (haes->cpu_done_callback != NULL) {
            haes->cpu_done_callback(haes, IM_OK, haes->user_data);
        }
    }

    if ((haes->state == HAL_AES_STATE_WAITING_DMA) &&
        ((status & AES_ASSR_DMAD_MASK) != 0U)) {
        haes->error_code = IM_OK;
        haes->state = HAL_AES_STATE_READY;
        ll_aes_disable_dma_done_irq(haes->instance);
        ll_aes_clear_dma_done(haes->instance);
        if (haes->dma_done_callback != NULL) {
            haes->dma_done_callback(haes, IM_OK, haes->user_data);
        }
    }

    aes_clear_status_if_set(haes->instance);
    return;
}

error_code_t hal_aes_abort(hal_aes_handle_t *haes)
{
    error_code_t ret = aes_handle_check(haes);

    if (ret != IM_OK) {
        return ret;
    }

    aes_local_interrupts_disable(haes->instance);
    ll_aes_disable_dma(haes->instance);
    ll_aes_disable(haes->instance);
    aes_clear_status_if_set(haes->instance);
    ll_aes_clear(haes->instance);
    aes_apply_base_config(haes);
    haes->error_code = IM_OK;
    haes->state = HAL_AES_STATE_READY;
    return IM_OK;
}

error_code_t hal_aes_deinit(hal_aes_handle_t *haes)
{
    error_code_t ret = aes_handle_check(haes);

    if (ret != IM_OK) {
        return ret;
    }

    aes_local_interrupts_disable(haes->instance);
    ll_aes_disable_dma(haes->instance);
    ll_aes_disable(haes->instance);
    aes_clear_status_if_set(haes->instance);
    if (haes->clock_enabled) {
        (void)hal_cpm_clk_disable(HAL_CPM_ID_GATE_AES);
    }
    memset(haes, 0, sizeof(*haes));
    return IM_OK;
}

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_AES_ENABLE_DEBUG_HELPERS)
static void aes_dump_reg(const char *name,
                         uint32_t offset,
                         const char *reg_name,
                         uint32_t value)
{
    IM_LOGI("%s[0x%03lx] %-8s = 0x%08lx",
            name,
            (unsigned long)offset,
            reg_name,
            (unsigned long)value);
}

static void aes_dump_skipped_reg(const char *name,
                                 uint32_t offset,
                                 const char *reg_name)
{
    IM_LOGI("%s[0x%03lx] %-8s = skipped",
            name,
            (unsigned long)offset,
            reg_name);
}
#endif

error_code_t hal_aes_regs_dump(const hal_aes_handle_t *haes)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_AES_ENABLE_DEBUG_HELPERS)
    aes_regs_t *aesx;
    const char *name;

    IM_HAL_PARAM_CHECK_RETURN(haes != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(haes->instance != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(ll_aes_is_instance(haes->instance), IM_ERR_INVALID_PARAM);

    aesx = haes->instance;
    name = (aesx == AES) ? "AES" : "AES?";

    IM_LOGI("%s register dump begin", name);
    IM_LOGI("%s addr:   0x%08lx", name, (unsigned long)(uintptr_t)aesx);
    aes_dump_reg(name, 0x000U, "ASCR", aesx->ascr);
    aes_dump_reg(name, 0x004U, "ASSR", aesx->assr);
    aes_dump_reg(name, 0x008U, "ASINTEN", aesx->asinten);
    aes_dump_reg(name, 0x00CU, "ASSA", aesx->assa);
    aes_dump_reg(name, 0x010U, "ASSTC", aesx->asstc);
    aes_dump_reg(name, 0x014U, "ASDA", aesx->asda);
    aes_dump_reg(name, 0x018U, "ASDTC", aesx->asdtc);
    aes_dump_reg(name, 0x01CU, "ASBNUM", aesx->asbnum);
    aes_dump_skipped_reg(name, 0x020U, "ASDI");
    aes_dump_skipped_reg(name, 0x024U, "ASDO");
    aes_dump_skipped_reg(name, 0x028U, "ASKY");
    aes_dump_skipped_reg(name, 0x02CU, "ASIV");
    IM_LOGI("%s register dump end", name);
    return IM_OK;
#else
    (void)haes;
    return IM_ERR_UNSUPPORTED;
#endif
}
