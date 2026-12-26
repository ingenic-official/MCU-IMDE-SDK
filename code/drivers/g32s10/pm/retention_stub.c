/*
 * V1 retention-control and recovery helpers.
 *
 * The entry helper runs from retained SRAM on V1 after the LP/RT clock switch.
 * The recovery path runs from the retained V0 SRAM image on the V1 core after
 * HP power-on reset; BootROM enters through AON_SWC1 without restoring the CPM
 * clock tree. Recovery restores the PLL/divider and PSRAM controller state,
 * clears AON_RETENTION, exits PSRAM half-sleep, then jumps through AON_SWC2 to
 * restore the saved V1 CPU context. This path intentionally bypasses the
 * normal SPL/cold-boot entry. Direct register access is required here because
 * the normal runtime, stack, and HAL state do not exist yet; regular PM paths
 * must use the AON/CPM HAL interfaces.
 */

#include "base.h"
#include "cpm_regs.h"
#include "gpio_regs.h"

#include <stdbool.h>
#include <stdint.h>

#define V1_RET_MAGIC 0x52545431U /* 'RTT1' */

/* PSRAM controller registers. */
#define PSRAM_LOW_POWER_CTRL    0x24U
#define PSRAM_INITIAL_STATUS    0x60U
#define PSRAM_IDLE_WAIT         0x64U
#define PSRAM_MAIN_FSM_STATE    0x9CU
#define PSRAM_INTR_STATUS       0xA8U
#define PSRAM_CR_CTRL_REG       0x00U
#define PSRAM_CR_SERVICE_REG    0x10U
#define PSRAM_CR_DLL_LOCK_CTRL  0x18U
#define PSRAM_CR_DLL_DELAY_CTRL 0x1CU

#define PSRAM_FORCE_EXIT_HS     (1U << 2)
#define PSRAM_FORCE_ENTRY_HS    (1U << 0)
#define PSRAM_HS_INITIAL        (1U << 2)
#define PSRAM_DISABLE_ENTRY_HS  (1UL << 31)
#define PSRAM_HS_STATE          0x6U
#define PSRAM_AVAILABLE_STATE   0x4U
#define PSRAM_FSM_MASK          0x7U
#define PSRAM_CTR_INIT_DOWN     (1U << 2)
#define PSRAM_INITIAL_DONE_MASK_AP32 0x7U
#define PSRAM_INITIAL_DONE_MASK_HS   0xFU

#define PSRAM_ACCESS_CTRL       0x12200FE0U
#define PSRAM_ACCESS_BIT        (1U << 20)

#define V1_RSTUB_UARTCDR_EXCLK \
    (((uint32_t)CPM_UART_CLOCK_SOURCE_EXCLK << MODULE_CLOCK_CS_SHIFT) | \
     (1U << UARTCDR_EXCLK_EN_BIT))

/* CPM clock restore masks, matching the old SDK pm_pll.c. */
#define CDR_BUSY                28U
#define CDR_CE                  29U

#define CPCCR_DIV_MSK           0x000FFFFFU
#define CPCCR_SRC_MSK           0xFF000000U
#define CPCCR_CE_MSK            (0x7U << 20)

#define CPCCR1_DIV_MSK          (((0x1U << 29) | (0xFU << 24)) | \
                                 ((0x1U << 8) | (0xFU << 4)))
#define CPCCR1_SRC_MSK          ((0x3U << 30) | (0x3U << 9))
#define CPCCR1_CE_MSK           ((0x1U << 29) | (0x1U << 8))

#define PSRAMCDR_SRC_MSK        (0x3U << 30)
#define PSRAMCDR_DIV_MSK        0xFU

#define DLL_LOCK_WDLL_DELAY_SHIFT   8U
#define DLL_LOCK_WDLL_STATUS_BIT    15U
#define DLL_LOCK_RDLL0_DELAY_SHIFT  16U
#define DLL_LOCK_RDLL0_STATUS_BIT   23U
#define DLL_LOCK_RDLL1_DELAY_SHIFT  24U
#define DLL_LOCK_RDLL1_STATUS_BIT   31U
#define DLL_DELAY_RDLL1_SHIFT       3U
#define DLL_DELAY_RDLL0_SHIFT       13U
#define DLL_DELAY_WDLL_SHIFT        23U
#define DLL_LOCK_DELAY_MASK         0x7U
#define DLL_DELAY_VALUE_MASK        0xFFU

