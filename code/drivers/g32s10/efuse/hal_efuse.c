#include "hal_efuse.h"

#include <inttypes.h>
#include <stdint.h>
#include <string.h>

#include "systick.h"
#include "hal_gpio.h"
#include "im_check.h"
#include "im_config.h"
#include "im_log.h"
#include "im_mmio.h"
#include "ll_efuse.h"

#define EFUSE_LOG_PREFIX                         "EFUSE HAL: "
#define EFUSE_SEG_MAX_SIZE                       32U
#define EFUSE_RW_CHUNK_SIZE                      4U
#define EFUSE_READ_TIMEOUT_US                    ((uint32_t)(200U * 1000U))
/* Must be less than 1s; holding EFUSE VDDQ longer may damage EFUSE. */
#define EFUSE_WRITE_TIMEOUT_US                   ((uint32_t)(200U * 1000U))
#define EFUSE_MIN_RATE_HZ                        1000U
#define EFUSE_PS_PER_SECOND                      UINT64_C(1000000000000)
#define EFUSE_NS_TO_PS(ns)                       (((uint64_t)(ns)) * UINT64_C(1000))
#define EFUSE_VDDQ_STABLE_DELAY_US               10U
/* SPEC 3.5: the AHB window spans the whole 2048-bit byte space; its base is EFUSE_MAPPED_IOBASE. */
#define EFUSE_MAPPED_WINDOW_SIZE                 0x100U

/*
 * EFUSE timing constants encode the G32S10 controller cycle formulas from the
 * programming timing table. Keep them named so chip variants can adjust the
 * timing window without touching the search algorithms.
 */
#define EFUSE_RD_ADJ_BASE_CYCLES                 102U
#define EFUSE_RD_ADJ_STEP_CYCLES                 1U
#define EFUSE_RD_ADJ_MIN_TIME_PS                 500000U
#define EFUSE_WR_ADJ_BASE_CYCLES                 773U
#define EFUSE_WR_ADJ_STEP_CYCLES                 2U
#define EFUSE_WR_ADJ_MIN_TIME_PS                 3800000U
#define EFUSE_RD_STROBE_BASE_OFFSET_CYCLES       103
#define EFUSE_RD_STROBE_STEP_CYCLES              1
#define EFUSE_RD_STROBE_MIN_TIME_PS              EFUSE_RD_ADJ_MIN_TIME_PS
#define EFUSE_WR_STROBE_FIXED_CYCLES             2401
/* EFUSE programming pulse width: 10.8 us <= width <= 13.2 us (SPEC 3.5, the
 * boundary values themselves are inside the window). */
#define EFUSE_WR_STROBE_MIN_TIME_PS              EFUSE_NS_TO_PS(10800)
#define EFUSE_WR_STROBE_MAX_TIME_PS              EFUSE_NS_TO_PS(13200)
#define EFUSE_SEG_CHIP_ID_START                  0x00U
#define EFUSE_SEG_CHIP_ID_SIZE                   12U
#define EFUSE_SEG_PROT_START                     0x0CU
#define EFUSE_SEG_PROT_SIZE                      2U
#define EFUSE_SEG_SPECIAL_START                  0x0EU
#define EFUSE_SEG_SPECIAL_SIZE                   2U
#define EFUSE_SEG_PROT_BK_START                  0x10U
#define EFUSE_SEG_PROT_BK_SIZE                   2U
#define EFUSE_SEG_RETENT_START                   0x12U
#define EFUSE_SEG_RETENT_SIZE                    14U
#define EFUSE_SEG_SCBOOT_START                   0x20U
#define EFUSE_SEG_SCBOOT_SIZE                    32U
#define EFUSE_SEG_OS_KEY_START                   0x40U
#define EFUSE_SEG_OS_KEY_SIZE                    16U
#define EFUSE_SEG_USER_KEY_START                 0x50U
#define EFUSE_SEG_USER_KEY_SIZE                  16U
#define EFUSE_SEG_SCBOOT_BK_START                0x60U
#define EFUSE_SEG_SCBOOT_BK_SIZE                 32U
#define EFUSE_SEG_PSRAM_INIT_PROT_START          0x80U
#define EFUSE_SEG_PSRAM_INIT_PROT_SIZE           4U
#define EFUSE_SEG_PSRAM_PARAM_SIZE               4U
#define EFUSE_SEG_PSRAM_TYPE_START               0x84U
#define EFUSE_SEG_PSRAM_CFG_REG_START            0x88U
#define EFUSE_SEG_PSRAM_TPU_START                0x8CU
#define EFUSE_SEG_PSRAM_TRST_START               0x90U
#define EFUSE_SEG_PSRAM_TCEM_START               0x94U
#define EFUSE_SEG_PSRAM_THS_INIT_START           0x98U
#define EFUSE_SEG_PSRAM_TDPD_INIT_START          0x9CU
#define EFUSE_SEG_PSRAM_THS_START                0xA0U
#define EFUSE_SEG_PSRAM_TXPHS_START              0xA4U
#define EFUSE_SEG_PSRAM_TXHS_START               0xA8U
#define EFUSE_SEG_PSRAM_TDPD_START               0xACU
#define EFUSE_SEG_PSRAM_TXPDPD_START             0xB0U
#define EFUSE_SEG_PSRAM_TXDPD_START              0xB4U
#define EFUSE_SEG_PSRAM_COMMAND_TIMING_START     0xB8U
#define EFUSE_SEG_PSRAM_RW_LATENCY_START         0xBCU
#define EFUSE_SEG_PSRAM_MR_INIT_START            0xC0U
#define EFUSE_SEG_PSRAM_CSN_DUMMY_START          0xC4U
#define EFUSE_SEG_PSRAM_TCQLZ_START              0xC8U
#define EFUSE_SEG_PSRAM_MEMORY_SPECIAL_START     0xCCU
#define EFUSE_SEG_PSRAM_TRP_START                0xD0U
#define EFUSE_SEG_PSRAM_RWDS_CTRL_START          0xD4U
#define EFUSE_SEG_PSRAM_TRWR_START               0xD8U
#define EFUSE_SEG_PSRAM_RESERVED0_START          0xDCU
#define EFUSE_SEG_PSRAM_RESERVED1_START          0xE0U
#define EFUSE_SEG_PSRAM_RESERVED2_START          0xE4U
#define EFUSE_SEG_RESERVED_START                 0xE8U
#define EFUSE_SEG_RESERVED_SIZE                  21U
#define EFUSE_SEG_SPECIAL_BK_START               0xFDU
#define EFUSE_SEG_SPECIAL_BK_SIZE                2U
#define EFUSE_SEG_OSC_TRIM_START                 0xFFU
#define EFUSE_SEG_OSC_TRIM_SIZE                  1U


/* Segment metadata is immutable after link time. EFUSE operations are serialized
 * by the BSP wrapper when shared across callers. */
