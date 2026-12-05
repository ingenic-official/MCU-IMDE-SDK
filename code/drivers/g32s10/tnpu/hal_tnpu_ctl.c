#include <stdlib.h>
#include <string.h>

#include "hal_tnpu_ctl.h"

#if defined(CONFIG_SOC_T33)

#define __TNPU_FW_T33__

#include "board.h"
#include "drivers/T33/cpm/t33_cpm.h"
#include "drivers/T33/uart/t33_uart.h"
#include "soc/t33_base.h"
#include "soc/t33_delay.h"

#include "tnpu_fw_0x100.h"

#define tnpu_delay_us(us)       t33_udelay(us)

#elif defined(CONFIG_SOC_SERIES_G32S10)

#define __TNPU_FW_G32S10__

#include "base.h"
#include "drivers/g32s10/cpm/hal_cpm.h"
#include "im_config.h"
#include "im_irq.h"
#include "im_time.h"

#include "ll_tnpu_hardware.h"

#define tnpu_delay_us(us)       sys_time_delay_us(us)

#elif defined(CONFIG_RISCV1_G32S10X)

#define __TNPU_FW_G32S10__

#include <driver/clk.h>
#include <driver/irq.h>
#include <delay.h>
#include <soc/base.h>

#include "tnpu_fw_0x100.h"

#define tnpu_delay_us(us)       udelay(us)

#else
#error "no TNPU platform selected"
#endif

#include "ll_tnpu_iomap.h"

#include "hal_tnpu_boot_code.h"

struct tnpu_ctx {
	unsigned int clk_on;
};

static struct tnpu_ctx *ctx;

static unsigned int tnpu_console_uart_base(void)
{
#if defined(CONFIG_SOC_T33)
	if (BOARD_CONSOLE_UART_ID == T33_UART0)
		return T33_UART0_BASE;
	if (BOARD_CONSOLE_UART_ID == T33_UART1)
		return T33_UART1_BASE;
	if (BOARD_CONSOLE_UART_ID == T33_UART2)
		return T33_UART2_BASE;
	return 0;

#elif defined(CONFIG_SOC_SERIES_G32S10)
#if defined(CONFIG_DRIVER_CONSOLE_UART1)
	return UART1_IOBASE;
#else
	return UART0_IOBASE;
#endif

#else
	if (CONFIG_UART_CONSOLE_UART_ID == 1)
		return UART1_IOBASE;
	return UART0_IOBASE;
#endif
}

int hal_tnpu_context_alloc(void)
{
	if (ctx != NULL)
		return -1;

	ctx = malloc(sizeof(*ctx));
	if (ctx == NULL)
		return -1;

	memset(ctx, 0, sizeof(*ctx));
	return 0;
}

void hal_tnpu_context_free(void)
{
	free(ctx);
	ctx = NULL;
}