#define V1_PM_HANDSHAKE_RESUME       0xFFU

typedef struct {
    uint32_t apll_mnod;
    uint32_t mpll_mnod;
    uint32_t cpccr;
    uint32_t cpccr1;
    uint32_t psramcdr;
} v1_rstub_clk_ctx_t;

typedef struct {
    uint32_t cfg_reg;         /* 0x04 */
    uint32_t tpu;             /* 0x28 */
    uint32_t trst;            /* 0x2C */
    uint32_t tcem;            /* 0x30 */
    uint32_t ths_init;        /* 0x34 */
    uint32_t tdpd_init;       /* 0x38 */
    uint32_t ths;             /* 0x68 */
    uint32_t txphs;           /* 0x6C */
    uint32_t txhs;            /* 0x70 */
    uint32_t tdpd;            /* 0x74 */
    uint32_t txpdpd;          /* 0x78 */
    uint32_t txdpd;           /* 0x7C */
    uint32_t command_timing;  /* 0x58 */
    uint32_t rw_latency;      /* 0x5C */
    uint32_t mr_init;         /* 0x3C */
    uint32_t csn_dummy;       /* 0x84 */
    uint32_t tcqlz;           /* 0x80 */
    uint32_t rwds_ctrl;       /* 0x88 */
    uint32_t memory_special;  /* 0xA4 */
    uint32_t trp;             /* 0x90 */
    uint32_t trwr;            /* 0x94 */
    uint32_t idle_wait;       /* 0x64 */
} v1_rstub_psram_cfg_t;

typedef struct {
    uint32_t interrupt_select;
    uint32_t mask;
    uint32_t pattern_1;
    uint32_t pattern_0;
} v1_rstub_gpio_ctx_t;

typedef struct {
    v1_rstub_clk_ctx_t clk;
    v1_rstub_gpio_ctx_t gpio;
    v1_rstub_psram_cfg_t psram;
    uint32_t magic;
} v1_retention_ctx_t;

__attribute__((section(".retention_stub.data"), used))
static volatile v1_retention_ctx_t s_retention_ctx;

static inline uint32_t v1_rstub_psram_read(uint32_t offset)
{
    return *(volatile uint32_t *)(uintptr_t)(PSRAM_IOBASE + offset);
}

static inline void v1_rstub_psram_write(uint32_t offset, uint32_t value)
{
    *(volatile uint32_t *)(uintptr_t)(PSRAM_IOBASE + offset) = value;
}

/* IDLE_WAIT.bit31 is set before HP power-down for APS3208K (no HS) and is
 * clear for models that use the half-sleep flow. */
static bool v1_rstub_psram_is_aps3208k(void)
{
    return (s_retention_ctx.psram.idle_wait &
            PSRAM_DISABLE_ENTRY_HS) != 0U;
}

static uint32_t v1_rstub_psram_initial_done_mask(void)
{
    return v1_rstub_psram_is_aps3208k() ?
           PSRAM_INITIAL_DONE_MASK_AP32 : PSRAM_INITIAL_DONE_MASK_HS;
}

__attribute__((section(".retention_stub.text"), noinline, used))
static void v1_rstub_psram_set_access(bool enable)
{
    volatile uint32_t *access = (volatile uint32_t *)(uintptr_t)PSRAM_ACCESS_CTRL;
    uint32_t value = *access;

    value &= ~PSRAM_ACCESS_BIT;
    if (enable) {
        value |= PSRAM_ACCESS_BIT;
    }
    *access = value;
    __asm__ volatile ("fence iorw, iorw" ::: "memory");
}

/* LIGHT-PD wake entry.  This function is linked into the same retained SRAM
 * image as the RETENTION stub because the normal V0/V1 text may be
 * inaccessible while the HP domain is powered down. */
__attribute__((section(".retention_stub.text"), used, noreturn))
void v1_light_pd_stub_main(void)
{
    uint32_t resume_entry;

    v1_rstub_psram_set_access(true);

    resume_entry = AON->swc2;
    if (resume_entry == 0U) {
        for (;;) {
            __asm__ volatile ("wfi");
        }
    }

    /* Mark the saved-context return path for the normal V1 code. */
    AON->swc7 = V1_PM_HANDSHAKE_RESUME;
    __asm__ volatile ("fence rw, rw" ::: "memory");

    ((void (*)(void))(uintptr_t)resume_entry)();
    for (;;) {
        __asm__ volatile ("wfi");
    }
}