static const hal_efuse_segment_info_t s_efuse_segments[HAL_EFUSE_SEGMENT_ID_COUNT] = {
    [HAL_EFUSE_SEGMENT_CHIP_ID] = {
        .name = "CHIP_ID",
        .start_byte = EFUSE_SEG_CHIP_ID_START,
        .size_bytes = EFUSE_SEG_CHIP_ID_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_STATE,
        .protect_bit = EFUSE_STATE_CHIP_ID_PRT,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PROT] = {
        .name = "PROT",
        .start_byte = EFUSE_SEG_PROT_START,
        .size_bytes = EFUSE_SEG_PROT_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_NONE,
        .protect_bit = 0U,
        .requires_special_access = true,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_SPECIAL] = {
        .name = "SPECIAL",
        .start_byte = EFUSE_SEG_SPECIAL_START,
        .size_bytes = EFUSE_SEG_SPECIAL_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_NONE,
        .protect_bit = 0U,
        .requires_special_access = true,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PROT_BK] = {
        .name = "PROT_BK",
        .start_byte = EFUSE_SEG_PROT_BK_START,
        .size_bytes = EFUSE_SEG_PROT_BK_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_NONE,
        .protect_bit = 0U,
        .requires_special_access = true,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_RETENT] = {
        .name = "RETENT",
        .start_byte = EFUSE_SEG_RETENT_START,
        .size_bytes = EFUSE_SEG_RETENT_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_STATE,
        .protect_bit = EFUSE_STATE_RETENT_PRT,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_SCBOOT] = {
        .name = "SCBOOT",
        .start_byte = EFUSE_SEG_SCBOOT_START,
        .size_bytes = EFUSE_SEG_SCBOOT_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_STATE,
        .protect_bit = EFUSE_STATE_SCBOOT_PRT,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_OS_KEY] = {
        .name = "OS_KEY",
        .start_byte = EFUSE_SEG_OS_KEY_START,
        .size_bytes = EFUSE_SEG_OS_KEY_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_STATE,
        .protect_bit = EFUSE_STATE_OS_KEY_PRT,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_USER_KEY] = {
        .name = "USER_KEY",
        .start_byte = EFUSE_SEG_USER_KEY_START,
        .size_bytes = EFUSE_SEG_USER_KEY_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_STATE,
        .protect_bit = EFUSE_STATE_USER_KEY_PRT,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_SCBOOT_BK] = {
        .name = "SCBOOT_BK",
        .start_byte = EFUSE_SEG_SCBOOT_BK_START,
        .size_bytes = EFUSE_SEG_SCBOOT_BK_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_STATE,
        .protect_bit = EFUSE_STATE_SCBOOT_BAK_PRT,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_INIT_PROT] = {
        .name = "PSRAM_INIT_PROT",
        .start_byte = EFUSE_SEG_PSRAM_INIT_PROT_START,
        .size_bytes = EFUSE_SEG_PSRAM_INIT_PROT_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_NONE,
        .protect_bit = 0U,
        .requires_special_access = true,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_TYPE] = {
        .name = "PSRAM_TYPE",
        .start_byte = EFUSE_SEG_PSRAM_TYPE_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_PSRAM_TYPE,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_CFG_REG] = {
        .name = "PSRAM_CFG_REG",
        .start_byte = EFUSE_SEG_PSRAM_CFG_REG_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_CR_CFG_REG,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_TPU] = {
        .name = "PSRAM_TPU",
        .start_byte = EFUSE_SEG_PSRAM_TPU_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_CR_TPU,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_TRST] = {
        .name = "PSRAM_TRST",
        .start_byte = EFUSE_SEG_PSRAM_TRST_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_CR_TRST,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_TCEM] = {
        .name = "PSRAM_TCEM",
        .start_byte = EFUSE_SEG_PSRAM_TCEM_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_CR_TCEM,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_THS_INIT] = {
        .name = "PSRAM_THS_INIT",
        .start_byte = EFUSE_SEG_PSRAM_THS_INIT_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_CR_THS_INIT,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_TDPD_INIT] = {
        .name = "PSRAM_TDPD_INIT",
        .start_byte = EFUSE_SEG_PSRAM_TDPD_INIT_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_CR_TDPD_INIT,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_THS] = {
        .name = "PSRAM_THS",
        .start_byte = EFUSE_SEG_PSRAM_THS_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_CR_THS,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_TXPHS] = {
        .name = "PSRAM_TXPHS",
        .start_byte = EFUSE_SEG_PSRAM_TXPHS_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_CR_TXPHS,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_TXHS] = {
        .name = "PSRAM_TXHS",
        .start_byte = EFUSE_SEG_PSRAM_TXHS_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_CR_TXHS,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_TDPD] = {
        .name = "PSRAM_TDPD",
        .start_byte = EFUSE_SEG_PSRAM_TDPD_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_CR_TDPD,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_TXPDPD] = {
        .name = "PSRAM_TXPDPD",
        .start_byte = EFUSE_SEG_PSRAM_TXPDPD_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_CR_TXPDPD,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_TXDPD] = {
        .name = "PSRAM_TXDPD",
        .start_byte = EFUSE_SEG_PSRAM_TXDPD_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_CR_TXDPD,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_COMMAND_TIMING] = {
        .name = "PSRAM_COMMAND_TIMING",
        .start_byte = EFUSE_SEG_PSRAM_COMMAND_TIMING_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_CR_COMMAND_TIMING,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_RW_LATENCY] = {
        .name = "PSRAM_RW_LATENCY",
        .start_byte = EFUSE_SEG_PSRAM_RW_LATENCY_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_CR_RW_LATENCY,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_MR_INIT] = {
        .name = "PSRAM_MR_INIT",
        .start_byte = EFUSE_SEG_PSRAM_MR_INIT_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_CR_MR_INIT,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_CSN_DUMMY] = {
        .name = "PSRAM_CSN_DUMMY",
        .start_byte = EFUSE_SEG_PSRAM_CSN_DUMMY_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_CR_CSN_DUMMY,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_TCQLZ] = {
        .name = "PSRAM_TCQLZ",
        .start_byte = EFUSE_SEG_PSRAM_TCQLZ_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_CR_TCQLZ,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_MEMORY_SPECIAL] = {
        .name = "PSRAM_MEMORY_SPECIAL",
        .start_byte = EFUSE_SEG_PSRAM_MEMORY_SPECIAL_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_CR_MEMORY_SPECIAL,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_TRP] = {
        .name = "PSRAM_TRP",
        .start_byte = EFUSE_SEG_PSRAM_TRP_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_CR_TRP,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_RWDS_CTRL] = {
        .name = "PSRAM_RWDS_CTRL",
        .start_byte = EFUSE_SEG_PSRAM_RWDS_CTRL_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_CR_RWDS_CTRL,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_TRWR] = {
        .name = "PSRAM_TRWR",
        .start_byte = EFUSE_SEG_PSRAM_TRWR_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_CR_TRWR,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_RESERVED0] = {
        .name = "PSRAM_RESERVED0",
        .start_byte = EFUSE_SEG_PSRAM_RESERVED0_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_RESERVED0,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_RESERVED1] = {
        .name = "PSRAM_RESERVED1",
        .start_byte = EFUSE_SEG_PSRAM_RESERVED1_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_RESERVED1,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_PSRAM_RESERVED2] = {
        .name = "PSRAM_RESERVED2",
        .start_byte = EFUSE_SEG_PSRAM_RESERVED2_START,
        .size_bytes = EFUSE_SEG_PSRAM_PARAM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_PSRAM_STATE,
        .protect_bit = EFUSE_PSRAM_STATE_PROT_RESERVED2,
        .requires_special_access = false,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_RESERVED] = {
        .name = "RESERVED",
        .start_byte = EFUSE_SEG_RESERVED_START,
        .size_bytes = EFUSE_SEG_RESERVED_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_NONE,
        .protect_bit = 0U,
        .requires_special_access = false,
        /* Programmable on purpose: the reserved area has no protection bit, so
         * the HAL gates it only through this flag. Keep the flag on while the
         * part is exercised by the SLT/module write tests. */
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_SPECIAL_BK] = {
        .name = "SPECIAL_BK",
        .start_byte = EFUSE_SEG_SPECIAL_BK_START,
        .size_bytes = EFUSE_SEG_SPECIAL_BK_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_NONE,
        .protect_bit = 0U,
        .requires_special_access = true,
        .is_write_supported = true,
    },
    [HAL_EFUSE_SEGMENT_OSC_TRIM] = {
        .name = "OSC_TRIM",
        .start_byte = EFUSE_SEG_OSC_TRIM_START,
        .size_bytes = EFUSE_SEG_OSC_TRIM_SIZE,
        .protect_source = HAL_EFUSE_PROTECT_STATE,
        .protect_bit = EFUSE_STATE_OSC_TRIM_PRT,
        .requires_special_access = false,
        .is_write_supported = true,
    },
};

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_EFUSE_ENABLE_DEBUG_HELPERS)
static void hal_efuse_dump_reg(uint32_t offset,
                               const char *reg_name,
                               uint32_t value)
{
    IM_LOGI("EFUSE[0x%03" PRIx32 "] %-18s = 0x%08" PRIx32,
            offset,
            reg_name,
            value);
}