int hal_tnpu_clock_enable(const char *father, unsigned int rate_hz)
{
#if defined(CONFIG_SOC_T33)
	unsigned int reg;
	unsigned int div;
	unsigned int parent;
	unsigned int pll;
	unsigned int i;
	int src = -1;
#elif defined(CONFIG_RISCV1_G32S10X)
	struct clk *cgu;
	struct clk *gate;
	struct clk *parent;
#endif

	if (ctx == NULL || ctx->clk_on)
		return -1;

#if defined(CONFIG_SOC_T33)
	if (father == NULL || !strcmp(father, "apll") ||
			!strcmp(father, "sclka"))
		src = T33_CPM_CDR_SRC_APLL;
	else if (!strcmp(father, "mpll"))
		src = T33_CPM_CDR_SRC_MPLL;

	if (src < 0)
		return -1;

	if (src == (int)T33_CPM_CDR_SRC_APLL)
		pll = T33_CPM_PLL_APLL;
	else
		pll = T33_CPM_PLL_MPLL;

	/* rate_hz == 0: platform default (APLL/2), no board PLL knowledge above. */
	if (rate_hz == 0)
		rate_hz = t33_cpm_pll_rate(pll) / 2;

	parent = t33_cpm_pll_rate(pll);
	if (rate_hz > parent)
		return -1;

	div = (parent + rate_hz - 1) / rate_hz;
	if (div > 256)
		return -1;

	reg = t33_cpm_read(T33_CPM_TNPUCDR);
	reg &= ~(T33_CPM_CDR_CLK_SRC_MASK | T33_CPM_CDR_DIV_MASK |
			T33_CPM_CDR_STOP | T33_CPM_CDR_BUSY | T33_CPM_CDR_CE);
	reg |= T33_CPM_FIELD_PREP(T33_CPM_CDR_CLK_SRC_SHIFT, 2,
			(unsigned int)src);
	reg |= T33_CPM_FIELD_PREP(T33_CPM_CDR_DIV_SHIFT, 8, div - 1);
	reg |= T33_CPM_CDR_CE;
	t33_cpm_write(T33_CPM_TNPUCDR, reg);

	for (i = 0; i < 10000; i++) {
		if ((t33_cpm_read(T33_CPM_TNPUCDR) & T33_CPM_CDR_BUSY) == 0)
			break;
	}

	if (T33_CPM_FIELD_GET(t33_cpm_read(T33_CPM_TNPUCDR),
			T33_CPM_CDR_DIV_SHIFT, 8) != div - 1)
		return -1;

	if (t33_cpm_clock_enable(T33_CPM_CLOCK_TNPU) != 0)
		return -1;
#elif defined(CONFIG_SOC_SERIES_G32S10)
	(void)father;
	(void)rate_hz;

	if (hal_cpm_clk_enable(HAL_CPM_ID_GATE_TNPU) != IM_OK)
		return -1;
#else
	cgu = clk_get("cgu_tnpu");
	gate = clk_get("gate_tnpu");
	if (gate == NULL)
		return -1;

	if (cgu != NULL) {
		if (father != NULL) {
			parent = clk_get(father);
			if (parent == NULL || clk_set_parent(cgu, parent) != 0)
				return -1;
		}

		if (rate_hz != 0 && clk_set_rate(cgu, rate_hz) != 0)
			return -1;

		if (clk_enable(cgu) != 0)
			return -1;
	}

	if (clk_enable(gate) != 0) {
		if (cgu != NULL)
			clk_disable(cgu);
		return -1;
	}
#endif

	ctx->clk_on = 1;
	return 0;
}

void hal_tnpu_clock_disable(void)
{
	if (ctx == NULL || !ctx->clk_on)
		return;

#if defined(CONFIG_SOC_T33)
	(void)t33_cpm_clock_disable(T33_CPM_CLOCK_TNPU);
#elif defined(CONFIG_SOC_SERIES_G32S10)
	(void)hal_cpm_clk_disable(HAL_CPM_ID_GATE_TNPU);
#else
	{
		struct clk *gate = clk_get("gate_tnpu");
		struct clk *cgu = clk_get("cgu_tnpu");

		if (gate != NULL)
			clk_disable(gate);
		if (cgu != NULL)
			clk_disable(cgu);
	}
#endif

	ctx->clk_on = 0;
}