static void v1_rstub_delay(unsigned int loops)
{
    volatile unsigned int i;

    for (i = 0U; i < loops; ++i) {
        __asm__ volatile ("nop");
    }
}

static uint32_t v1_rstub_field_get(uint32_t value,
                                   uint32_t shift,
                                   uint32_t mask)
{
    return (value >> shift) & mask;
}

static void v1_rstub_field_set(uint32_t *value,
                               uint32_t shift,
                               uint32_t mask,
                               uint32_t field_value)
{
    *value = (*value & ~(mask << shift)) |
             ((field_value & mask) << shift);
}

static bool v1_rstub_dll_has_error(uint32_t lock)
{
    return ((lock & (1U << DLL_LOCK_WDLL_STATUS_BIT)) != 0U) ||
           ((lock & (1U << DLL_LOCK_RDLL0_STATUS_BIT)) != 0U) ||
           ((lock & (1U << DLL_LOCK_RDLL1_STATUS_BIT)) != 0U);
}

static void v1_rstub_dll_adjust(uint32_t *lock, uint32_t *delay)
{
    uint32_t value;

    if ((*lock & (1U << DLL_LOCK_WDLL_STATUS_BIT)) != 0U) {
        value = v1_rstub_field_get(*lock, DLL_LOCK_WDLL_DELAY_SHIFT,
                                   DLL_LOCK_DELAY_MASK);
        if (value < DLL_LOCK_DELAY_MASK) {
            value++;
        }
        v1_rstub_field_set(lock, DLL_LOCK_WDLL_DELAY_SHIFT,
                           DLL_LOCK_DELAY_MASK, value);
        v1_rstub_field_set(delay, DLL_DELAY_WDLL_SHIFT,
                           DLL_DELAY_VALUE_MASK, value);
    }
    if ((*lock & (1U << DLL_LOCK_RDLL0_STATUS_BIT)) != 0U) {
        value = v1_rstub_field_get(*lock, DLL_LOCK_RDLL0_DELAY_SHIFT,
                                   DLL_LOCK_DELAY_MASK);
        if (value < DLL_LOCK_DELAY_MASK) {
            value++;
        }
        v1_rstub_field_set(lock, DLL_LOCK_RDLL0_DELAY_SHIFT,
                           DLL_LOCK_DELAY_MASK, value);
        v1_rstub_field_set(delay, DLL_DELAY_RDLL0_SHIFT,
                           DLL_DELAY_VALUE_MASK, value);
    }
    if ((*lock & (1U << DLL_LOCK_RDLL1_STATUS_BIT)) != 0U) {
        value = v1_rstub_field_get(*lock, DLL_LOCK_RDLL1_DELAY_SHIFT,
                                   DLL_LOCK_DELAY_MASK);
        if (value < DLL_LOCK_DELAY_MASK) {
            value++;
        }
        v1_rstub_field_set(lock, DLL_LOCK_RDLL1_DELAY_SHIFT,
                           DLL_LOCK_DELAY_MASK, value);
        v1_rstub_field_set(delay, DLL_DELAY_RDLL1_SHIFT,
                           DLL_DELAY_VALUE_MASK, value);
    }
}