static void hal_efuse_dump_skipped_reg(uint32_t offset,
                                       const char *reg_name)
{
    IM_LOGI("EFUSE[0x%03" PRIx32 "] %-18s = <skip>",
            offset,
            reg_name);
}
#endif

static uint32_t hal_efuse_pack_bytes(const uint8_t *buf, uint32_t len)
{
    uint32_t data = 0U;
    uint32_t i;

    for (i = 0U; i < len; ++i) {
        data |= ((uint32_t)buf[i]) << (i * 8U);
    }

    return data;
}

static void hal_efuse_unpack_bytes(uint32_t data, uint8_t *buf_out, uint32_t len)
{
    uint32_t i;

    for (i = 0U; i < len; ++i) {
        buf_out[i] = (uint8_t)((data >> (i * 8U)) & 0xFFU);
    }
}

static error_code_t hal_efuse_wait_until_done(efuse_regs_t *efusex,
                                              uint32_t (*done_fn)(efuse_regs_t *efusex),
                                              uint32_t timeout_us,
                                              uint32_t start_time_us,
                                              const char *op_name,
                                              uint32_t addr,
                                              uint32_t len,
                                              bool use_backup)
{
    IM_HAL_PARAM_CHECK_RETURN(efusex != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(done_fn != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(op_name != NULL, IM_ERR_INVALID_PARAM);

    while (!done_fn(efusex)) {
        if ((systick_get_time_us() - start_time_us) > timeout_us) {
            IM_LOGE(EFUSE_LOG_PREFIX
                    "wait timeout efusex=0x%08" PRIxPTR
                    " done_fn=0x%08" PRIxPTR
                    " timeout_us=%" PRIu32 " op_name=%s"
                    " addr=0x%" PRIx32 " len=%" PRIu32 " use_backup=%d",
                    (uintptr_t)efusex,
                    (uintptr_t)done_fn,
                    timeout_us,
                    op_name,
                    addr,
                    len,
                    use_backup);
            return IM_ERR_TIMEOUT;
        }
    }

    return IM_OK;
}

static error_code_t hal_efuse_prepare_segment_access(efuse_regs_t *efusex,
                                                     const hal_efuse_segment_info_t *segment)
{
    IM_HAL_PARAM_CHECK_RETURN(efusex != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(segment != NULL, IM_ERR_INVALID_PARAM);

    /* A pending done bit prevents EFUSPEEN from latching. */
    ll_efuse_clear_write_done(efusex);
    ll_efuse_clear_read_done(efusex);

    if (segment->requires_special_access) {
        ll_efuse_enable_special_access(efusex);
        IM_LOGD(EFUSE_LOG_PREFIX "enable special access for %s", segment->name);
    }

    return IM_OK;
}

static error_code_t hal_efuse_check_controller_idle(efuse_regs_t *efusex)
{
    uint32_t ctrl;

    IM_HAL_PARAM_CHECK_RETURN(efusex != NULL, IM_ERR_INVALID_PARAM);

    ctrl = ll_efuse_get_ctrl(efusex);
    if ((ctrl & (EFUSE_CTRL_RDEN | EFUSE_CTRL_WREN)) != 0U) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "controller is busy efusex=0x%08" PRIxPTR,
                (uintptr_t)efusex);
        return IM_ERR_BUSY;
    }

    return IM_OK;
}

static error_code_t hal_efuse_require_ready_context(const hal_efuse_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);

    if (!handle->is_initialized) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "context is not initialized handle=0x%08" PRIxPTR,
                (uintptr_t)handle);
        return IM_ERR_NOT_READY;
    }

    if (handle->efusex == NULL) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "efuse register block is not configured handle=0x%08" PRIxPTR,
                (uintptr_t)handle);
        return IM_ERR_NOT_READY;
    }

    if (!handle->is_timing_ready) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "timing is not configured handle=0x%08" PRIxPTR,
                (uintptr_t)handle);
        return IM_ERR_NOT_READY;
    }

    return IM_OK;
}

static error_code_t hal_efuse_read_word(efuse_regs_t *efusex,
                                        uint32_t start,
                                        uint32_t len,
                                        bool use_backup,
                                        uint32_t *data_out)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(efusex != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(data_out != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((len >= 1U) && (len <= EFUSE_RW_CHUNK_SIZE),
                              IM_ERR_INVALID_PARAM);

    ll_efuse_clear_read_done(efusex);
    if (!ll_efuse_start_read(efusex, start, len, use_backup)) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "ll_efuse_start_read rejected efusex=0x%08" PRIxPTR
                " addr=0x%" PRIx32 " blen=%" PRIu32
                " use_backup=%d",
                (uintptr_t)efusex,
                start,
                len,
                use_backup);
        return IM_ERR_INVALID_PARAM;
    }
    IM_LOGD(EFUSE_LOG_PREFIX
            "start read addr=0x%" PRIx32 " len=%" PRIu32 " ctrl=0x%" PRIx32,
            start,
            len,
            ll_efuse_get_ctrl(efusex));

    ret = hal_efuse_wait_until_done(efusex,
                                    ll_efuse_read_done,
                                    EFUSE_READ_TIMEOUT_US,
                                    systick_get_time_us(),
                                    "read",
                                    start,
                                    len,
                                    use_backup);
    if (ret != IM_OK) {
        return ret;
    }

    *data_out = ll_efuse_get_data(efusex);
    /* Clear DATA after capturing the read result. */
    ll_efuse_clear_data(efusex);

    IM_LOGD(EFUSE_LOG_PREFIX
            "read data addr=0x%" PRIx32 " value=0x%" PRIx32 " len=%" PRIu32,
            start,
            *data_out,
            len);

    return IM_OK;
}