int hal_tnpu_core_setup(void)
{
	struct tnpu_ccu_regs *ccu;
	struct tnpu_sram_info *info;
	union tnpu_sram_stack *stack;
	unsigned int i;

	if (ctx == NULL || !ctx->clk_on)
		return -1;

	ccu = (struct tnpu_ccu_regs *)(unsigned long)TNPU_CCU_IOADDR;
	info = (struct tnpu_sram_info *)(unsigned long)
			(TNPU_DRAM_IOADDR + TNPU_SRAM_INFO_OFFSET);
	stack = (union tnpu_sram_stack *)(unsigned long)
			(TNPU_DRAM_IOADDR + TNPU_SRAM_STACK_OFFSET);

#if defined(CONFIG_SOC_SERIES_G32S10)
	ccu->csrr = TNPU_CCU_SOFT_RESET_CMD_SET;
#else
	ccu->soft_reset = TNPU_CCU_SOFT_RESET_CMD_SET;
#endif

	/* Image size is checked at build time. */
	memcpy((void *)(unsigned long)TNPU_DRAM_IOADDR,
			(const void *)tnpu_boot_code, tnpu_boot_code_len);


	//ccu->pma0[4] = 0x80000000 >> 2;
	//ccu->pma0[5] = 0x90000000 >> 2;
	//ccu->pma1[5] = 0x2f;

        ccu->pma0[0] = 0x10020000 >> 2;
        ccu->pma0[1] = 0x1A000000 >> 2;
        ccu->pma0[2] = 0x80003000 >> 2;
        ccu->pma0[3] = 0x90000000 >> 2;
        ccu->pma0[4] = 0x00000000 >> 2;
        ccu->pma0[5] = 0x00000000 >> 2;
        ccu->pma0[6] = 0x00000000 >> 2;
        ccu->pma0[7] = 0x00000000 >> 2;

        ccu->pma1[0] = 0x00000000;
        ccu->pma1[1] = 0x0E;
        ccu->pma1[2] = 0x00000000;
        ccu->pma1[3] = 0x2F;
        ccu->pma1[4] = 0x00000000;
        ccu->pma1[5] = 0x00000000;
        ccu->pma1[6] = 0x00000000;
        ccu->pma1[7] = 0x00000000;

	info->ccu_base = TNPU_CCU_PADDR;
	info->sram_base = TNPU_DRAM_PADDR;
	info->uart_base = tnpu_console_uart_base();
	info->version = 1;
	info->done_id = 0;
	info->pc = 0;

	for (i = 0; i < TNPU_SRAM_MAGIC_NUM; i++)
		stack->magic[i] = TNPU_SRAM_MAGIC_VALUE;

#if defined(CONFIG_SOC_SERIES_G32S10)
	((struct tnpu_ccu_slave_regs *)(unsigned long)
			(TNPU_CCU_IOADDR + TNPU_CCU_V0_OFFSET))->tohost = 0;
	ccu->csrr = TNPU_CCU_SOFT_RESET_CMD_RELEASE;
#else
	ccu->tohost = 0;
	ccu->soft_reset = TNPU_CCU_SOFT_RESET_CMD_RELEASE;
#endif

	return 0;
}

int hal_tnpu_core_status(void)
{
	struct tnpu_ccu_regs *ccu;
	unsigned int cnt = 0;

	if (ctx == NULL || !ctx->clk_on)
		return -1;

	ccu = (struct tnpu_ccu_regs *)(unsigned long)TNPU_CCU_IOADDR;

	while ((ccu->ccsr & TNPU_CCU_CCSR_SLEEP_MASK) == 0) {
		if (++cnt > 0x5000)
			return -1;
	}

	return 0;
}

void hal_tnpu_core_wakeup(void)
{
#if defined(CONFIG_SOC_SERIES_G32S10)
	struct tnpu_ccu_slave_regs *v0;

	v0 = (struct tnpu_ccu_slave_regs *)(unsigned long)
			(TNPU_CCU_IOADDR + TNPU_CCU_V0_OFFSET);
	v0->fromhost = TNPU_FROMHOST_CMD_NEWJOB;
#else
	struct tnpu_ccu_regs *ccu;

	ccu = (struct tnpu_ccu_regs *)(unsigned long)TNPU_CCU_IOADDR;
	ccu->fromhost = TNPU_FROMHOST_CMD_NEWJOB;
#endif
}

int hal_tnpu_core_stop(void)
{
	struct tnpu_ccu_regs *ccu;
	unsigned int cnt = 0;

	if (ctx == NULL || !ctx->clk_on)
		return -1;

	ccu = (struct tnpu_ccu_regs *)(unsigned long)TNPU_CCU_IOADDR;

	ccu->becr |= TNPU_CCU_BECR_SET;
	while ((ccu->becr & (TNPU_CCU_BECR_V0_IDLE | TNPU_CCU_BECR_ORAM_IDLE)) !=
			(TNPU_CCU_BECR_V0_IDLE | TNPU_CCU_BECR_ORAM_IDLE)) {
		if (++cnt > 0x1000)
			break;
		tnpu_delay_us(1);
	}

#if defined(CONFIG_SOC_SERIES_G32S10)
	ccu->csrr = TNPU_CCU_SOFT_RESET_CMD_SET;
	ccu->becr &= ~TNPU_CCU_BECR_SET;
	((struct tnpu_ccu_slave_regs *)(unsigned long)
			(TNPU_CCU_IOADDR + TNPU_CCU_V0_OFFSET))->tohost = 0;
#else
	ccu->soft_reset = TNPU_CCU_SOFT_RESET_CMD_SET;
	ccu->becr &= ~TNPU_CCU_BECR_SET;
	ccu->tohost = 0;
#endif

	return 0;
}