void v1_retention_ctx_save(void)
{
    s_retention_ctx.clk.apll_mnod = CPM->cpapcr;
    s_retention_ctx.clk.mpll_mnod = CPM->cpmpcr;
    s_retention_ctx.clk.cpccr = CPM->cpccr;
    s_retention_ctx.clk.cpccr1 = CPM->cpccr1;
    s_retention_ctx.clk.psramcdr = CPM->psramcdr;

    s_retention_ctx.gpio.interrupt_select = GPIOE->interrupt_select;
    s_retention_ctx.gpio.mask = GPIOE->mask;
    s_retention_ctx.gpio.pattern_1 = GPIOE->pattern_1;
    s_retention_ctx.gpio.pattern_0 = GPIOE->pattern_0;

    s_retention_ctx.psram.cfg_reg = v1_rstub_psram_read(0x04U);
    s_retention_ctx.psram.tpu = v1_rstub_psram_read(0x28U);
    s_retention_ctx.psram.trst = v1_rstub_psram_read(0x2CU);
    s_retention_ctx.psram.tcem = v1_rstub_psram_read(0x30U);
    s_retention_ctx.psram.ths_init = v1_rstub_psram_read(0x34U);
    s_retention_ctx.psram.tdpd_init = v1_rstub_psram_read(0x38U);
    s_retention_ctx.psram.ths = v1_rstub_psram_read(0x68U);
    s_retention_ctx.psram.txphs = v1_rstub_psram_read(0x6CU);
    s_retention_ctx.psram.txhs = v1_rstub_psram_read(0x70U);
    s_retention_ctx.psram.tdpd = v1_rstub_psram_read(0x74U);
    s_retention_ctx.psram.txpdpd = v1_rstub_psram_read(0x78U);
    s_retention_ctx.psram.txdpd = v1_rstub_psram_read(0x7CU);
    s_retention_ctx.psram.command_timing = v1_rstub_psram_read(0x58U);
    s_retention_ctx.psram.rw_latency = v1_rstub_psram_read(0x5CU);
    s_retention_ctx.psram.mr_init = v1_rstub_psram_read(0x3CU);
    s_retention_ctx.psram.csn_dummy = v1_rstub_psram_read(0x84U);
    s_retention_ctx.psram.tcqlz = v1_rstub_psram_read(0x80U);
    s_retention_ctx.psram.rwds_ctrl = v1_rstub_psram_read(0x88U);
    s_retention_ctx.psram.memory_special = v1_rstub_psram_read(0xA4U);
    s_retention_ctx.psram.trp = v1_rstub_psram_read(0x90U);
    s_retention_ctx.psram.trwr = v1_rstub_psram_read(0x94U);
    s_retention_ctx.psram.idle_wait = v1_rstub_psram_read(PSRAM_IDLE_WAIT);

    s_retention_ctx.magic = V1_RET_MAGIC;
    __asm__ volatile ("fence rw, rw" ::: "memory");
}

static int v1_rstub_pll_restore(volatile uint32_t *reg, uint32_t saved_mnod)
{
    uint32_t timeout = 100000U;

    if ((*reg & 0x1U) != 0U) {
        return -1;
    }

    *reg = saved_mnod | (1U << 0);
    while (((*reg & (1U << 3)) == 0U) && (timeout-- != 0U)) {
        v1_rstub_delay(100U);
    }
    return ((*reg & (1U << 3)) != 0U) ? 0 : -1;
}

__attribute__((section(".retention_stub.text"), noinline, used))
static bool v1_rstub_uartcdr_config_24m(void)
{
    uint32_t val;
    uint32_t timeout;

    timeout = 100000U;
    while (((CPM->uartcdr & (1U << CDR_BUSY)) != 0U) &&
           (timeout-- != 0U)) {
        v1_rstub_delay(100U);
    }
    if ((CPM->uartcdr & (1U << CDR_BUSY)) != 0U) {
        return false;
    }

    val = CPM->uartcdr;
    val &= ~(MODULE_CLOCK_CS_MASK | MODULE_CLOCK_DIV_8BIT_MASK |
             (1U << UARTCDR_EXCLK_EN_BIT));
    val |= V1_RSTUB_UARTCDR_EXCLK;
    CPM->uartcdr = val;

    __asm__ volatile ("fence iorw, iorw" ::: "memory");
    CPM->uartcdr |= (1U << CDR_CE);

    timeout = 100000U;
    while ((timeout-- != 0U) && ((CPM->uartcdr & (1U << CDR_BUSY)) != 0U)) {
        v1_rstub_delay(10U);
    }

    CPM->uartcdr &= ~(1U << CDR_CE);

    if (timeout == 0U) {
        return false;
    }

    return true;
}