static error_code_t hal_efuse_write_word(const hal_efuse_handle_t *handle,
                                         uint32_t start,
                                         uint32_t data,
                                         uint32_t len,
                                         bool use_backup)
{
    efuse_regs_t *efusex;
    error_code_t gpio_ret;
    error_code_t ret;
    uint32_t total_start_time_us;

    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(handle->efusex != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((len >= 1U) && (len <= EFUSE_RW_CHUNK_SIZE),
                              IM_ERR_INVALID_PARAM);

    efusex = handle->efusex;

    if (!hal_gpio_is_pin_valid(handle->gpio_power.gpiox, handle->gpio_power.pin_mask)) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "vddq gpio is not configured handle=0x%08" PRIxPTR
                " start=0x%" PRIx32 " data=0x%" PRIx32
                " len=%" PRIu32 " use_backup=%d",
                (uintptr_t)handle,
                start,
                data,
                len,
                use_backup);
        return IM_ERR_NOT_READY;
    }

    total_start_time_us = systick_get_time_us();

    ret = hal_gpio_write_pin(handle->gpio_power.gpiox,
                             handle->gpio_power.pin_mask,
                             HAL_GPIO_PIN_SET);
    if (ret != IM_OK) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "hal_gpio_write_pin failed ret=%d gpiox=0x%08" PRIxPTR
                " pin_mask=0x%" PRIx32 " pin_state=%d",
                ret,
                (uintptr_t)handle->gpio_power.gpiox,
                handle->gpio_power.pin_mask,
                HAL_GPIO_PIN_SET);
        return ret;
    }
    systick_delay_us(EFUSE_VDDQ_STABLE_DELAY_US);

    ll_efuse_clear_write_done(efusex);
    if (!ll_efuse_start_write(efusex, start, data, len, use_backup)) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "ll_efuse_start_write rejected efusex=0x%08" PRIxPTR
                " addr=0x%" PRIx32 " data=0x%" PRIx32
                " blen=%" PRIu32 " use_backup=%d",
                (uintptr_t)efusex,
                start,
                data,
                len,
                use_backup);
        ret = IM_ERR_INVALID_PARAM;
    } else {
        ret = hal_efuse_wait_until_done(efusex,
                                        ll_efuse_write_done,
                                        EFUSE_WRITE_TIMEOUT_US,
                                        total_start_time_us,
                                        "write",
                                        start,
                                        len,
                                        use_backup);
    }

    gpio_ret = hal_gpio_write_pin(handle->gpio_power.gpiox,
                                  handle->gpio_power.pin_mask,
                                  HAL_GPIO_PIN_RESET);
    ll_efuse_clear_write_done(efusex);

    if ((ret == IM_OK) &&
        ((systick_get_time_us() - total_start_time_us) > EFUSE_WRITE_TIMEOUT_US)) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "write total timeout efusex=0x%08" PRIxPTR
                " timeout_us=%" PRIu32
                " addr=0x%" PRIx32 " len=%" PRIu32 " use_backup=%d",
                (uintptr_t)efusex,
                EFUSE_WRITE_TIMEOUT_US,
                start,
                len,
                use_backup);
        ret = IM_ERR_TIMEOUT;
    }

    if (gpio_ret != IM_OK) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "hal_gpio_write_pin failed ret=%d gpiox=0x%08" PRIxPTR
                " pin_mask=0x%" PRIx32 " pin_state=%d",
                gpio_ret,
                (uintptr_t)handle->gpio_power.gpiox,
                handle->gpio_power.pin_mask,
                HAL_GPIO_PIN_RESET);
        if (ret == IM_OK) {
            return gpio_ret;
        }
    }

    if (ret != IM_OK) {
        return ret;
    }

    IM_LOGD(EFUSE_LOG_PREFIX
            "write data addr=0x%" PRIx32 " value=0x%" PRIx32 " len=%" PRIu32,
            start,
            data,
            len);

    return IM_OK;
}