int hal_tnpu_task_set(unsigned int func_pc,
		unsigned int arg0,
		unsigned int arg1,
		unsigned int arg2,
		unsigned int arg3)
{
	struct tnpu_sram_info *task_info;
	union tnpu_sram_stack *stack;
	unsigned int i;

	if (ctx == NULL || !ctx->clk_on || func_pc == 0)
		return -1;

	task_info = (struct tnpu_sram_info *)(unsigned long)
			(TNPU_DRAM_IOADDR + TNPU_SRAM_INFO_OFFSET);
	task_info->arg0 = arg0;
	task_info->arg1 = arg1;
	task_info->arg2 = arg2;
	task_info->arg3 = arg3;

	stack = (union tnpu_sram_stack *)(unsigned long)
			(TNPU_DRAM_IOADDR + TNPU_SRAM_STACK_OFFSET);
	for (i = 0; i < TNPU_SRAM_MAGIC_NUM; i++)
		stack->magic[i] = TNPU_SRAM_MAGIC_VALUE;

	task_info->pc = func_pc;

	return 0;
}

void hal_tnpu_task_clear(void)
{
	struct tnpu_sram_info *info;

	if (ctx == NULL || !ctx->clk_on)
		return;

	info = (struct tnpu_sram_info *)(unsigned long)
			(TNPU_DRAM_IOADDR + TNPU_SRAM_INFO_OFFSET);
	info->pc = 0;
}

unsigned int hal_tnpu_task_done_id(void)
{
	struct tnpu_sram_info *info = (struct tnpu_sram_info *)(unsigned long)
			(TNPU_DRAM_IOADDR + TNPU_SRAM_INFO_OFFSET);

	return info->done_id;
}


unsigned int hal_tnpu_task_pc(void)
{
	struct tnpu_sram_info *info = (struct tnpu_sram_info *)(unsigned long)
			(TNPU_DRAM_IOADDR + TNPU_SRAM_INFO_OFFSET);

	return info->pc;
}

unsigned int hal_tnpu_task_arg(unsigned int index)
{
	struct tnpu_sram_info *info = (struct tnpu_sram_info *)(unsigned long)
			(TNPU_DRAM_IOADDR + TNPU_SRAM_INFO_OFFSET);

	if (index > 4)
		return 0;

	return (&info->arg0)[index];
}

int hal_tnpu_task_stack_ok(void)
{
	union tnpu_sram_stack *stack = (union tnpu_sram_stack *)(unsigned long)
			(TNPU_DRAM_IOADDR + TNPU_SRAM_STACK_OFFSET);
	unsigned int i;

	for (i = 0; i < TNPU_SRAM_MAGIC_NUM; i++) {
		if (stack->magic[i] != TNPU_SRAM_MAGIC_VALUE)
			return 0;
	}

	return 1;
}

unsigned int hal_tnpu_irq_num(void)
{
#if defined(CONFIG_SOC_T33)
	return TNPU_IRQ_NUM;
#else
	return IRQ_TNPU;
#endif
}

unsigned int hal_tnpu_irq_ack(void)
{
	unsigned int tohost;

#if defined(CONFIG_SOC_SERIES_G32S10)
	struct tnpu_ccu_slave_regs *v0;

	v0 = (struct tnpu_ccu_slave_regs *)(unsigned long)
			(TNPU_CCU_IOADDR + TNPU_CCU_V0_OFFSET);
	tohost = v0->tohost;
	if (tohost != 0)
		v0->tohost = 0;
#else
	struct tnpu_ccu_regs *ccu;

	ccu = (struct tnpu_ccu_regs *)(unsigned long)TNPU_CCU_IOADDR;
	tohost = ccu->tohost;
	if (tohost != 0)
		ccu->tohost = 0;
#endif

	return tohost;
}