static bool v1_rstub_clk_restore(void)
{
    uint32_t tmp;
    uint32_t timeout;
    uint32_t saved_ce_cpccr;
    uint32_t saved_ce_cpccr1;
    uint32_t saved;
    uint32_t val;
    uint32_t cpccr_src_before;
    uint32_t cpccr1_src_before;

    cpccr_src_before = CPM->cpccr & CPCCR_SRC_MSK;
    cpccr1_src_before = CPM->cpccr1 & CPCCR1_SRC_MSK;

    if ((v1_rstub_pll_restore(&CPM->cpapcr, s_retention_ctx.clk.apll_mnod) != 0) ||
        (v1_rstub_pll_restore(&CPM->cpmpcr, s_retention_ctx.clk.mpll_mnod) != 0)) {
        return false;
    }
    saved_ce_cpccr = s_retention_ctx.clk.cpccr & CPCCR_CE_MSK;
    saved_ce_cpccr1 = s_retention_ctx.clk.cpccr1 & CPCCR1_CE_MSK;

    tmp = CPM->cpccr;
    tmp &= ~(CPCCR_DIV_MSK | CPCCR_CE_MSK);
    tmp |= (s_retention_ctx.clk.cpccr & CPCCR_DIV_MSK) | CPCCR_CE_MSK;
    CPM->cpccr = tmp;

    tmp = CPM->cpccr1;
    tmp &= ~(CPCCR1_DIV_MSK | CPCCR1_CE_MSK);
    tmp |= (s_retention_ctx.clk.cpccr1 & CPCCR1_DIV_MSK) | CPCCR1_CE_MSK;
    CPM->cpccr1 = tmp;

    timeout = 100000U;
    while ((timeout-- != 0U) && ((CPM->cpcsr & 0x1FU) != 0U)) {
        v1_rstub_delay(100U);
    }
    if ((CPM->cpcsr & 0x1FU) != 0U) {
        return false;
    }
    tmp = CPM->cpccr;
    tmp &= ~CPCCR_SRC_MSK;
    tmp |= s_retention_ctx.clk.cpccr & CPCCR_SRC_MSK;
    CPM->cpccr = tmp;

    tmp = CPM->cpccr1;
    tmp &= ~CPCCR1_SRC_MSK;
    tmp |= s_retention_ctx.clk.cpccr1 & CPCCR1_SRC_MSK;
    CPM->cpccr1 = tmp;

    if ((cpccr_src_before != (s_retention_ctx.clk.cpccr & CPCCR_SRC_MSK)) ||
        (cpccr1_src_before != (s_retention_ctx.clk.cpccr1 & CPCCR1_SRC_MSK))) {
        timeout = 100000U;
        while ((timeout-- != 0U) && ((CPM->cpcsr & (0x3FU << 26)) == 0U)) {
            v1_rstub_delay(100U);
        }
        if ((CPM->cpcsr & (0x3FU << 26)) == 0U) {
            return false;
        }
    }
    tmp = CPM->cpccr;
    tmp &= ~CPCCR_CE_MSK;
    tmp |= saved_ce_cpccr;
    CPM->cpccr = tmp;

    tmp = CPM->cpccr1;
    tmp &= ~CPCCR1_CE_MSK;
    tmp |= saved_ce_cpccr1;
    CPM->cpccr1 = tmp;
    /* Restore PSRAM clock divider. */
    saved = s_retention_ctx.clk.psramcdr;
    if ((saved & (PSRAMCDR_SRC_MSK | PSRAMCDR_DIV_MSK)) != 0U) {
        timeout = 100000U;
        while ((timeout-- != 0U) && ((CPM->psramcdr & (1U << CDR_BUSY)) != 0U)) {
            v1_rstub_delay(100U);
        }
        if ((CPM->psramcdr & (1U << CDR_BUSY)) != 0U) {
            return false;
        }
        val = CPM->psramcdr;
        val &= ~(PSRAMCDR_SRC_MSK | PSRAMCDR_DIV_MSK);
        val |= saved & (PSRAMCDR_SRC_MSK | PSRAMCDR_DIV_MSK);
        CPM->psramcdr = val;

        __asm__ volatile ("fence iorw, iorw" ::: "memory");
        CPM->psramcdr |= (1U << CDR_CE);

        timeout = 100000U;
        while ((timeout-- != 0U) && ((CPM->psramcdr & (1U << CDR_BUSY)) != 0U)) {
            v1_rstub_delay(10U);
        }

        CPM->psramcdr &= ~(1U << CDR_CE);

        if (timeout == 0U) {
            return false;
        }
    }
    return true;
}