static error_code_t hal_efuse_read_buffer(efuse_regs_t *efusex,
                                          uint32_t start,
                                          uint8_t *buf_out,
                                          uint32_t len,
                                          bool use_backup)
{
    error_code_t ret;
    uint32_t offset = 0U;

    IM_HAL_PARAM_CHECK_RETURN(efusex != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((buf_out != NULL) || (len == 0U), IM_ERR_INVALID_PARAM);

    while (offset < len) {
        uint32_t chunk_len = len - offset;
        uint32_t data = 0U;

        if (chunk_len > EFUSE_RW_CHUNK_SIZE) {
            chunk_len = EFUSE_RW_CHUNK_SIZE;
        }

        ret = hal_efuse_read_word(efusex,
                                  start + offset,
                                  chunk_len,
                                  use_backup,
                                  &data);
        if (ret != IM_OK) {
            return ret;
        }

        hal_efuse_unpack_bytes(data, &buf_out[offset], chunk_len);
        offset += chunk_len;
    }

    return IM_OK;
}

static error_code_t hal_efuse_write_buffer(const hal_efuse_handle_t *handle,
                                           uint32_t start,
                                           const uint8_t *buf,
                                           uint32_t len,
                                           bool use_backup)
{
    error_code_t ret;
    uint32_t offset = 0U;

    IM_HAL_PARAM_CHECK_RETURN((buf != NULL) || (len == 0U), IM_ERR_INVALID_PARAM);

    while (offset < len) {
        uint32_t chunk_len = len - offset;
        uint32_t data;

        if (chunk_len > EFUSE_RW_CHUNK_SIZE) {
            chunk_len = EFUSE_RW_CHUNK_SIZE;
        }

        data = hal_efuse_pack_bytes(&buf[offset], chunk_len);
        ret = hal_efuse_write_word(handle,
                                   start + offset,
                                   data,
                                   chunk_len,
                                   use_backup);
        if (ret != IM_OK) {
            return ret;
        }

        offset += chunk_len;
    }

    return IM_OK;
}

static error_code_t hal_efuse_validate_segment_buffer(const hal_efuse_segment_info_t *segment,
                                                      const void *buf,
                                                      uint32_t len_bytes)
{
    IM_HAL_PARAM_CHECK_RETURN(segment != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(buf != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((len_bytes > 0U) && (len_bytes <= segment->size_bytes),
                              IM_ERR_INVALID_PARAM);

    return IM_OK;
}

static error_code_t hal_efuse_validate_range(const hal_efuse_segment_info_t *segment,
                                             const void *buf,
                                             uint32_t start_byte,
                                             uint32_t size_bytes)
{
    IM_HAL_PARAM_CHECK_RETURN(segment != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((buf != NULL) || (size_bytes == 0U), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(start_byte <= segment->size_bytes, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(size_bytes <= (segment->size_bytes - start_byte),
                              IM_ERR_INVALID_PARAM);

    return IM_OK;
}

static error_code_t hal_efuse_check_segment_read_allowed(efuse_regs_t *efusex,
                                                         hal_efuse_segment_id_t seg_id)
{
    uint32_t read_protect_bit = 0U;
    uint32_t state;

    IM_HAL_PARAM_CHECK_RETURN(efusex != NULL, IM_ERR_INVALID_PARAM);

    switch (seg_id) {
    case HAL_EFUSE_SEGMENT_USER_KEY:
        read_protect_bit = EFUSE_STATE_USER_KEY_RD;
        break;
    case HAL_EFUSE_SEGMENT_OS_KEY:
        read_protect_bit = EFUSE_STATE_OSKEY_RD;
        break;
    default:
        return IM_OK;
    }

    state = ll_efuse_get_state(efusex);
    if ((state & read_protect_bit) != 0U) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "read is protected segment=%s seg_id=%d state=0x%08" PRIx32
                " read_protect_bit=0x%08" PRIx32,
                hal_efuse_get_segment_name(seg_id),
                seg_id,
                state,
                read_protect_bit);
        return IM_ERR_UNSUPPORTED;
    }

    return IM_OK;
}

static error_code_t hal_efuse_check_segment_write_allowed(efuse_regs_t *efusex,
                                                          const hal_efuse_segment_info_t *segment,
                                                          bool use_backup)
{
    uint32_t state;

    IM_HAL_PARAM_CHECK_RETURN(efusex != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(segment != NULL, IM_ERR_INVALID_PARAM);

    if (!segment->is_write_supported) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "segment does not support write efusex=0x%08" PRIxPTR
                " segment=0x%08" PRIxPTR " use_backup=%d",
                (uintptr_t)efusex,
                (uintptr_t)segment,
                use_backup);
        return IM_ERR_UNSUPPORTED;
    }

    if ((segment->protect_source == HAL_EFUSE_PROTECT_NONE) ||
        (segment->protect_bit == 0U)) {
        return IM_OK;
    }

    switch (segment->protect_source) {
    case HAL_EFUSE_PROTECT_STATE:
        state = ll_efuse_get_state(efusex);
        break;
    case HAL_EFUSE_PROTECT_PSRAM_STATE:
        state = ll_efuse_get_psram_state(efusex);
        break;
    default:
        IM_LOGE(EFUSE_LOG_PREFIX
                "invalid protect source efusex=0x%08" PRIxPTR
                " segment=0x%08" PRIxPTR " use_backup=%d",
                (uintptr_t)efusex,
                (uintptr_t)segment,
                use_backup);
        return IM_ERR_INVALID_PARAM;
    }

    if ((state & segment->protect_bit) != 0U) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "segment is protected efusex=0x%08" PRIxPTR
                " segment=0x%08" PRIxPTR " use_backup=%d",
                (uintptr_t)efusex,
                (uintptr_t)segment,
                use_backup);
        return IM_ERR_UNSUPPORTED;
    }

    return IM_OK;
}

static error_code_t hal_efuse_calculate_adj(uint32_t ps,
                                            uint32_t base_cycles,
                                            uint32_t step_cycles,
                                            uint32_t min_time_ps,
                                            uint32_t max_value,
                                            uint32_t *value_out)
{
    uint32_t i;

    IM_HAL_PARAM_CHECK_RETURN(value_out != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(step_cycles != 0U, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(ps != 0U, IM_ERR_INVALID_PARAM);

    for (i = 0U; i <= max_value; ++i) {
        uint64_t cycles = (uint64_t)base_cycles +
                          ((uint64_t)i * (uint64_t)step_cycles);
        uint64_t time_ps = cycles * (uint64_t)ps;

        /* SPEC states the cycle-time products as ">=", so the exact boundary
         * satisfies the constraint instead of pushing the search one step up. */
        if (time_ps >= (uint64_t)min_time_ps) {
            *value_out = i;
            return IM_OK;
        }
    }

    IM_LOGE(EFUSE_LOG_PREFIX
            "calculate adj failed ps=%" PRIu32
            " base_cycles=%" PRIu32
            " step_cycles=%" PRIu32
            " min_time_ps=%" PRIu32
            " max_value=%" PRIu32
            " value_out=0x%08" PRIxPTR,
            ps,
            base_cycles,
            step_cycles,
            min_time_ps,
            max_value,
            (uintptr_t)value_out);
    return IM_ERR_INVALID_PARAM;
}

static error_code_t hal_efuse_calculate_wr_strobe(uint32_t ps,
                                                  uint32_t wr_adj,
                                                  int32_t *value_out)
{
    int32_t i;

    IM_HAL_PARAM_CHECK_RETURN(value_out != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(ps != 0U, IM_ERR_INVALID_PARAM);

    for (i = EFUSE_CFG_WR_STROBE_MIN; i <= EFUSE_CFG_WR_STROBE_MAX; ++i) {
        int64_t cycles = (int64_t)wr_adj + (int64_t)i +
                         (int64_t)EFUSE_WR_STROBE_FIXED_CYCLES;
        uint64_t time_ps = cycles * (uint64_t)ps;

        if ((time_ps >= EFUSE_WR_STROBE_MIN_TIME_PS) &&
            (time_ps <= EFUSE_WR_STROBE_MAX_TIME_PS)) {
            *value_out = i;
            return IM_OK;
        }
    }

    return IM_ERR_INVALID_PARAM;
}

static error_code_t hal_efuse_calculate_rd_strobe(uint32_t ps,
                                                  uint32_t rd_adj,
                                                  int32_t *value_out)
{
    int32_t i;

    IM_HAL_PARAM_CHECK_RETURN(value_out != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(ps != 0U, IM_ERR_INVALID_PARAM);

    for (i = EFUSE_CFG_RD_STROBE_MIN; i <= EFUSE_CFG_RD_STROBE_MAX; ++i) {
        uint64_t cycles = (uint64_t)rd_adj +
                          (uint64_t)(EFUSE_RD_STROBE_BASE_OFFSET_CYCLES +
                                     (i * EFUSE_RD_STROBE_STEP_CYCLES));
        uint64_t time_ps = cycles * (uint64_t)ps;

        if (time_ps >= (uint64_t)EFUSE_RD_STROBE_MIN_TIME_PS) {
            *value_out = i;
            return IM_OK;
        }
    }

    return IM_ERR_INVALID_PARAM;
}

efuse_regs_t *hal_efuse_get_instance(void)
{
    return EFUSE;
}

error_code_t hal_efuse_handle_init(hal_efuse_handle_t *handle,
                                   efuse_regs_t *efusex,
                                   const hal_efuse_gpio_t *gpio_power)
{
    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(efusex != NULL, IM_ERR_INVALID_PARAM);
    /* gpio_power may be NULL: a read-only handle does not need the VDDQ pin. */
    IM_HAL_PARAM_CHECK_RETURN((gpio_power == NULL) ||
                              hal_gpio_is_pin_valid(gpio_power->gpiox,
                                                    gpio_power->pin_mask),
                              IM_ERR_INVALID_PARAM);

    if (handle->is_initialized) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "handle is already initialized handle=0x%08" PRIxPTR
                " efusex=0x%08" PRIxPTR " gpio_power=0x%08" PRIxPTR,
                (uintptr_t)handle,
                (uintptr_t)efusex,
                (uintptr_t)gpio_power);
        return IM_ERR_BUSY;
    }

    handle->efusex = efusex;
    if (gpio_power == NULL) {
        handle->gpio_power.gpiox = NULL;
        handle->gpio_power.pin_mask = 0U;
    } else {
        handle->gpio_power = *gpio_power;
    }
    handle->is_initialized = true;
    handle->is_timing_ready = false;
    return IM_OK;
}

error_code_t hal_efuse_handle_deinit(hal_efuse_handle_t *handle)
{
    error_code_t ret = IM_OK;

    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);

    if (handle->is_initialized) {
        if (handle->gpio_power.gpiox == NULL) {
            /* Read-only handle initialized without a VDDQ pin: nothing to drive. */
        } else if (hal_gpio_is_pin_valid(handle->gpio_power.gpiox,
                                         handle->gpio_power.pin_mask)) {
            ret = hal_gpio_write_pin(handle->gpio_power.gpiox,
                                     handle->gpio_power.pin_mask,
                                     HAL_GPIO_PIN_RESET);
            if (ret != IM_OK) {
                IM_LOGW(EFUSE_LOG_PREFIX "disable VDDQ gpio failed during deinit ret=%d",
                        ret);
            }
        } else {
            IM_LOGW(EFUSE_LOG_PREFIX "skip VDDQ gpio disable during deinit: invalid gpio");
            ret = IM_ERR_NOT_READY;
        }
    }

    handle->efusex = NULL;
    handle->gpio_power.gpiox = NULL;
    handle->gpio_power.pin_mask = 0U;
    handle->is_initialized = false;
    handle->is_timing_ready = false;
    return ret;
}

bool hal_efuse_segment_is_valid(hal_efuse_segment_id_t seg_id)
{
    return (seg_id >= HAL_EFUSE_SEGMENT_CHIP_ID) &&
           (seg_id < HAL_EFUSE_SEGMENT_ID_COUNT);
}

const hal_efuse_segment_info_t *hal_efuse_get_segment_info(hal_efuse_segment_id_t seg_id)
{
    if (!hal_efuse_segment_is_valid(seg_id)) {
        return NULL;
    }

    return &s_efuse_segments[seg_id];
}

const char *hal_efuse_get_segment_name(hal_efuse_segment_id_t seg_id)
{
    const hal_efuse_segment_info_t *segment = hal_efuse_get_segment_info(seg_id);

    return (segment != NULL) ? segment->name : "UNKNOWN";
}

error_code_t hal_efuse_segment_is_protected(const hal_efuse_handle_t *handle,
                                            hal_efuse_segment_id_t seg_id,
                                            bool *is_protected)
{
    const hal_efuse_segment_info_t *segment;
    uint32_t state;
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(is_protected != NULL, IM_ERR_INVALID_PARAM);
    *is_protected = false;

    ret = hal_efuse_require_ready_context(handle);
    if (ret != IM_OK) {
        return ret;
    }

    segment = hal_efuse_get_segment_info(seg_id);
    IM_HAL_PARAM_CHECK_RETURN(segment != NULL, IM_ERR_INVALID_PARAM);

    if ((segment->protect_source == HAL_EFUSE_PROTECT_NONE) ||
        (segment->protect_bit == 0U)) {
        return IM_OK;
    }

    switch (segment->protect_source) {
    case HAL_EFUSE_PROTECT_STATE:
        state = ll_efuse_get_state(handle->efusex);
        break;
    case HAL_EFUSE_PROTECT_PSRAM_STATE:
        state = ll_efuse_get_psram_state(handle->efusex);
        break;
    default:
        return IM_ERR_INVALID_PARAM;
    }

    *is_protected = ((state & segment->protect_bit) != 0U);
    return IM_OK;
}

error_code_t hal_efuse_regs_dump(const hal_efuse_handle_t *handle)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_EFUSE_ENABLE_DEBUG_HELPERS)
    efuse_regs_t *efusex;
    error_code_t ret;

    ret = hal_efuse_require_ready_context(handle);
    if (ret != IM_OK) {
        return ret;
    }

    efusex = handle->efusex;

    IM_LOGI("EFUSE register dump begin");
    IM_LOGI("EFUSE addr:   0x%08" PRIxPTR, (uintptr_t)efusex);

    hal_efuse_dump_reg(0x000U, "CTRL", ll_efuse_get_ctrl(efusex));
    hal_efuse_dump_reg(0x004U, "CFG", ll_efuse_get_cfg(efusex));
    hal_efuse_dump_reg(0x008U, "STATE", ll_efuse_get_state(efusex));
    hal_efuse_dump_reg(0x00CU, "DATA", ll_efuse_get_data(efusex));
    hal_efuse_dump_skipped_reg(0x010U, "SPEEN");
    hal_efuse_dump_reg(0x014U, "SPESEG", ll_efuse_get_speseg(efusex));
    hal_efuse_dump_reg(0x018U, "PSRAM_STATE", ll_efuse_get_psram_state(efusex));

    IM_LOGI("EFUSE register dump end");
    return IM_OK;
#else
    (void)handle;
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t hal_efuse_segment_mapped_read(uint32_t start_byte,
                                           uint8_t *buf_out,
                                           uint32_t len_bytes)
{
    uint32_t first_word;
    uint32_t last_word;
    uint32_t word_offset;

    IM_HAL_PARAM_CHECK_RETURN(buf_out != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((len_bytes > 0U) &&
                                  (start_byte < EFUSE_MAPPED_WINDOW_SIZE),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(len_bytes <= (EFUSE_MAPPED_WINDOW_SIZE - start_byte),
                              IM_ERR_INVALID_PARAM);

    first_word = start_byte & ~0x3U;
    last_word = (start_byte + len_bytes - 1U) & ~0x3U;

    for (word_offset = first_word; word_offset <= last_word; word_offset += 4U) {
        uint32_t value = im_mmio_read_32(EFUSE_MAPPED_IOBASE + word_offset);
        uint32_t byte_in_word;

        for (byte_in_word = 0U; byte_in_word < 4U; ++byte_in_word) {
            uint32_t offset = word_offset + byte_in_word;

            if ((offset >= start_byte) && (offset < (start_byte + len_bytes))) {
                buf_out[offset - start_byte] =
                    (uint8_t)((value >> (8U * byte_in_word)) & 0xFFU);
            }
        }
    }

    return IM_OK;
}

error_code_t hal_efuse_read_segment_ex(const hal_efuse_handle_t *handle,
                                       hal_efuse_segment_id_t seg_id,
                                       uint8_t *buf_out,
                                       uint32_t len_bytes,
                                       bool use_backup)
{
    efuse_regs_t *efusex;
    const hal_efuse_segment_info_t *segment;
    error_code_t ret;

    ret = hal_efuse_require_ready_context(handle);
    if (ret != IM_OK) {
        return ret;
    }

    segment = hal_efuse_get_segment_info(seg_id);
    IM_HAL_PARAM_CHECK_RETURN(segment != NULL, IM_ERR_INVALID_PARAM);
    efusex = handle->efusex;

    ret = hal_efuse_validate_segment_buffer(segment, buf_out, len_bytes);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_efuse_prepare_segment_access(efusex, segment);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_efuse_check_segment_read_allowed(efusex, seg_id);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_efuse_read_buffer(efusex,
                                segment->start_byte,
                                buf_out,
                                len_bytes,
                                use_backup);

    return ret;
}

error_code_t hal_efuse_read_segment(const hal_efuse_handle_t *handle,
                                    hal_efuse_segment_id_t seg_id,
                                    uint8_t *buf_out,
                                    uint32_t len_bytes)
{
    return hal_efuse_read_segment_ex(handle, seg_id, buf_out, len_bytes, false);
}

error_code_t hal_efuse_read_ex(const hal_efuse_handle_t *handle,
                               hal_efuse_segment_id_t seg_id,
                               uint32_t start_byte,
                               uint32_t size_bytes,
                               uint8_t *buf_out,
                               bool use_backup)
{
    const hal_efuse_segment_info_t *segment;
    uint8_t save_buf[EFUSE_SEG_MAX_SIZE] = {0};
    error_code_t ret;
    uint32_t segment_size_bytes;

    ret = hal_efuse_require_ready_context(handle);
    if (ret != IM_OK) {
        return ret;
    }

    segment = hal_efuse_get_segment_info(seg_id);
    IM_HAL_PARAM_CHECK_RETURN(segment != NULL, IM_ERR_INVALID_PARAM);

    ret = hal_efuse_validate_range(segment, buf_out, start_byte, size_bytes);
    if (ret != IM_OK) {
        return ret;
    }

    if (size_bytes == 0U) {
        return IM_OK;
    }

    segment_size_bytes = segment->size_bytes;
    ret = hal_efuse_read_segment_ex(handle,
                                    seg_id,
                                    save_buf,
                                    segment_size_bytes,
                                    use_backup);
    if (ret != IM_OK) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "hal_efuse_read_segment_ex failed ret=%d"
                " handle=0x%08" PRIxPTR " seg_id=%d"
                " buf_out=0x%08" PRIxPTR " len_bytes=%" PRIu32
                " use_backup=%d",
                ret,
                (uintptr_t)handle,
                seg_id,
                (uintptr_t)save_buf,
                segment_size_bytes,
                use_backup);
        return ret;
    }

    memcpy(buf_out, &save_buf[start_byte], (size_t)size_bytes);
    return IM_OK;
}

error_code_t hal_efuse_read(const hal_efuse_handle_t *handle,
                            hal_efuse_segment_id_t seg_id,
                            uint32_t start_byte,
                            uint32_t size_bytes,
                            uint8_t *buf_out)
{
    return hal_efuse_read_ex(handle, seg_id, start_byte, size_bytes, buf_out, false);
}

error_code_t hal_efuse_write_segment_ex(const hal_efuse_handle_t *handle,
                                        hal_efuse_segment_id_t seg_id,
                                        const uint8_t *buf,
                                        uint32_t len_bytes,
                                        bool use_backup)
{
    efuse_regs_t *efusex;
    const hal_efuse_segment_info_t *segment;
    uint8_t read_buf[EFUSE_SEG_MAX_SIZE] = {0};
    uint8_t write_buf[EFUSE_SEG_MAX_SIZE] = {0};
    uint8_t expected_buf[EFUSE_SEG_MAX_SIZE] = {0};
    uint8_t verify_buf[EFUSE_SEG_MAX_SIZE] = {0};
    error_code_t ret;
    uint32_t i;
    bool need_write = false;

    ret = hal_efuse_require_ready_context(handle);
    if (ret != IM_OK) {
        return ret;
    }

    segment = hal_efuse_get_segment_info(seg_id);
    IM_HAL_PARAM_CHECK_RETURN(segment != NULL, IM_ERR_INVALID_PARAM);
    efusex = handle->efusex;

    ret = hal_efuse_validate_segment_buffer(segment, buf, len_bytes);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_efuse_read_segment_ex(handle,
                                    seg_id,
                                    read_buf,
                                    len_bytes,
                                    use_backup);
    if (ret != IM_OK) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "hal_efuse_read_segment_ex failed ret=%d"
                " handle=0x%08" PRIxPTR " seg_id=%d"
                " buf_out=0x%08" PRIxPTR " len_bytes=%" PRIu32
                " use_backup=%d",
                ret,
                (uintptr_t)handle,
                seg_id,
                (uintptr_t)read_buf,
                len_bytes,
                use_backup);
        return ret;
    }

    for (i = 0U; i < len_bytes; ++i) {
        uint8_t old_value = read_buf[i];
        uint8_t new_value = buf[i];
        uint8_t program_value = (uint8_t)(new_value & (uint8_t)(~old_value));

        write_buf[i] = program_value;
        expected_buf[i] = (uint8_t)(old_value | new_value);
        if (program_value != 0U) {
            need_write = true;
        }
    }

    ret = hal_efuse_check_segment_write_allowed(efusex, segment, use_backup);
    if (ret != IM_OK) {
        return ret;
    }

    if (need_write) {
        ret = hal_efuse_prepare_segment_access(efusex, segment);
        if (ret != IM_OK) {
            return ret;
        }

        ret = hal_efuse_write_buffer(handle,
                                     segment->start_byte,
                                     write_buf,
                                     len_bytes,
                                     use_backup);
        if (ret != IM_OK) {
            IM_LOGE(EFUSE_LOG_PREFIX
                    "hal_efuse_write_buffer failed ret=%d"
                    " handle=0x%08" PRIxPTR " start=0x%" PRIx32
                    " buf=0x%08" PRIxPTR " len=%" PRIu32
                    " use_backup=%d",
                    ret,
                    (uintptr_t)handle,
                    segment->start_byte,
                    (uintptr_t)write_buf,
                    len_bytes,
                    use_backup);
            return ret;
        }
    }

    ret = hal_efuse_prepare_segment_access(efusex, segment);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_efuse_read_buffer(efusex,
                                segment->start_byte,
                                verify_buf,
                                len_bytes,
                                use_backup);
    if (ret != IM_OK) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "hal_efuse_read_buffer failed ret=%d"
                " efusex=0x%08" PRIxPTR " start=0x%" PRIx32
                " buf_out=0x%08" PRIxPTR " len=%" PRIu32
                " use_backup=%d",
                ret,
                (uintptr_t)efusex,
                segment->start_byte,
                (uintptr_t)verify_buf,
                len_bytes,
                use_backup);
        return ret;
    }

    if (memcmp(verify_buf, expected_buf, (size_t)len_bytes) != 0) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "verify failed handle=0x%08" PRIxPTR
                " seg_id=%d buf=0x%08" PRIxPTR
                " len_bytes=%" PRIu32 " use_backup=%d",
                (uintptr_t)handle,
                seg_id,
                (uintptr_t)buf,
                len_bytes,
                use_backup);
        return IM_ERR_IO;
    }

    return IM_OK;
}

