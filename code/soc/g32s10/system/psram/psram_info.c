/*
 * G32S10 PSRAM controller model discovery.
 *
 * The controller CFG register is populated by SPL before the RTOS starts.
 * PSRAM_TYPE[4:1] identifies the memory family and capacity; bit0 is X8_MODE
 * (0 = x16, 1 = x8). Capacity lookup deliberately ignores bit0, matching SPL.
 *
 * This table tracks the models S10 SPL can initialize and the SDK can run on.
 * Entries follow the S10 SPL Kconfig and SLT model table. The current SPL has
 * no timing/init table for other CFG_REG encodings, so it stops before jumping
 * to the RTOS. Adding a controller-supported type here requires a matching SPL
 * model and timing implementation first.
 */

#include "psram_info.h"

#include <stddef.h>

#include "base.h"
#include "im_heap.h"
#include "im_log.h"

#define IM_PSRAM_CFG_REG_OFFSET 0x04U
#define IM_PSRAM_CFG_TYPE_SHIFT  1U
#define IM_PSRAM_CFG_TYPE_MASK   0x0FU
#define IM_PSRAM_CFG_X8_MODE_BIT 0x1U

static const im_psram_model_info_t s_psram_models[] = {
    {
        .name = "W958D6N",
        .type = 0x6U,
        .x16 = 1U,
        .size_bytes = 32U * 1024U * 1024U,
    },
    {
        .name = "APS128XXO",
        .type = 0x9U,
        .x16 = 1U,
        .size_bytes = 16U * 1024U * 1024U,
    },
    {
        /* SPL defines W957D6N (W957D6NKR-4J, x16) as 128 Mbit. */
        .name = "W957D6N",
        .type = 0xCU,
        .x16 = 1U,
        .size_bytes = 16U * 1024U * 1024U,
    },
    {
        .name = "W957D8N",
        .type = 0xCU,
        .x16 = 0U,
        .size_bytes = 16U * 1024U * 1024U,
    },
    {
        .name = "W958D8N",
        .type = 0x6U,
        .x16 = 0U,
        .size_bytes = 32U * 1024U * 1024U,
    },
    {
        .name = "W955D8M",
        .type = 0x5U,
        .x16 = 0U,
        .size_bytes = 4U * 1024U * 1024U,
    },
    {
        .name = "W956D8M",
        .type = 0x4U,
        .x16 = 0U,
        .size_bytes = 8U * 1024U * 1024U,
    },
    {
        .name = "W956D8N",
        .type = 0xBU,
        .x16 = 0U,
        .size_bytes = 8U * 1024U * 1024U,
    },
    {
        .name = "APS3208K",
        .type = 0x0U,
        .x16 = 0U,
        .size_bytes = 4U * 1024U * 1024U,
    },
    {
        .name = "APS6408L",
        .type = 0x1U,
        .x16 = 0U,
        .size_bytes = 8U * 1024U * 1024U,
    },
    {
        .name = "APS256",
        .type = 0x3U,
        .x16 = 1U,
        .size_bytes = 32U * 1024U * 1024U,
    },
};

uint32_t im_psram_get_cfg_reg(void)
{
    return *(volatile const uint32_t *)(uintptr_t)
        (PSRAM_IOBASE + IM_PSRAM_CFG_REG_OFFSET);
}

const im_psram_model_info_t *im_psram_get_model_info(void)
{
    const uint32_t cfg_reg = im_psram_get_cfg_reg();
    const uint32_t type =
        (cfg_reg >> IM_PSRAM_CFG_TYPE_SHIFT) & IM_PSRAM_CFG_TYPE_MASK;
    const uint32_t x16 =
        ((cfg_reg & IM_PSRAM_CFG_X8_MODE_BIT) == 0U) ? 1U : 0U;
    const size_t count = sizeof(s_psram_models) / sizeof(s_psram_models[0]);
    size_t index;

    /* Prefer the exact x8/x16 entry so the reported model name stays accurate. */
    for (index = 0U; index < count; ++index) {
        if ((s_psram_models[index].type == type) &&
            (s_psram_models[index].x16 == x16)) {
            return &s_psram_models[index];
        }
    }

    /*
     * If a width variant is not listed, fall back to the same PSRAM_TYPE.
     * All entries of one type have the same capacity.
     */
    for (index = 0U; index < count; ++index) {
        if (s_psram_models[index].type == type) {
            return &s_psram_models[index];
        }
    }

    return NULL;
}

const char *im_psram_get_model_name(void)
{
    const im_psram_model_info_t *model = im_psram_get_model_info();

    return (model != NULL) ? model->name : NULL;
}

uint32_t im_psram_get_size_bytes(void)
{
    const im_psram_model_info_t *model = im_psram_get_model_info();

    return (model != NULL) ? model->size_bytes : 0U;
}

void im_psram_show_info(bool heap_detected)
{
    const uint32_t cfg_reg = im_psram_get_cfg_reg();
    const uint32_t type =
        (cfg_reg >> IM_PSRAM_CFG_TYPE_SHIFT) & IM_PSRAM_CFG_TYPE_MASK;
    const uint32_t x16 =
        ((cfg_reg & IM_PSRAM_CFG_X8_MODE_BIT) == 0U) ? 1U : 0U;
    const im_psram_model_info_t *model = im_psram_get_model_info();
    const uint32_t capacity =
        (model != NULL) ? model->size_bytes : 0U;

    if (heap_detected) {
        IM_LOGI("PSRAM model=%s capacity=%lu heap_end=0x%08lx",
                (model != NULL) ? model->name : "unknown",
                (unsigned long)capacity,
                (unsigned long)im_heap_get_end());
        return;
    }

    IM_LOGE("PSRAM heap init failed: model=%s cfg=0x%08lx type=%lu "
            "x16=%lu capacity=%lu heap_start=0x%08lx "
            "heap_end=0x%08lx heap_size=%lu",
            (model != NULL) ? model->name : "unknown",
            (unsigned long)cfg_reg,
            (unsigned long)type,
            (unsigned long)x16,
            (unsigned long)capacity,
            (unsigned long)im_heap_get_start(),
            (unsigned long)im_heap_get_end(),
            (unsigned long)im_heap_get_size());
}