static bool v1_rstub_psram_dll_lock(void)
{
    uint32_t dll_lock;
    uint32_t dll_delay;
    uint32_t attempt;

    dll_delay = v1_rstub_psram_read(PSRAM_CR_DLL_DELAY_CTRL);
    v1_rstub_field_set(&dll_delay, DLL_DELAY_WDLL_SHIFT,
                       DLL_DELAY_VALUE_MASK, 0x3U);
    v1_rstub_field_set(&dll_delay, DLL_DELAY_RDLL0_SHIFT,
                       DLL_DELAY_VALUE_MASK, 0x3U);
    v1_rstub_field_set(&dll_delay, DLL_DELAY_RDLL1_SHIFT,
                       DLL_DELAY_VALUE_MASK, 0x3U);
    v1_rstub_psram_write(PSRAM_CR_DLL_DELAY_CTRL, dll_delay);

    for (attempt = 0U; attempt < 10000U; attempt++) {
        dll_lock = v1_rstub_psram_read(PSRAM_CR_DLL_LOCK_CTRL);
        if (v1_rstub_dll_has_error(dll_lock)) {
            v1_rstub_dll_adjust(&dll_lock, &dll_delay);
            v1_rstub_psram_write(PSRAM_CR_DLL_LOCK_CTRL, dll_lock);
            v1_rstub_psram_write(PSRAM_CR_DLL_DELAY_CTRL, dll_delay);
        } else {
            v1_rstub_delay(100U);
            dll_lock = v1_rstub_psram_read(PSRAM_CR_DLL_LOCK_CTRL);
            if (v1_rstub_dll_has_error(dll_lock)) {
                continue;
            }
            dll_delay = v1_rstub_psram_read(PSRAM_CR_DLL_DELAY_CTRL);
            v1_rstub_field_set(
                &dll_lock, DLL_LOCK_WDLL_DELAY_SHIFT, DLL_LOCK_DELAY_MASK,
                v1_rstub_field_get(dll_delay, DLL_DELAY_WDLL_SHIFT,
                                   DLL_DELAY_VALUE_MASK));
            v1_rstub_field_set(
                &dll_lock, DLL_LOCK_RDLL0_DELAY_SHIFT, DLL_LOCK_DELAY_MASK,
                v1_rstub_field_get(dll_delay, DLL_DELAY_RDLL0_SHIFT,
                                   DLL_DELAY_VALUE_MASK));
            v1_rstub_field_set(
                &dll_lock, DLL_LOCK_RDLL1_DELAY_SHIFT, DLL_LOCK_DELAY_MASK,
                v1_rstub_field_get(dll_delay, DLL_DELAY_RDLL1_SHIFT,
                                   DLL_DELAY_VALUE_MASK));
            v1_rstub_psram_write(PSRAM_CR_DLL_LOCK_CTRL, dll_lock);
            return true;
        }
    }

    return false;
}

static void v1_rstub_psram_chip_restore(void)
{
    v1_rstub_psram_write(0x04U, s_retention_ctx.psram.cfg_reg);
    v1_rstub_psram_write(0x28U, s_retention_ctx.psram.tpu);
    v1_rstub_psram_write(0x2CU, s_retention_ctx.psram.trst);
    v1_rstub_psram_write(0x30U, s_retention_ctx.psram.tcem);
    v1_rstub_psram_write(0x34U, s_retention_ctx.psram.ths_init);
    v1_rstub_psram_write(0x38U, s_retention_ctx.psram.tdpd_init);
    v1_rstub_psram_write(0x68U, s_retention_ctx.psram.ths);
    v1_rstub_psram_write(0x6CU, s_retention_ctx.psram.txphs);
    v1_rstub_psram_write(0x70U, s_retention_ctx.psram.txhs);
    v1_rstub_psram_write(0x74U, s_retention_ctx.psram.tdpd);
    v1_rstub_psram_write(0x78U, s_retention_ctx.psram.txpdpd);
    v1_rstub_psram_write(0x7CU, s_retention_ctx.psram.txdpd);
    v1_rstub_psram_write(0x58U, s_retention_ctx.psram.command_timing);
    v1_rstub_psram_write(0x5CU, s_retention_ctx.psram.rw_latency);
    v1_rstub_psram_write(0x3CU, s_retention_ctx.psram.mr_init);
    v1_rstub_psram_write(0x84U, s_retention_ctx.psram.csn_dummy);
    v1_rstub_psram_write(0x80U, s_retention_ctx.psram.tcqlz);
    v1_rstub_psram_write(0x88U, s_retention_ctx.psram.rwds_ctrl);
    v1_rstub_psram_write(0xA4U, s_retention_ctx.psram.memory_special);
    v1_rstub_psram_write(0x90U, s_retention_ctx.psram.trp);
    v1_rstub_psram_write(0x94U, s_retention_ctx.psram.trwr);
}