error_code_t hal_efuse_write_segment(const hal_efuse_handle_t *handle,
                                     hal_efuse_segment_id_t seg_id,
                                     const uint8_t *buf,
                                     uint32_t len_bytes)
{
    return hal_efuse_write_segment_ex(handle, seg_id, buf, len_bytes, false);
}

error_code_t hal_efuse_write_ex(const hal_efuse_handle_t *handle,
                                hal_efuse_segment_id_t seg_id,
                                const uint8_t *buf,
                                uint32_t start_byte,
                                uint32_t size_bytes,
                                bool use_backup)
{
    efuse_regs_t *efusex;
    const hal_efuse_segment_info_t *segment;
    uint8_t read_buf[EFUSE_SEG_MAX_SIZE] = {0};
    uint8_t write_buf[EFUSE_SEG_MAX_SIZE] = {0};
    uint8_t expected_buf[EFUSE_SEG_MAX_SIZE] = {0};
    uint8_t verify_buf[EFUSE_SEG_MAX_SIZE] = {0};
    error_code_t ret;
    uint32_t segment_size_bytes;
    uint32_t i;
    bool need_write = false;

    ret = hal_efuse_require_ready_context(handle);
    if (ret != IM_OK) {
        return ret;
    }

    segment = hal_efuse_get_segment_info(seg_id);
    IM_HAL_PARAM_CHECK_RETURN(segment != NULL, IM_ERR_INVALID_PARAM);
    efusex = handle->efusex;

    ret = hal_efuse_validate_range(segment, buf, start_byte, size_bytes);
    if (ret != IM_OK) {
        return ret;
    }

    if (size_bytes == 0U) {
        return IM_OK;
    }

    segment_size_bytes = segment->size_bytes;
    ret = hal_efuse_read_segment_ex(handle,
                                    seg_id,
                                    read_buf,
                                    segment_size_bytes,
                                    use_backup);
    if (ret != IM_OK) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "hal_efuse_read_segment_ex failed ret=%d"
                " handle=0x%08" PRIxPTR " seg_id=%d"
                " buf_out=0x%08" PRIxPTR " len_bytes=%" PRIu32
                " use_backup=%d",
                ret,
                (uintptr_t)handle,
                seg_id,
                (uintptr_t)read_buf,
                segment_size_bytes,
                use_backup);
        return ret;
    }

    memcpy(expected_buf, read_buf, (size_t)segment_size_bytes);
    for (i = 0U; i < size_bytes; ++i) {
        uint8_t old_value = read_buf[start_byte + i];
        uint8_t new_value = buf[i];
        uint8_t program_value = (uint8_t)(new_value & (uint8_t)(~old_value));

        write_buf[start_byte + i] = program_value;
        expected_buf[start_byte + i] = (uint8_t)(old_value | new_value);
        if (program_value != 0U) {
            need_write = true;
        }
    }

    ret = hal_efuse_check_segment_write_allowed(efusex, segment, use_backup);
    if (ret != IM_OK) {
        return ret;
    }

    if (need_write) {
        ret = hal_efuse_prepare_segment_access(efusex, segment);
        if (ret != IM_OK) {
            return ret;
        }

        ret = hal_efuse_write_buffer(handle,
                                     segment->start_byte + start_byte,
                                     &write_buf[start_byte],
                                     size_bytes,
                                     use_backup);
        if (ret != IM_OK) {
            IM_LOGE(EFUSE_LOG_PREFIX
                    "hal_efuse_write_buffer failed ret=%d"
                    " handle=0x%08" PRIxPTR " start=0x%" PRIx32
                    " buf=0x%08" PRIxPTR " len=%" PRIu32
                    " use_backup=%d",
                    ret,
                    (uintptr_t)handle,
                    segment->start_byte + start_byte,
                    (uintptr_t)&write_buf[start_byte],
                    size_bytes,
                    use_backup);
            return ret;
        }
    }

    ret = hal_efuse_prepare_segment_access(efusex, segment);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_efuse_read_buffer(efusex,
                                segment->start_byte + start_byte,
                                verify_buf,
                                size_bytes,
                                use_backup);
    if (ret != IM_OK) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "hal_efuse_read_buffer failed ret=%d"
                " efusex=0x%08" PRIxPTR " start=0x%" PRIx32
                " buf_out=0x%08" PRIxPTR " len=%" PRIu32
                " use_backup=%d",
                ret,
                (uintptr_t)efusex,
                segment->start_byte + start_byte,
                (uintptr_t)verify_buf,
                size_bytes,
                use_backup);
        return ret;
    }

    if (memcmp(verify_buf, &expected_buf[start_byte], (size_t)size_bytes) != 0) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "verify failed handle=0x%08" PRIxPTR
                " seg_id=%d buf=0x%08" PRIxPTR
                " start_byte=%" PRIu32 " size_bytes=%" PRIu32
                " use_backup=%d",
                (uintptr_t)handle,
                seg_id,
                (uintptr_t)buf,
                start_byte,
                size_bytes,
                use_backup);
        return IM_ERR_IO;
    }

    return IM_OK;
}

error_code_t hal_efuse_write(const hal_efuse_handle_t *handle,
                             hal_efuse_segment_id_t seg_id,
                             const uint8_t *buf,
                             uint32_t start_byte,
                             uint32_t size_bytes)
{
    return hal_efuse_write_ex(handle, seg_id, buf, start_byte, size_bytes, false);
}

error_code_t hal_efuse_set_timing(hal_efuse_handle_t *handle, uint32_t rate_hz)
{
    efuse_regs_t *efusex;
    uint64_t ps_ull;
    uint32_t ps;
    uint32_t rd_adj = 0U;
    uint32_t wr_adj = 0U;
    int32_t rd_strobe = 0;
    int32_t wr_strobe = 0;
    uint32_t val;
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(rate_hz != 0U, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(rate_hz >= EFUSE_MIN_RATE_HZ, IM_ERR_INVALID_PARAM);

    if (!handle->is_initialized) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "context is not initialized handle=0x%08" PRIxPTR
                " rate_hz=%" PRIu32,
                (uintptr_t)handle,
                rate_hz);
        return IM_ERR_NOT_READY;
    }

    if (handle->efusex == NULL) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "efuse register block is not configured handle=0x%08" PRIxPTR
                " rate_hz=%" PRIu32,
                (uintptr_t)handle,
                rate_hz);
        return IM_ERR_NOT_READY;
    }

    efusex = handle->efusex;

    ps_ull = EFUSE_PS_PER_SECOND / (uint64_t)rate_hz;
    IM_HAL_PARAM_CHECK_RETURN(ps_ull <= (uint64_t)UINT32_MAX, IM_ERR_INVALID_PARAM);
    ps = (uint32_t)ps_ull;
    IM_HAL_PARAM_CHECK_RETURN(ps != 0U, IM_ERR_INVALID_PARAM);

    IM_LOGD(EFUSE_LOG_PREFIX "timing input rate_hz=%" PRIu32 " period_ps=%" PRIu32,
            rate_hz,
            ps);

    ret = hal_efuse_calculate_adj(ps,
                                  EFUSE_RD_ADJ_BASE_CYCLES,
                                  EFUSE_RD_ADJ_STEP_CYCLES,
                                  EFUSE_RD_ADJ_MIN_TIME_PS,
                                  (EFUSE_CFG_RD_ADJ_MASK >> EFUSE_CFG_RD_ADJ_SHIFT),
                                  &rd_adj);
    if (ret != IM_OK) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "hal_efuse_calculate_adj failed ret=%d"
                " ps=%" PRIu32 " base_cycles=%" PRIu32
                " step_cycles=%" PRIu32 " min_time_ps=%" PRIu32
                " max_value=%" PRIu32 " rd_adj=%" PRIu32,
                ret,
                ps,
                (uint32_t)EFUSE_RD_ADJ_BASE_CYCLES,
                (uint32_t)EFUSE_RD_ADJ_STEP_CYCLES,
                (uint32_t)EFUSE_RD_ADJ_MIN_TIME_PS,
                (uint32_t)(EFUSE_CFG_RD_ADJ_MASK >> EFUSE_CFG_RD_ADJ_SHIFT),
                rd_adj);
        return ret;
    }

    ret = hal_efuse_calculate_adj(ps,
                                  EFUSE_WR_ADJ_BASE_CYCLES,
                                  EFUSE_WR_ADJ_STEP_CYCLES,
                                  EFUSE_WR_ADJ_MIN_TIME_PS,
                                  (EFUSE_CFG_WR_ADJ_MASK >> EFUSE_CFG_WR_ADJ_SHIFT),
                                  &wr_adj);
    if (ret != IM_OK) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "hal_efuse_calculate_adj failed ret=%d"
                " ps=%" PRIu32 " base_cycles=%" PRIu32
                " step_cycles=%" PRIu32 " min_time_ps=%" PRIu32
                " max_value=%" PRIu32 " wr_adj=%" PRIu32,
                ret,
                ps,
                (uint32_t)EFUSE_WR_ADJ_BASE_CYCLES,
                (uint32_t)EFUSE_WR_ADJ_STEP_CYCLES,
                (uint32_t)EFUSE_WR_ADJ_MIN_TIME_PS,
                (uint32_t)(EFUSE_CFG_WR_ADJ_MASK >> EFUSE_CFG_WR_ADJ_SHIFT),
                wr_adj);
        return ret;
    }

    ret = hal_efuse_calculate_rd_strobe(ps, rd_adj, &rd_strobe);
    if (ret != IM_OK) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "hal_efuse_calculate_rd_strobe failed ret=%d"
                " ps=%" PRIu32 " rd_adj=%" PRIu32
                " rd_strobe=%" PRId32,
                ret,
                ps,
                rd_adj,
                rd_strobe);
        return ret;
    }

    ret = hal_efuse_calculate_wr_strobe(ps, wr_adj, &wr_strobe);
    if (ret != IM_OK) {
        IM_LOGE(EFUSE_LOG_PREFIX
                "hal_efuse_calculate_wr_strobe failed ret=%d"
                " ps=%" PRIu32 " wr_adj=%" PRIu32
                " wr_strobe=%" PRId32,
                ret,
                ps,
                wr_adj,
                wr_strobe);
        return ret;
    }
    IM_LOGD(EFUSE_LOG_PREFIX
            "timing rd_adj=%" PRIu32 " rd_strobe=%" PRId32
            " wr_adj=%" PRIu32 " wr_strobe=%" PRId32,
            rd_adj,
            rd_strobe,
            wr_adj,
            wr_strobe);

    /*
     * Reset auto-read may already have completed and consumed RD_DONE in SPL
     * before the application configures timing again. RDEN/WREN being clear is
     * the condition that matters here; each later read clears RD_DONE and
     * starts a fresh transaction.
     */
    ret = hal_efuse_check_controller_idle(efusex);
    if (ret != IM_OK) {
        return ret;
    }

    val = ll_efuse_get_cfg(efusex);
    val = im_field_write_32(val,
                            EFUSE_CFG_RD_ADJ_MASK,
                            EFUSE_CFG_RD_ADJ_SHIFT,
                            rd_adj);
    val = (val & ~EFUSE_CFG_RD_STROBE_MASK) | EFUSE_CFG_RD_STROBE(rd_strobe);
    val = im_field_write_32(val,
                            EFUSE_CFG_WR_ADJ_MASK,
                            EFUSE_CFG_WR_ADJ_SHIFT,
                            wr_adj);
    val = (val & ~EFUSE_CFG_WR_STROBE_MASK) | EFUSE_CFG_WR_STROBE(wr_strobe);

    IM_LOGD(EFUSE_LOG_PREFIX "cfg value=0x%" PRIx32, val);
    ll_efuse_set_cfg(efusex, val);

    handle->is_timing_ready = true;
    return IM_OK;
}