static void v1_rstub_gpio_restore(void)
{
    GPIOE->interrupt_select = s_retention_ctx.gpio.interrupt_select;
    GPIOE->mask = s_retention_ctx.gpio.mask;
    GPIOE->pattern_1 = s_retention_ctx.gpio.pattern_1;
    GPIOE->pattern_0 = s_retention_ctx.gpio.pattern_0;
    __asm__ volatile ("fence iorw, iorw" ::: "memory");
}

static bool v1_rstub_psram_init(void)
{
    uint32_t status;
    uint32_t timeout;

    if (s_retention_ctx.magic == V1_RET_MAGIC) {
        v1_rstub_gpio_restore();
    }

    if (!v1_rstub_psram_dll_lock()) {
        return false;
    }
    v1_rstub_psram_write(PSRAM_CR_SERVICE_REG, 0x000F000FU);

    if (s_retention_ctx.magic == V1_RET_MAGIC) {
        v1_rstub_psram_chip_restore();
    }

    v1_rstub_psram_write(PSRAM_CR_CTRL_REG, 0x1U);

    {
        uint32_t mask = v1_rstub_psram_initial_done_mask();

        timeout = 1000000U;
        do {
            status = v1_rstub_psram_read(PSRAM_INITIAL_STATUS);
            v1_rstub_delay(100U);
        } while (((status & mask) != mask) && (timeout-- != 0U));

        if ((status & mask) != mask) {
            return false;
        }
    }
    v1_rstub_psram_set_access(true);
    return true;
}

static void v1_rstub_psram_disable_auto_hs(void)
{
    v1_rstub_psram_write(PSRAM_IDLE_WAIT,
                         v1_rstub_psram_read(PSRAM_IDLE_WAIT) |
                         PSRAM_DISABLE_ENTRY_HS);
}

static void v1_rstub_psram_enable_auto_hs(void)
{
    v1_rstub_psram_write(PSRAM_IDLE_WAIT,
                         v1_rstub_psram_read(PSRAM_IDLE_WAIT) &
                         ~PSRAM_DISABLE_ENTRY_HS);
}

static bool v1_rstub_psram_hs_enter(void)
{
    uint32_t state;
    uint32_t timeout;

    state = v1_rstub_psram_read(PSRAM_MAIN_FSM_STATE) & PSRAM_FSM_MASK;
    if (state == PSRAM_HS_STATE) {
        return true;
    }

    timeout = 100000U;
    while (((v1_rstub_psram_read(PSRAM_INITIAL_STATUS) &
             PSRAM_HS_INITIAL) == 0U) && (timeout-- != 0U)) {
        v1_rstub_delay(100U);
    }
    if ((v1_rstub_psram_read(PSRAM_INITIAL_STATUS) & PSRAM_HS_INITIAL) == 0U) {
        return false;
    }

    v1_rstub_psram_write(PSRAM_LOW_POWER_CTRL,
                         v1_rstub_psram_read(PSRAM_LOW_POWER_CTRL) |
                         PSRAM_FORCE_ENTRY_HS);

    /*
     * On this board the interrupt flag is already set, so the old INTR_STATUS
     * wait passes immediately. Sample the FSM right after the request: the
     * controller briefly reports 0x6 here.
     */
    state = v1_rstub_psram_read(PSRAM_MAIN_FSM_STATE) & PSRAM_FSM_MASK;
    if (state == PSRAM_HS_STATE) {
        return true;
    }

    timeout = 100000U;
    while (((v1_rstub_psram_read(PSRAM_INTR_STATUS) &
             PSRAM_CTR_INIT_DOWN) == 0U) && (timeout-- != 0U)) {
        v1_rstub_delay(100U);
    }

    timeout = 100000U;
    do {
        state = v1_rstub_psram_read(PSRAM_MAIN_FSM_STATE) & PSRAM_FSM_MASK;
        v1_rstub_delay(100U);
    } while ((state != PSRAM_HS_STATE) && (timeout-- != 0U));
    return state == PSRAM_HS_STATE;
}

static bool v1_rstub_psram_hs_exit(void);

/*
 * Executed by V1 after it has switched LPCLK/RTCLK to ROSC2 while still
 * running from PSRAM. After requesting half-sleep, clear the SWC1 helper
 * pointer so V0 may publish the retained resume entry. V1 stays in WFI while
 * LPCLK is still sourced from ROSC2.
 */
__attribute__((section(".retention_stub.text"), used, noinline))
void v1_retention_psram_enter_half_sleep(void)
{
    if (v1_rstub_psram_is_aps3208k()) {
        v1_rstub_psram_set_access(false);
        return true;
    }

    v1_rstub_psram_disable_auto_hs();
    if (!v1_rstub_psram_hs_enter()) {
        v1_rstub_psram_enable_auto_hs();
        return;
    }
    v1_rstub_psram_set_access(false);
    AON->swc1 = 0U;
    __asm__ volatile ("fence rw, rw" ::: "memory");

    while ((AON->roscc & (1U << ROSCC_LPCLKSEL_BIT)) != 0U) {
        __asm__ volatile ("wfi");
    }
    (void)v1_rstub_psram_hs_exit();
    v1_rstub_psram_enable_auto_hs();
    v1_rstub_psram_set_access(true);
}

__attribute__((used))
bool v1_retention_psram_exit_half_sleep(void)
{
    if (v1_rstub_psram_is_aps3208k()) {
        v1_rstub_psram_set_access(true);
        return true;
    }

    bool ok = v1_rstub_psram_hs_exit();

    v1_rstub_psram_enable_auto_hs();
    v1_rstub_psram_set_access(true);
    return ok;
}

static bool v1_rstub_psram_hs_exit(void)
{
    uint32_t state;
    uint32_t timeout;

    v1_rstub_psram_write(PSRAM_LOW_POWER_CTRL,
                         v1_rstub_psram_read(PSRAM_LOW_POWER_CTRL) |
                         PSRAM_FORCE_EXIT_HS);

    timeout = 100000U;
    do {
        state = v1_rstub_psram_read(PSRAM_MAIN_FSM_STATE) & PSRAM_FSM_MASK;
        v1_rstub_delay(100U);
    } while ((state == PSRAM_HS_STATE) && (timeout-- != 0U));
    if (state == PSRAM_HS_STATE) {
        return false;
    }

    timeout = 100000U;
    do {
        state = v1_rstub_psram_read(PSRAM_MAIN_FSM_STATE) & PSRAM_FSM_MASK;
        v1_rstub_delay(100U);
    } while ((state != PSRAM_AVAILABLE_STATE) && (timeout-- != 0U));
    return state == PSRAM_AVAILABLE_STATE;
}

__attribute__((section(".retention_stub.text"), used, noreturn))
void v1_retention_stub_main(void)
{
    /* The retained stub runs before the normal V1 console is restored.
     * Keep UART0 on EXCLK while PLLs and dividers are restored below. */
    if (!v1_rstub_uartcdr_config_24m()) {
        for (;;) {
            __asm__ volatile ("wfi");
        }
    }

    if (s_retention_ctx.magic == V1_RET_MAGIC) {
        if (!v1_rstub_clk_restore()) {
            for (;;) {
                __asm__ volatile ("wfi");
            }
        }
    }

    /* Step (5): PSRAM controller power-on init, then enter half-sleep when
     * the fitted PSRAM model supports it. */
    if (!v1_rstub_psram_init()) {
        for (;;) {
            __asm__ volatile ("wfi");
        }
    }

    bool psram_is_aps3208k = v1_rstub_psram_is_aps3208k();

    v1_rstub_psram_disable_auto_hs();
    if (!psram_is_aps3208k) {
        if (!v1_rstub_psram_hs_enter()) {
            for (;;) {
                __asm__ volatile ("wfi");
            }
        }
    }

    /* Step (6): PSRAM IO out of retention. */
    AON->retention = 0U;
    v1_rstub_delay(100U);

    /* Step (7): exit half-sleep and re-enable auto half-sleep. */
    if (!psram_is_aps3208k) {
        if (!v1_rstub_psram_hs_exit()) {
            for (;;) {
                __asm__ volatile ("wfi");
            }
        }
        v1_rstub_psram_enable_auto_hs();
    }
    /* Old FPGA flow selects the PSRAM phase before jumping back to V1. */
    (void)v1_rstub_psram_read(0x40U);

    /*
     * PSRAM is now executable. Restore the V1 context first. The restored V1
     * context performs the ROSCC switch by calling this retained helper.
     */
    AON->swc7 = V1_PM_HANDSHAKE_RESUME;
    __asm__ volatile ("fence rw, rw" ::: "memory");

    {
        void (*resume_entry)(void) =
            (void (*)(void))(uintptr_t)AON->swc2;
        resume_entry();
    }
    for (;;) {
        __asm__ volatile ("wfi");
    }
}
