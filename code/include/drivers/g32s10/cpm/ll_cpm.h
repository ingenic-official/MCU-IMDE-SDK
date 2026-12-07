/**
 * @file ll_cpm.h
 * @brief Inline low-level helpers for the G32S10 CPM register block.
 */
#ifndef LL_CPM_H
#define LL_CPM_H

#include "cpm_regs.h"
#include "im_field.h"
#include "ll_pm.h"
#include "ll_cdr.h"
#include "ll_aon.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ================================================================
 * CPCCR — CPU/Bus Clock Control (0x000)
 * bit layout: SCLK_A_SRC[31:30], CPU_SRC[29:28], H1_SRC[27:26],
 *             H2_P_SRC[25:24], CPU_CE[22], H1_CE[21], H2_P_CE[20],
 *             PCLK_DIV[19:16], H2CLK_DIV[15:12], H1CLK_DIV[11:8],
 *             L2CLK_DIV[7:4], CCLK_DIV[3:0]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the CPCCR register.
 * @return Current CPCCR register value.
 */
static inline uint32_t ll_cpm_get_cpccr(void)
{
    return CPM->cpccr;
}

/**
 * @brief Write the CPCCR register.
 * @param value CPCCR register value.
 */
static inline void ll_cpm_set_cpccr(uint32_t value)
{
    CPM->cpccr = value;
}

/**
 * @brief Read SCLK_A_SRC[31:30].
 * @return SCLK_A source field value.
 * @note source: 0 = no clock, 1 = EXCLK, 2 = APLL.
 */
static inline uint32_t ll_cpm_get_sclk_a_source(void)
{
    return im_field_read_32(CPM->cpccr,
                            CPCCR_SCLK_A_SRC_MASK,
                            CPCCR_SCLK_A_SRC_SHIFT);
}

/**
 * @brief Write SCLK_A_SRC[31:30].
 * @param source SCLK_A source field value.
 * @note source: 0 = no clock, 1 = EXCLK, 2 = APLL.
 */
static inline void ll_cpm_set_sclk_a_source(cpm_sclk_a_source_t source)
{
    CPM->cpccr = im_field_write_32(CPM->cpccr,
                                   CPCCR_SCLK_A_SRC_MASK,
                                   CPCCR_SCLK_A_SRC_SHIFT,
                                   source);
}

/**
 * @brief Read CPU_SRC[29:28].
 * @return Main clock source field value.
 * @note source: 0 = no clock, 1 = SCLK_A, 2 = MPLL.
 */
static inline uint32_t ll_cpm_get_cpu_source(void)
{
    return im_field_read_32(CPM->cpccr,
                            CPCCR_CPU_SRC_MASK,
                            CPCCR_CPU_SRC_SHIFT);
}

/**
 * @brief Write CPU_SRC[29:28].
 * @param source Main clock source field value.
 * @note source: 0 = no clock, 1 = SCLK_A, 2 = MPLL.
 */
static inline void ll_cpm_set_cpu_source(cpm_main_source_t source)
{
    CPM->cpccr = im_field_write_32(CPM->cpccr,
                                   CPCCR_CPU_SRC_MASK,
                                   CPCCR_CPU_SRC_SHIFT,
                                   source);
}

/**
 * @brief Read H1_SRC[27:26].
 * @return Main clock source field value.
 * @note source: 0 = no clock, 1 = SCLK_A, 2 = MPLL.
 */
static inline uint32_t ll_cpm_get_h1_source(void)
{
    return im_field_read_32(CPM->cpccr,
                            CPCCR_H1_SRC_MASK,
                            CPCCR_H1_SRC_SHIFT);
}

/**
 * @brief Write H1_SRC[27:26].
 * @param source Main clock source field value.
 * @note source: 0 = no clock, 1 = SCLK_A, 2 = MPLL.
 */
static inline void ll_cpm_set_h1_source(cpm_main_source_t source)
{
    CPM->cpccr = im_field_write_32(CPM->cpccr,
                                   CPCCR_H1_SRC_MASK,
                                   CPCCR_H1_SRC_SHIFT,
                                   source);
}

/**
 * @brief Read H2_P_SRC[25:24].
 * @return Main clock source field value.
 * @note source: 0 = no clock, 1 = SCLK_A, 2 = MPLL.
 */
static inline uint32_t ll_cpm_get_h2_p_source(void)
{
    return im_field_read_32(CPM->cpccr,
                            CPCCR_H2_P_SRC_MASK,
                            CPCCR_H2_P_SRC_SHIFT);
}

/**
 * @brief Write H2_P_SRC[25:24].
 * @param source Main clock source field value.
 * @note source: 0 = no clock, 1 = SCLK_A, 2 = MPLL.
 */
static inline void ll_cpm_set_h2_p_source(cpm_main_source_t source)
{
    CPM->cpccr = im_field_write_32(CPM->cpccr,
                                   CPCCR_H2_P_SRC_MASK,
                                   CPCCR_H2_P_SRC_SHIFT,
                                   source);
}

/**
 * @brief Check whether CPU_CE[22] is set.
 * @return true when set, false when clear.
 */
static inline bool ll_cpm_is_cpu_clock_update(void)
{
    return (CPM->cpccr & ((uint32_t)1U << CPCCR_CPU_CE_BIT)) != 0U;
}

/**
 * @brief Set CPU_CE[22].
 * @note Set this bit after changing CPU clock source or divider fields, then
 *       clear it after the update request is written.
 */
static inline void ll_cpm_set_cpu_clock_update(void)
{
    CPM->cpccr |= ((uint32_t)1U << CPCCR_CPU_CE_BIT);
}

/**
 * @brief Clear CPU_CE[22].
 * @note Clear this bit after setting the CPU clock update bit.
 */
static inline void ll_cpm_clear_cpu_clock_update(void)
{
    CPM->cpccr &= ~((uint32_t)1U << CPCCR_CPU_CE_BIT);
}

/**
 * @brief Check whether H1_CE[21] is set.
 * @return true when set, false when clear.
 */
static inline bool ll_cpm_is_h1_clock_update(void)
{
    return (CPM->cpccr & ((uint32_t)1U << CPCCR_H1_CE_BIT)) != 0U;
}

/**
 * @brief Set H1_CE[21].
 * @note Set this bit after changing H1 clock source or divider fields, then
 *       clear it after the update request is written.
 */
static inline void ll_cpm_set_h1_clock_update(void)
{
    CPM->cpccr |= ((uint32_t)1U << CPCCR_H1_CE_BIT);
}

/**
 * @brief Clear H1_CE[21].
 * @note Clear this bit after setting the H1 clock update bit.
 */
static inline void ll_cpm_clear_h1_clock_update(void)
{
    CPM->cpccr &= ~((uint32_t)1U << CPCCR_H1_CE_BIT);
}

/**
 * @brief Check whether H2_P_CE[20] is set.
 * @return true when set, false when clear.
 */
static inline bool ll_cpm_is_h2_p_clock_update(void)
{
    return (CPM->cpccr & ((uint32_t)1U << CPCCR_H2_P_CE_BIT)) != 0U;
}

/**
 * @brief Set H2_P_CE[20].
 * @note Set this bit after changing H2/P clock source or divider fields, then
 *       clear it after the update request is written.
 */
static inline void ll_cpm_set_h2_p_clock_update(void)
{
    CPM->cpccr |= ((uint32_t)1U << CPCCR_H2_P_CE_BIT);
}

/**
 * @brief Clear H2_P_CE[20].
 * @note Clear this bit after setting the H2/P clock update bit.
 */
static inline void ll_cpm_clear_h2_p_clock_update(void)
{
    CPM->cpccr &= ~((uint32_t)1U << CPCCR_H2_P_CE_BIT);
}

/**
 * @brief Read PCLK_DIV[19:16].
 * @return PCLK divider field value.
 * @note divider: 0 = divide by 1, 1 = divide by 2, and so on.
 */
static inline uint32_t ll_cpm_get_pclk_divider(void)
{
    return im_field_read_32(CPM->cpccr,
                            CPCCR_PCLK_DIV_MASK,
                            CPCCR_PCLK_DIV_SHIFT);
}

/**
 * @brief Write PCLK_DIV[19:16].
 * @param divider Divider field value.
 * @note divider: 0 = divide by 1, 1 = divide by 2, and so on.
 */
static inline void ll_cpm_set_pclk_divider(uint32_t divider)
{
    CPM->cpccr = im_field_write_32(CPM->cpccr,
                                   CPCCR_PCLK_DIV_MASK,
                                   CPCCR_PCLK_DIV_SHIFT,
                                   divider);
}

/**
 * @brief Read H2CLK_DIV[15:12].
 * @return H2CLK divider field value.
 * @note divider: 0 = divide by 1, 1 = divide by 2, and so on.
 */
static inline uint32_t ll_cpm_get_h2clk_divider(void)
{
    return im_field_read_32(CPM->cpccr,
                            CPCCR_H2CLK_DIV_MASK,
                            CPCCR_H2CLK_DIV_SHIFT);
}

/**
 * @brief Write H2CLK_DIV[15:12].
 * @param divider Divider field value.
 * @note divider: 0 = divide by 1, 1 = divide by 2, and so on.
 */
static inline void ll_cpm_set_h2clk_divider(uint32_t divider)
{
    CPM->cpccr = im_field_write_32(CPM->cpccr,
                                   CPCCR_H2CLK_DIV_MASK,
                                   CPCCR_H2CLK_DIV_SHIFT,
                                   divider);
}

/**
 * @brief Read H1CLK_DIV[11:8].
 * @return H1CLK divider field value.
 * @note divider: 0 = divide by 1, 1 = divide by 2, and so on.
 */
static inline uint32_t ll_cpm_get_h1clk_divider(void)
{
    return im_field_read_32(CPM->cpccr,
                            CPCCR_H1CLK_DIV_MASK,
                            CPCCR_H1CLK_DIV_SHIFT);
}

/**
 * @brief Write H1CLK_DIV[11:8].
 * @param divider Divider field value.
 * @note divider: 0 = divide by 1, 1 = divide by 2, and so on.
 */
static inline void ll_cpm_set_h1clk_divider(uint32_t divider)
{
    CPM->cpccr = im_field_write_32(CPM->cpccr,
                                   CPCCR_H1CLK_DIV_MASK,
                                   CPCCR_H1CLK_DIV_SHIFT,
                                   divider);
}

/**
 * @brief Read L2CLK_DIV[7:4].
 * @return L2CLK divider field value.
 * @note divider: 0 = divide by 1, 1 = divide by 2, and so on.
 */
static inline uint32_t ll_cpm_get_l2clk_divider(void)
{
    return im_field_read_32(CPM->cpccr,
                            CPCCR_L2CLK_DIV_MASK,
                            CPCCR_L2CLK_DIV_SHIFT);
}

/**
 * @brief Write L2CLK_DIV[7:4].
 * @param divider Divider field value.
 * @note divider: 0 = divide by 1, 1 = divide by 2, and so on.
 */
static inline void ll_cpm_set_l2clk_divider(uint32_t divider)
{
    CPM->cpccr = im_field_write_32(CPM->cpccr,
                                   CPCCR_L2CLK_DIV_MASK,
                                   CPCCR_L2CLK_DIV_SHIFT,
                                   divider);
}

/**
 * @brief Read CCLK_DIV[3:0].
 * @return CCLK divider field value.
 * @note divider: 0 = divide by 1, 1 = divide by 2, and so on.
 */
static inline uint32_t ll_cpm_get_cclk_divider(void)
{
    return im_field_read_32(CPM->cpccr,
                            CPCCR_CCLK_DIV_MASK,
                            CPCCR_CCLK_DIV_SHIFT);
}

/**
 * @brief Write CCLK_DIV[3:0].
 * @param divider Divider field value.
 * @note divider: 0 = divide by 1, 1 = divide by 2, and so on.
 */
static inline void ll_cpm_set_cclk_divider(uint32_t divider)
{
    CPM->cpccr = im_field_write_32(CPM->cpccr,
                                   CPCCR_CCLK_DIV_MASK,
                                   CPCCR_CCLK_DIV_SHIFT,
                                   divider);
}

/* ================================================================
 * CPPCR — PLL Control (0x00C)
 * bit layout: ADAC_PD[31], APLL_BP[30], MDAC_PD[29], MPLL_BP[28],
 *             PLLST[7:0]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the CPPCR register.
 * @return Current CPPCR register value.
 */
static inline uint32_t ll_cpm_get_cppcr(void)
{
    return CPM->cppcr;
}

/**
 * @brief Write the CPPCR register.
 * @param value CPPCR register value.
 */
static inline void ll_cpm_set_cppcr(uint32_t value)
{
    CPM->cppcr = value;
}

/**
 * @brief Read ADAC_PD[31].
 * @return true when the ADAC power-down bit is set, otherwise false.
 * @note true means ADAC is inactive; false means ADAC is active.
 */
static inline bool ll_cpm_is_adac_pd_set(void)
{
    return (CPM->cppcr & ((uint32_t)1U << CPPCR_ADAC_PD_BIT)) != 0U;
}

/**
 * @brief Set ADAC_PD[31].
 * @note Set to 1 to make ADAC inactive.
 */
static inline void ll_cpm_set_adac_pd(void)
{
    CPM->cppcr |= ((uint32_t)1U << CPPCR_ADAC_PD_BIT);
}

/**
 * @brief Clear ADAC_PD[31].
 * @note Clear to 0 to make ADAC active.
 */
static inline void ll_cpm_clear_adac_pd(void)
{
    CPM->cppcr &= ~((uint32_t)1U << CPPCR_ADAC_PD_BIT);
}

/**
 * @brief Read APLL_BP[30].
 * @return true when the APLL bypass bit is set, otherwise false.
 * @note true means APLL is bypassed; false means APLL is not bypassed.
 */
static inline bool ll_cpm_is_apll_bypass_set(void)
{
    return (CPM->cppcr & ((uint32_t)1U << CPPCR_APLL_BP_BIT)) != 0U;
}

/**
 * @brief Set APLL_BP[30].
 * @note Set to 1 to bypass APLL.
 */
static inline void ll_cpm_set_apll_bypass(void)
{
    CPM->cppcr |= ((uint32_t)1U << CPPCR_APLL_BP_BIT);
}

/**
 * @brief Clear APLL_BP[30].
 * @note Clear to 0 to stop bypassing APLL.
 */
static inline void ll_cpm_clear_apll_bypass(void)
{
    CPM->cppcr &= ~((uint32_t)1U << CPPCR_APLL_BP_BIT);
}

/**
 * @brief Read MDAC_PD[29].
 * @return true when the MDAC power-down bit is set, otherwise false.
 * @note true means MDAC is inactive; false means MDAC is active.
 */
static inline bool ll_cpm_is_mdac_pd_set(void)
{
    return (CPM->cppcr & ((uint32_t)1U << CPPCR_MDAC_PD_BIT)) != 0U;
}

/**
 * @brief Set MDAC_PD[29].
 * @note Set to 1 to make MDAC inactive.
 */
static inline void ll_cpm_set_mdac_pd(void)
{
    CPM->cppcr |= ((uint32_t)1U << CPPCR_MDAC_PD_BIT);
}

/**
 * @brief Clear MDAC_PD[29].
 * @note Clear to 0 to make MDAC active.
 */
static inline void ll_cpm_clear_mdac_pd(void)
{
    CPM->cppcr &= ~((uint32_t)1U << CPPCR_MDAC_PD_BIT);
}

/**
 * @brief Read MPLL_BP[28].
 * @return true when the MPLL bypass bit is set, otherwise false.
 * @note true means MPLL is bypassed; false means MPLL is not bypassed.
 */
static inline bool ll_cpm_is_mpll_bypass_set(void)
{
    return (CPM->cppcr & ((uint32_t)1U << CPPCR_MPLL_BP_BIT)) != 0U;
}

/**
 * @brief Set MPLL_BP[28].
 * @note Set to 1 to bypass MPLL.
 */
static inline void ll_cpm_set_mpll_bypass(void)
{
    CPM->cppcr |= ((uint32_t)1U << CPPCR_MPLL_BP_BIT);
}

/**
 * @brief Clear MPLL_BP[28].
 * @note Clear to 0 to stop bypassing MPLL.
 */
static inline void ll_cpm_clear_mpll_bypass(void)
{
    CPM->cppcr &= ~((uint32_t)1U << CPPCR_MPLL_BP_BIT);
}

/**
 * @brief Read PLLST[7:0].
 * @return PLL stable-time field value.
 * @note Reset value is 0x20. This field controls the stable-time for all
 *       PLLs (APLL, MPLL).
 */
static inline uint32_t ll_cpm_get_pllst(void)
{
    return im_field_read_32(CPM->cppcr,
                            CPPCR_PLLST_MASK,
                            CPPCR_PLLST_SHIFT);
}

/**
 * @brief Write PLLST[7:0].
 * @param value PLL stable-time field value.
 * @note value is the number of RTCLK cycles to wait before PLL_ON is set.
 */
static inline void ll_cpm_set_pllst(uint32_t value)
{
    CPM->cppcr = im_field_write_32(CPM->cppcr,
                                   CPPCR_PLLST_MASK,
                                   CPPCR_PLLST_SHIFT,
                                   value);
}

/* ================================================================
 * PLL — Generic PLL Operations (APLL/MPLL)
 *
 * These helpers operate on APLL (CPAPCR, 0x10) and MPLL (CPMPCR, 0x14)
 * register blocks.  The CPAPACR (0x018) and CPMPACR (0x01C) auxiliary
 * registers are covered separately below.
 * bit layout: M[31:20], N[19:14], OD1[13:11], OD2[10:8], DSMPD[7],
 *             PHASEPD[6], POSTDIVPD[5], VCOPD[4], PLL_ON[3],
 *             LOCK[2], PLLEN[0]
 * @note The CPM spec recommends the OD1 divider factor be greater than the
 *       OD2 divider factor. Equal factors are acceptable, but OD1 must not be
 *       smaller than OD2.
 * ---------------------------------------------------------------- */

/**
 * @brief Read one PLL register value.
 * @param pll PLL register pointer.
 * @return Current PLL register value.
 */
static inline uint32_t ll_cpm_pll_get_value(const volatile uint32_t *pll)
{
    return *pll;
}

/**
 * @brief Write one PLL register value.
 * @param pll PLL register pointer.
 * @param value PLL register value.
 * @note This is a whole-register write. Prefer field helpers when changing
 *       divider or power bits so unrelated bits are preserved.
 */
static inline void ll_cpm_pll_set_value(volatile uint32_t *pll, uint32_t value)
{
    *pll = value;
}
/**
 * @brief Read M[31:20].
 * @param pll PLL register pointer.
 * @return PLL feedback divider field value.
 */
static inline uint32_t ll_cpm_pll_get_feedback_divider(
    const volatile uint32_t *pll)
{
    return im_field_read_32(*pll, PLL_M_MASK, PLL_M_SHIFT);
}

/**
 * @brief Write M[31:20].
 * @param pll PLL register pointer.
 * @param feedback_divider PLL feedback divider field value.
 * @note feedback_divider is the PLL M field value.
 */
static inline void ll_cpm_pll_set_feedback_divider(
    volatile uint32_t *pll,
    uint32_t feedback_divider)
{
    *pll = im_field_write_32(*pll,
                             PLL_M_MASK,
                             PLL_M_SHIFT,
                             feedback_divider);
}

/**
 * @brief Read N[19:14].
 * @param pll PLL register pointer.
 * @return PLL reference divider field value.
 */
static inline uint32_t ll_cpm_pll_get_reference_divider(
    const volatile uint32_t *pll)
{
    return im_field_read_32(*pll, PLL_N_MASK, PLL_N_SHIFT);
}

/**
 * @brief Write N[19:14].
 * @param pll PLL register pointer.
 * @param reference_divider PLL reference divider field value.
 * @note reference_divider is the PLL N field value.
 */
static inline void ll_cpm_pll_set_reference_divider(
    volatile uint32_t *pll,
    uint32_t reference_divider)
{
    *pll = im_field_write_32(*pll,
                             PLL_N_MASK,
                             PLL_N_SHIFT,
                             reference_divider);
}

/**
 * @brief Read OD1[13:11].
 * @param pll PLL register pointer.
 * @return PLL output divider1 field value.
 * @note The OD1 divider factor should be greater than or equal to the OD2
 *       divider factor.
 */
static inline uint32_t ll_cpm_pll_get_output_divider1(
    const volatile uint32_t *pll)
{
    return im_field_read_32(*pll, PLL_OD1_MASK, PLL_OD1_SHIFT);
}

/**
 * @brief Write OD1[13:11].
 * @param pll PLL register pointer.
 * @param output_divider1 PLL output divider1 field value.
 * @note output_divider1 is the PLL OD1 field value.
 * @note Program OD1 so its divider factor is not smaller than the OD2 divider
 *       factor. The spec prefers OD1 > OD2; OD1 == OD2 is acceptable.
 */
static inline void ll_cpm_pll_set_output_divider1(
    volatile uint32_t *pll,
    uint32_t output_divider1)
{
    *pll = im_field_write_32(*pll,
                             PLL_OD1_MASK,
                             PLL_OD1_SHIFT,
                             output_divider1);
}

/**
 * @brief Read OD2[10:8].
 * @param pll PLL register pointer.
 * @return PLL output divider2 field value.
 * @note The OD2 divider factor should be less than or equal to the OD1
 *       divider factor.
 */
static inline uint32_t ll_cpm_pll_get_output_divider2(
    const volatile uint32_t *pll)
{
    return im_field_read_32(*pll, PLL_OD2_MASK, PLL_OD2_SHIFT);
}

/**
 * @brief Write OD2[10:8].
 * @param pll PLL register pointer.
 * @param output_divider2 PLL output divider2 field value.
 * @note output_divider2 is the PLL OD2 field value.
 * @note Program OD2 so its divider factor is not greater than the OD1 divider
 *       factor. The spec prefers OD1 > OD2; OD1 == OD2 is acceptable.
 */
static inline void ll_cpm_pll_set_output_divider2(
    volatile uint32_t *pll,
    uint32_t output_divider2)
{
    *pll = im_field_write_32(*pll,
                             PLL_OD2_MASK,
                             PLL_OD2_SHIFT,
                             output_divider2);
}

/**
 * @brief Read DSMPD[7].
 * @param pll PLL register pointer.
 * @return true when the DSM power-down bit is set, otherwise false.
 * @note true means DSM is powered down; false means DSM is powered on.
 */
static inline bool ll_cpm_pll_is_dsmpd_set(const volatile uint32_t *pll)
{
    return (*pll & ((uint32_t)1U << PLL_DSMPD_BIT)) != 0U;
}

/**
 * @brief Set DSMPD[7].
 * @param pll PLL register pointer.
 * @note Set to 1 to power down DSM.
 */
static inline void ll_cpm_pll_set_dsmpd(volatile uint32_t *pll)
{
    *pll |= ((uint32_t)1U << PLL_DSMPD_BIT);
}

/**
 * @brief Clear DSMPD[7].
 * @param pll PLL register pointer.
 * @note Clear to 0 to power on DSM.
 */
static inline void ll_cpm_pll_clear_dsmpd(volatile uint32_t *pll)
{
    *pll &= ~((uint32_t)1U << PLL_DSMPD_BIT);
}

/**
 * @brief Read PHASEPD[6].
 * @param pll PLL register pointer.
 * @return true when the phase power-down bit is set, otherwise false.
 * @note true means the spare phase clock generator is powered down.
 */
static inline bool ll_cpm_pll_is_phasepd_set(const volatile uint32_t *pll)
{
    return (*pll & ((uint32_t)1U << PLL_PHASEPD_BIT)) != 0U;
}

/**
 * @brief Set PHASEPD[6].
 * @param pll PLL register pointer.
 * @note Set to 1 to power down the spare phase clock generator.
 */
static inline void ll_cpm_pll_set_phasepd(volatile uint32_t *pll)
{
    *pll |= ((uint32_t)1U << PLL_PHASEPD_BIT);
}

/**
 * @brief Clear PHASEPD[6].
 * @param pll PLL register pointer.
 * @note Clear to 0 to power on the spare phase clock generator.
 */
static inline void ll_cpm_pll_clear_phasepd(volatile uint32_t *pll)
{
    *pll &= ~((uint32_t)1U << PLL_PHASEPD_BIT);
}

/**
 * @brief Read POSTDIVPD[5].
 * @param pll PLL register pointer.
 * @return true when the post-divider power-down bit is set, otherwise false.
 * @note This bit is read-only. true means the post-divider is powered down.
 */
static inline bool ll_cpm_pll_is_postdivpd_set(const volatile uint32_t *pll)
{
    return (*pll & ((uint32_t)1U << PLL_POSTDIVPD_BIT)) != 0U;
}

/**
 * @brief Read VCOPD[4].
 * @param pll PLL register pointer.
 * @return true when the VCO power-down bit is set, otherwise false.
 * @note true means VCO output is powered down.
 */
static inline bool ll_cpm_pll_is_vcopd_set(const volatile uint32_t *pll)
{
    return (*pll & ((uint32_t)1U << PLL_VCOPD_BIT)) != 0U;
}

/**
 * @brief Set VCOPD[4].
 * @param pll PLL register pointer.
 * @note Set to 1 to power down VCO output.
 */
static inline void ll_cpm_pll_set_vcopd(volatile uint32_t *pll)
{
    *pll |= ((uint32_t)1U << PLL_VCOPD_BIT);
}

/**
 * @brief Clear VCOPD[4].
 * @param pll PLL register pointer.
 * @note Clear to 0 to power on VCO output.
 */
static inline void ll_cpm_pll_clear_vcopd(volatile uint32_t *pll)
{
    *pll &= ~((uint32_t)1U << PLL_VCOPD_BIT);
}

/**
 * @brief Read PLL_ON[3].
 * @param pll PLL register pointer.
 * @return true when the PLL on bit is set, otherwise false.
 * @note true means the PLL has turned on after the configured stable time.
 */
static inline bool ll_cpm_pll_is_on(const volatile uint32_t *pll)
{
    return (*pll & ((uint32_t)1U << PLL_ON_BIT)) != 0U;
}

/**
 * @brief Read LOCK[2].
 * @param pll PLL register pointer.
 * @return true when the PLL lock bit is set, otherwise false.
 * @note true means the PLL output is locked.
 */
static inline bool ll_cpm_pll_is_locked(const volatile uint32_t *pll)
{
    return (*pll & ((uint32_t)1U << PLL_LOCK_BIT)) != 0U;
}

/**
 * @brief Check whether PLLEN[0] is set.
 * @param pll PLL register pointer.
 * @return true when the PLL enable bit is set, otherwise false.
 */
static inline bool ll_cpm_pll_is_enabled(const volatile uint32_t *pll)
{
    return (*pll & ((uint32_t)1U << PLL_ENABLE_BIT)) != 0U;
}

/**
 * @brief Set PLLEN[0].
 * @param pll PLL register pointer.
 * @note Set to 1 to start PLL phase alignment. PLL_LOCK becomes 1 after the
 *       PLL output locks.
 */
static inline void ll_cpm_pll_set_enable(volatile uint32_t *pll)
{
    *pll |= ((uint32_t)1U << PLL_ENABLE_BIT);
}

/**
 * @brief Clear PLLEN[0].
 * @param pll PLL register pointer.
 * @note Clear to 0 to disable PLL phase alignment.
 */
static inline void ll_cpm_pll_clear_enable(volatile uint32_t *pll)
{
    *pll &= ~((uint32_t)1U << PLL_ENABLE_BIT);
}
/* ================================================================
 * CPAPACR — APLL Auxiliary Control (0x018)
 * bit layout: FRAC[23:0]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the CPAPACR register.
 * @return Current CPAPACR register value.
 */
static inline uint32_t ll_cpm_get_cpapacr(void)
{
    return CPM->cpapacr;
}

/**
 * @brief Write the CPAPACR register.
 * @param value CPAPACR register value.
 * @note Only bits 23:0 are defined for APLL FRAC. Bits 31:24 are reserved.
 * @note Prefer ll_cpm_set_apll_frac() when only APLL FRAC changes.
 */
static inline void ll_cpm_set_cpapacr(uint32_t value)
{
    CPM->cpapacr = value;
}

/**
 * @brief Read FRAC[23:0] in CPAPACR.
 * @return APLL fractional divider field value.
 */
static inline uint32_t ll_cpm_get_apll_frac(void)
{
    return im_field_read_32(CPM->cpapacr,
                            PLL_FRAC_MASK,
                            PLL_FRAC_SHIFT);
}

/**
 * @brief Write FRAC[23:0] in CPAPACR.
 * @param frac APLL fractional divider field value.
 * @note frac is the 24-bit fractional part. PLL divider contribution is
 *       frac / 2^24.
 */
static inline void ll_cpm_set_apll_frac(uint32_t frac)
{
    CPM->cpapacr = im_field_write_32(CPM->cpapacr,
                                     PLL_FRAC_MASK,
                                     PLL_FRAC_SHIFT,
                                     frac);
}

/* ================================================================
 * CPMPACR — MPLL Auxiliary Control (0x01C)
 * bit layout: FRAC[23:0]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the CPMPACR register.
 * @return Current CPMPACR register value.
 */
static inline uint32_t ll_cpm_get_cpmpacr(void)
{
    return CPM->cpmpacr;
}

/**
 * @brief Write the CPMPACR register.
 * @param value CPMPACR register value.
 * @note Use this as a whole-register write only when preserving reserved bits.
 */
static inline void ll_cpm_set_cpmpacr(uint32_t value)
{
    CPM->cpmpacr = value;
}

/**
 * @brief Read FRAC[23:0] in CPMPACR.
 * @return MPLL fractional divider field value.
 */
static inline uint32_t ll_cpm_get_mpll_frac(void)
{
    return im_field_read_32(CPM->cpmpacr,
                            PLL_FRAC_MASK,
                            PLL_FRAC_SHIFT);
}

/**
 * @brief Write FRAC[23:0] in CPMPACR.
 * @param frac MPLL fractional divider field value.
 * @note frac is the 24-bit fractional part. PLL divider contribution is
 *       frac / 2^24.
 */
static inline void ll_cpm_set_mpll_frac(uint32_t frac)
{
    CPM->cpmpacr = im_field_write_32(CPM->cpmpacr,
                                     PLL_FRAC_MASK,
                                     PLL_FRAC_SHIFT,
                                     frac);
}

/* ================================================================
 * CPCCR1 — HM/PM/V0 Clock Control (0x02C)
 * bit layout: V0_SRC[31:30], V0_CE[29], V0_STOP[28],
 *             V0CLK_DIV[27:24], HM_PM_SRC[10:9], HM_PM_CE[8],
 *             PMCLK_DIV[7:4]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the CPCCR1 register.
 * @return Current CPCCR1 register value.
 */
static inline uint32_t ll_cpm_get_cpccr1(void)
{
    return CPM->cpccr1;
}

/**
 * @brief Write the CPCCR1 register.
 * @param value CPCCR1 register value.
 */
static inline void ll_cpm_set_cpccr1(uint32_t value)
{
    CPM->cpccr1 = value;
}

/**
 * @brief Read V0_SRC[31:30].
 * @return Main clock source field value.
 * @note source: 0 = no clock, 1 = SCLK_A, 2 = MPLL.
 */
static inline uint32_t ll_cpm_get_v0_source(void)
{
    return im_field_read_32(CPM->cpccr1,
                            CPCCR1_V0_SRC_MASK,
                            CPCCR1_V0_SRC_SHIFT);
}

/**
 * @brief Write V0_SRC[31:30].
 * @param source Main clock source field value.
 * @note source: 0 = no clock, 1 = SCLK_A, 2 = MPLL.
 */
static inline void ll_cpm_set_v0_source(cpm_main_source_t source)
{
    CPM->cpccr1 = im_field_write_32(CPM->cpccr1,
                                    CPCCR1_V0_SRC_MASK,
                                    CPCCR1_V0_SRC_SHIFT,
                                    source);
}

/**
 * @brief Check whether V0_CE[29] is set.
 * @return true when set, false when clear.
 */
static inline bool ll_cpm_is_v0_clock_update(void)
{
    return (CPM->cpccr1 & ((uint32_t)1U << CPCCR1_V0_CE_BIT)) != 0U;
}

/**
 * @brief Set V0_CE[29].
 * @note Set this bit after changing V0 clock source, divider, or stop fields,
 *       then clear it after the update request is written.
 */
static inline void ll_cpm_set_v0_clock_update(void)
{
    CPM->cpccr1 |= ((uint32_t)1U << CPCCR1_V0_CE_BIT);
}

/**
 * @brief Clear V0_CE[29].
 * @note Clear this bit after setting the V0 clock update bit.
 */
static inline void ll_cpm_clear_v0_clock_update(void)
{
    CPM->cpccr1 &= ~((uint32_t)1U << CPCCR1_V0_CE_BIT);
}

/**
 * @brief Read V0_STOP[28].
 * @return true when V0 clock stop is requested, otherwise false.
 * @note true means V0 clock stops when CE_V0 is set.
 */
static inline bool ll_cpm_is_v0_clock_stopped(void)
{
    return (CPM->cpccr1 & ((uint32_t)1U << CPCCR1_V0_STOP_BIT)) != 0U;
}

/**
 * @brief Set V0_STOP[28].
 * @note Set STOP to 1 and then set CE_V0 to stop the V0 clock.
 */
static inline void ll_cpm_stop_v0_clock(void)
{
    CPM->cpccr1 |= ((uint32_t)1U << CPCCR1_V0_STOP_BIT);
}

/**
 * @brief Clear V0_STOP[28].
 * @note Clear STOP to 0 and then set CE_V0 to let the V0 clock run.
 */
static inline void ll_cpm_run_v0_clock(void)
{
    CPM->cpccr1 &= ~((uint32_t)1U << CPCCR1_V0_STOP_BIT);
}

/**
 * @brief Read V0CLK_DIV[27:24].
 * @return V0 clock divider field value.
 */
static inline uint32_t ll_cpm_get_v0clk_divider(void)
{
    return im_field_read_32(CPM->cpccr1,
                            CPCCR1_V0CLK_DIV_MASK,
                            CPCCR1_V0CLK_DIV_SHIFT);
}

/**
 * @brief Write V0CLK_DIV[27:24].
 * @param divider Divider field value.
 * @note divider: 0 = divide by 1, 1 = divide by 2, and so on.
 */
static inline void ll_cpm_set_v0clk_divider(uint32_t divider)
{
    CPM->cpccr1 = im_field_write_32(CPM->cpccr1,
                                    CPCCR1_V0CLK_DIV_MASK,
                                    CPCCR1_V0CLK_DIV_SHIFT,
                                    divider);
}

/**
 * @brief Read HM_PM_SRC[10:9].
 * @return Main clock source field value.
 * @note source: 0 = no clock, 1 = SCLK_A, 2 = MPLL.
 */
static inline uint32_t ll_cpm_get_hm_pm_source(void)
{
    return im_field_read_32(CPM->cpccr1,
                            CPCCR1_HM_PM_SRC_MASK,
                            CPCCR1_HM_PM_SRC_SHIFT);
}

/**
 * @brief Write HM_PM_SRC[10:9].
 * @param source Main clock source field value.
 * @note source: 0 = no clock, 1 = SCLK_A, 2 = MPLL.
 */
static inline void ll_cpm_set_hm_pm_source(cpm_main_source_t source)
{
    CPM->cpccr1 = im_field_write_32(CPM->cpccr1,
                                    CPCCR1_HM_PM_SRC_MASK,
                                    CPCCR1_HM_PM_SRC_SHIFT,
                                    source);
}

/**
 * @brief Check whether HM_PM_CE[8] is set.
 * @return true when set, false when clear.
 */
static inline bool ll_cpm_is_hm_pm_clock_update(void)
{
    return (CPM->cpccr1 & ((uint32_t)1U << CPCCR1_HM_PM_CE_BIT)) != 0U;
}

/**
 * @brief Set HM_PM_CE[8].
 * @note Set this bit after changing HM/PM clock source or divider fields, then
 *       clear it after the update request is written.
 */
static inline void ll_cpm_set_hm_pm_clock_update(void)
{
    CPM->cpccr1 |= ((uint32_t)1U << CPCCR1_HM_PM_CE_BIT);
}

/**
 * @brief Clear HM_PM_CE[8].
 * @note Clear this bit after setting the HM/PM clock update bit.
 */
static inline void ll_cpm_clear_hm_pm_clock_update(void)
{
    CPM->cpccr1 &= ~((uint32_t)1U << CPCCR1_HM_PM_CE_BIT);
}

/**
 * @brief Read PMCLK_DIV[7:4].
 * @return PMCLK divider field value.
 */
static inline uint32_t ll_cpm_get_pmclk_divider(void)
{
    return im_field_read_32(CPM->cpccr1,
                            CPCCR1_PMCLK_DIV_MASK,
                            CPCCR1_PMCLK_DIV_SHIFT);
}

/**
 * @brief Write PMCLK_DIV[7:4].
 * @param divider Divider field value.
 * @note divider: 0 = divide by 1, 1 = divide by 2, and so on.
 */
static inline void ll_cpm_set_pmclk_divider(uint32_t divider)
{
    CPM->cpccr1 = im_field_write_32(CPM->cpccr1,
                                    CPCCR1_PMCLK_DIV_MASK,
                                    CPCCR1_PMCLK_DIV_SHIFT,
                                    divider);
}

/* ================================================================
 * CPSPR — Clock Switch Parameter (0x034)
 * ---------------------------------------------------------------- */

/**
 * @brief Read the CPSPR register.
 * @return Current CPSPR register value.
 */
static inline uint32_t ll_cpm_get_cpspr(void)
{
    return CPM->cpspr;
}

/**
 * @brief Write the CPSPR register.
 * @param value CPSPR register value.
 * @note CPSPR is a scratch-pad register. Write CPSPPR key 0x5A5A before
 *       writing CPSPR; otherwise CPSPR is write-protected.
 */
static inline void ll_cpm_set_cpspr(uint32_t value)
{
    CPM->cpspr = value;
}

/* ================================================================
 * CPSPPR — Clock Switch Parameter Protection (0x038)
 * bit layout: KEY[15:0]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the CPSPPR register.
 * @return Current CPSPPR register value.
 */
static inline uint32_t ll_cpm_get_cpsppr(void)
{
    return CPM->cpsppr;
}

/**
 * @brief Write the CPSPPR register.
 * @param value CPSPPR register value.
 * @note Only bits 15:0 are defined. Write 0x5A5A to allow CPSPR writes.
 * @note Prefer ll_cpm_set_cpsppr_key() when only the protection key changes.
 */
static inline void ll_cpm_set_cpsppr(uint32_t value)
{
    CPM->cpsppr = value;
}

/**
 * @brief Read KEY[15:0].
 * @return CPSPPR key field value.
 */
static inline uint32_t ll_cpm_get_cpsppr_key(void)
{
    return im_field_read_32(CPM->cpsppr,
                            CPSPPR_KEY_MASK,
                            CPSPPR_KEY_SHIFT);
}

/**
 * @brief Write KEY[15:0].
 * @param key CPSPPR key field value.
 * @note key = CPSPPR_KEY_VALUE allows CPSPR writes. Any other value keeps
 *       CPSPR write-protected.
 */
static inline void ll_cpm_set_cpsppr_key(uint32_t key)
{
    CPM->cpsppr = im_field_write_32(CPM->cpsppr,
                                    CPSPPR_KEY_MASK,
                                    CPSPPR_KEY_SHIFT,
                                    key);
}

/* ================================================================
 * USBPCR — USB Parameter Control (0x03C)
 * bit layout: POR[22]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the USBPCR register.
 * @return Current USBPCR register value.
 */
static inline uint32_t ll_cpm_get_usbpcr(void)
{
    return CPM->usbpcr;
}

/**
 * @brief Write the USBPCR register.
 * @param value USBPCR register value.
 * @note Only POR is defined here. Prefer ll_cpm_set_usb_por() or
 *       ll_cpm_clear_usb_por() when only USB PHY POR changes.
 */
static inline void ll_cpm_set_usbpcr(uint32_t value)
{
    CPM->usbpcr = value;
}

/**
 * @brief Read POR[22].
 * @return true when the POR bit is set, otherwise false.
 * @note true means USB PHY reset is asserted.
 */
static inline bool ll_cpm_is_usb_por_set(void)
{
    return (CPM->usbpcr & ((uint32_t)1U << USBPCR_POR_BIT)) != 0U;
}

/**
 * @brief Set POR[22].
 * @note Set to 1 to reset USB PHY.
 */
static inline void ll_cpm_set_usb_por(void)
{
    CPM->usbpcr |= ((uint32_t)1U << USBPCR_POR_BIT);
}

/**
 * @brief Clear POR[22].
 * @note Clear to 0 to release USB PHY from reset.
 */
static inline void ll_cpm_clear_usb_por(void)
{
    CPM->usbpcr &= ~((uint32_t)1U << USBPCR_POR_BIT);
}

/* ================================================================
 * USBRDT — USB Reset Detect Timer (0x040)
 * bit layout: UTMI_RST[27], IDDIG_EN[1], IDDIG_REG[0]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the USBRDT register.
 * @return Current USBRDT register value.
 */
static inline uint32_t ll_cpm_get_usbrdt(void)
{
    return CPM->usbrdt;
}

/**
 * @brief Write the USBRDT register.
 * @param value USBRDT register value.
 * @note Prefer bit helpers when only UTMI reset or IDDIG control changes.
 */
static inline void ll_cpm_set_usbrdt(uint32_t value)
{
    CPM->usbrdt = value;
}

/**
 * @brief Read UTMI_RST[27].
 * @return true when the UTMI reset bit is set (PHY released from reset),
 *         false when the bit is clear (PHY held in reset).
 * @note true means USB PHY UTMI is not in reset; false means reset is asserted.
 */
static inline bool ll_cpm_is_usb_utmi_reset_released(void)
{
    return (CPM->usbrdt & ((uint32_t)1U << USBRDT_UTMI_RST_BIT)) != 0U;
}

/**
 * @brief Assert USB PHY UTMI reset by clearing UTMI_RST[27] to 0.
 * @note Clear to 0 to hold USB PHY UTMI in reset.
 */
static inline void ll_cpm_assert_usb_utmi_reset(void)
{
    CPM->usbrdt &= ~((uint32_t)1U << USBRDT_UTMI_RST_BIT);
}

/**
 * @brief Release USB PHY UTMI from reset by setting UTMI_RST[27] to 1.
 * @note Set to 1 to release USB PHY UTMI from reset.
 */
static inline void ll_cpm_release_usb_utmi_reset(void)
{
    CPM->usbrdt |= ((uint32_t)1U << USBRDT_UTMI_RST_BIT);
}

/**
 * @brief Read IDDIG_EN[1].
 * @return true when software IDDIG control is enabled, otherwise false.
 * @note true makes the IDDIG pin value come from IDDIG_REG.
 */
static inline bool ll_cpm_is_usb_iddig_control_enabled(void)
{
    return (CPM->usbrdt & ((uint32_t)1U << USBRDT_IDDIG_EN_BIT)) != 0U;
}

/**
 * @brief Set IDDIG_EN[1].
 * @note Set to 1 so the IDDIG pin value is controlled by IDDIG_REG.
 */
static inline void ll_cpm_enable_usb_iddig_control(void)
{
    CPM->usbrdt |= ((uint32_t)1U << USBRDT_IDDIG_EN_BIT);
}

/**
 * @brief Clear IDDIG_EN[1].
 * @note Clear to 0 so the IDDIG pin value follows the PHY UTMI IDDIG signal
 *       in OTG mode.
 */
static inline void ll_cpm_disable_usb_iddig_control(void)
{
    CPM->usbrdt &= ~((uint32_t)1U << USBRDT_IDDIG_EN_BIT);
}

/**
 * @brief Read IDDIG_REG[0].
 * @return USB IDDIG field value.
 */
static inline uint32_t ll_cpm_get_usb_iddig(void)
{
    return im_field_read_32(CPM->usbrdt,
                            USBRDT_IDDIG_REG_MASK,
                            USBRDT_IDDIG_REG_SHIFT);
}

/**
 * @brief Write IDDIG_REG[0].
 * @param iddig USB IDDIG field value.
 * @note iddig: CPM_USB_IDDIG_MINI_A = mini-A, CPM_USB_IDDIG_MINI_B = mini-B.
 * @note This value is used only when IDDIG_EN is 1.
 */
static inline void ll_cpm_set_usb_iddig(cpm_usb_iddig_t iddig)
{
    CPM->usbrdt = im_field_write_32(CPM->usbrdt,
                                    USBRDT_IDDIG_REG_MASK,
                                    USBRDT_IDDIG_REG_SHIFT,
                                    iddig);
}

/* ================================================================
 * USBPCR1 — USB Parameter Control 1 (0x048)
 * bit layout: DPPD_EN[29], DMPD_EN[28]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the USBPCR1 register.
 * @return Current USBPCR1 register value.
 */
static inline uint32_t ll_cpm_get_usbpcr1(void)
{
    return CPM->usbpcr1;
}

/**
 * @brief Write the USBPCR1 register.
 * @param value USBPCR1 register value.
 * @note Prefer DPPD/DMPD helpers when only USB PHY pull-down control changes.
 */
static inline void ll_cpm_set_usbpcr1(uint32_t value)
{
    CPM->usbpcr1 = value;
}

/**
 * @brief Read DPPD_EN[29].
 * @return true when D+ pull-down control is enabled, otherwise false.
 * @note true lets the USB controller decide whether PHY D+ pull-down is used.
 */
static inline bool ll_cpm_is_usb_dp_pulldown_enabled(void)
{
    return (CPM->usbpcr1 & ((uint32_t)1U << USBPCR1_DPPD_EN_BIT)) != 0U;
}

/**
 * @brief Set DPPD_EN[29].
 * @note Set to 1 to let the USB controller control PHY D+ pull-down usage.
 */
static inline void ll_cpm_enable_usb_dp_pulldown(void)
{
    CPM->usbpcr1 |= ((uint32_t)1U << USBPCR1_DPPD_EN_BIT);
}

/**
 * @brief Clear DPPD_EN[29].
 * @note Clear to 0 to disable PHY D+ pull-down through this control path.
 */
static inline void ll_cpm_disable_usb_dp_pulldown(void)
{
    CPM->usbpcr1 &= ~((uint32_t)1U << USBPCR1_DPPD_EN_BIT);
}

/**
 * @brief Read DMPD_EN[28].
 * @return true when D- pull-down control is enabled, otherwise false.
 * @note true lets the USB controller decide whether PHY D- pull-down is used.
 */
static inline bool ll_cpm_is_usb_dm_pulldown_enabled(void)
{
    return (CPM->usbpcr1 & ((uint32_t)1U << USBPCR1_DMPD_EN_BIT)) != 0U;
}

/**
 * @brief Set DMPD_EN[28].
 * @note Set to 1 to let the USB controller control PHY D- pull-down usage.
 */
static inline void ll_cpm_enable_usb_dm_pulldown(void)
{
    CPM->usbpcr1 |= ((uint32_t)1U << USBPCR1_DMPD_EN_BIT);
}

/**
 * @brief Clear DMPD_EN[28].
 * @note Clear to 0 to disable PHY D- pull-down through this control path.
 */
static inline void ll_cpm_disable_usb_dm_pulldown(void)
{
    CPM->usbpcr1 &= ~((uint32_t)1U << USBPCR1_DMPD_EN_BIT);
}

/* ================================================================
 * OSC_CTRL — Oscillator Control (0x08C)
 * bit layout: DS[1:0]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the OSC_CTRL register.
 * @return Current OSC_CTRL register value.
 */
static inline uint32_t ll_cpm_get_osc_ctrl(void)
{
    return CPM->osc_ctrl;
}

/**
 * @brief Write the OSC_CTRL register.
 * @param value OSC_CTRL register value.
 * @note Only osc_ds bits 1:0 are defined here. Prefer the drive-strength
 *       helper when only osc_ds changes.
 */
static inline void ll_cpm_set_osc_ctrl(uint32_t value)
{
    CPM->osc_ctrl = value;
}

/**
 * @brief Read DS[1:0].
 * @return OSC PAD drive-strength field value.
 * @note For 1.8 V: values 1/2 are for 2 MHz, 2/3 are for 24/30 MHz.
 *       For 3.3 V: values 0/1 are valid for 2/24/30 MHz.
 */
static inline uint32_t ll_cpm_get_osc_drive_strength(void)
{
    return im_field_read_32(CPM->osc_ctrl,
                            OSC_CTRL_DS_MASK,
                            OSC_CTRL_DS_SHIFT);
}

/**
 * @brief Write the OSC PAD drive-strength field.
 * @param drive OSC PAD drive-strength field value.
 * @note drive is the osc_ds field. For 1.8 V, values 01/10 are for 2 MHz and
 *       10/11 are for 24/30 MHz; for 3.3 V, values 00/01 are valid for
 *       2 MHz, 24 MHz, and 30 MHz according to the CPM spec.
 */
static inline void ll_cpm_set_osc_drive_strength(cpm_osc_drive_strength_t drive)
{
    CPM->osc_ctrl = im_field_write_32(CPM->osc_ctrl,
                                      OSC_CTRL_DS_MASK,
                                      OSC_CTRL_DS_SHIFT,
                                      drive);
}

/* ================================================================
 * CPM_INTR — CPM Interrupt Status (0x0B0)
 * bit layout: ADEV[0], VBUS[1]
 * ---------------------------------------------------------------- */

/**
 * @brief Read and clear the CPM interrupt status register.
 * @return CPM interrupt status bits before they were cleared.
 * @note Reading CPM_INTR clears both ADEV and VBUS interrupt flags at once.
 *       Use this helper only when clearing the pending flags is intended. Cache
 *       the returned value, then test CPM_INTR_ADEV_BIT and CPM_INTR_VBUS_BIT
 *       from that cached value. Do not read CPM_INTR once per interrupt bit.
 */
static inline uint32_t ll_cpm_read_and_clear_intr(void)
{
    return CPM->cpm_intr;
}

/* ================================================================
 * CPM_INTRE — CPM Interrupt Enable (0x0B4)
 * bit layout: ADEV[0], VBUS[1]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the CPM interrupt-enable register.
 * @return Current CPM_INTRE register value.
 */
static inline uint32_t ll_cpm_get_intre(void)
{
    return CPM->cpm_intre;
}

/**
 * @brief Write the CPM interrupt-enable register.
 * @param value CPM_INTRE register value.
 * @note Only bits 1:0 are defined: bit 0 enables ADEV interrupt and bit 1
 *       enables VBUS interrupt.
 */
static inline void ll_cpm_set_intre(uint32_t value)
{
    CPM->cpm_intre = value;
}

/**
 * @brief Check whether ADEV[0] interrupt is enabled.
 * @return true when ADEV_INTRE is set, otherwise false.
 */
static inline bool ll_cpm_is_adev_intr_enabled(void)
{
    return (CPM->cpm_intre &
            ((uint32_t)1U << CPM_INTRE_ADEV_BIT)) != 0U;
}

/**
 * @brief Enable ADEV[0] interrupt.
 * @note Set ADEV_INTRE to 1.
 */
static inline void ll_cpm_enable_adev_intr(void)
{
    CPM->cpm_intre |= ((uint32_t)1U << CPM_INTRE_ADEV_BIT);
}

/**
 * @brief Disable ADEV[0] interrupt.
 * @note Clear ADEV_INTRE to 0.
 */
static inline void ll_cpm_disable_adev_intr(void)
{
    CPM->cpm_intre &= ~((uint32_t)1U << CPM_INTRE_ADEV_BIT);
}

/**
 * @brief Check whether VBUS[1] interrupt is enabled.
 * @return true when VBUS_INTRE is set, otherwise false.
 */
static inline bool ll_cpm_is_vbus_intr_enabled(void)
{
    return (CPM->cpm_intre &
            ((uint32_t)1U << CPM_INTRE_VBUS_BIT)) != 0U;
}

/**
 * @brief Enable VBUS[1] interrupt.
 * @note Set VBUS_INTRE to 1.
 */
static inline void ll_cpm_enable_vbus_intr(void)
{
    CPM->cpm_intre |= ((uint32_t)1U << CPM_INTRE_VBUS_BIT);
}

/**
 * @brief Disable VBUS[1] interrupt.
 * @note Clear VBUS_INTRE to 0.
 */
static inline void ll_cpm_disable_vbus_intr(void)
{
    CPM->cpm_intre &= ~((uint32_t)1U << CPM_INTRE_VBUS_BIT);
}

/* ================================================================
 * MPRIO0 — Master Priority 0 (0x0C8)
 * bit layout: CH6_HREADY_SEL[31], CH5_HREADY_SEL[30],
 *             CH7_PRIO[23:21], CH6_PRIO[20:18],
 *             CH5_PRIO[17:15], CH4_PRIO[14:12],
 *             CH3_PRIO[11:9], CH2_PRIO[8:6],
 *             CH1_PRIO[5:3], CH0_PRIO[2:0]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the MPRIO0 register.
 * @return Current MPRIO0 register value.
 */
static inline uint32_t ll_cpm_get_mprio0(void)
{
    return CPM->mprio0;
}

/**
 * @brief Write the MPRIO0 register.
 * @param value MPRIO0 register value.
 * @note This is a whole-register write. Prefer field helpers when changing
 *       one channel priority or HREADY select bit.
 */
static inline void ll_cpm_set_mprio0(uint32_t value)
{
    CPM->mprio0 = value;
}

/**
 * @brief Read CH0_PRIO[2:0] for PSRAM AXI CH0 (TNPU).
 * @return CH0 priority field value.
 * @note value range is 0..7. Larger value means higher priority.
 */
static inline uint32_t ll_cpm_get_mprio0_ch0_priority(void)
{
    return im_field_read_32(CPM->mprio0,
                            MPRIO0_CH0_PRIO_MASK,
                            MPRIO0_CH0_PRIO_SHIFT);
}

/**
 * @brief Write CH0_PRIO[2:0] for PSRAM AXI CH0 (TNPU).
 * @param priority CH0 priority field value.
 * @note priority range is 0..7. Larger value means higher priority.
 */
static inline void ll_cpm_set_mprio0_ch0_priority(uint32_t priority)
{
    CPM->mprio0 = im_field_write_32(CPM->mprio0,
                                    MPRIO0_CH0_PRIO_MASK,
                                    MPRIO0_CH0_PRIO_SHIFT,
                                    priority);
}

/**
 * @brief Read CH1_PRIO[5:3] for PSRAM AXI CH1 (CPU_V1).
 * @return CH1 priority field value.
 * @note value range is 0..7. Larger value means higher priority.
 */
static inline uint32_t ll_cpm_get_mprio0_ch1_priority(void)
{
    return im_field_read_32(CPM->mprio0,
                            MPRIO0_CH1_PRIO_MASK,
                            MPRIO0_CH1_PRIO_SHIFT);
}

/**
 * @brief Write CH1_PRIO[5:3] for PSRAM AXI CH1 (CPU_V1).
 * @param priority CH1 priority field value.
 * @note priority range is 0..7. Larger value means higher priority.
 */
static inline void ll_cpm_set_mprio0_ch1_priority(uint32_t priority)
{
    CPM->mprio0 = im_field_write_32(CPM->mprio0,
                                    MPRIO0_CH1_PRIO_MASK,
                                    MPRIO0_CH1_PRIO_SHIFT,
                                    priority);
}

/**
 * @brief Read CH2_PRIO[8:6] for PSRAM AXI CH2 (CPU_V0).
 * @return CH2 priority field value.
 * @note value range is 0..7. Larger value means higher priority.
 */
static inline uint32_t ll_cpm_get_mprio0_ch2_priority(void)
{
    return im_field_read_32(CPM->mprio0,
                            MPRIO0_CH2_PRIO_MASK,
                            MPRIO0_CH2_PRIO_SHIFT);
}

/**
 * @brief Write CH2_PRIO[8:6] for PSRAM AXI CH2 (CPU_V0).
 * @param priority CH2 priority field value.
 * @note priority range is 0..7. Larger value means higher priority.
 */
static inline void ll_cpm_set_mprio0_ch2_priority(uint32_t priority)
{
    CPM->mprio0 = im_field_write_32(CPM->mprio0,
                                    MPRIO0_CH2_PRIO_MASK,
                                    MPRIO0_CH2_PRIO_SHIFT,
                                    priority);
}

/**
 * @brief Read CH3_PRIO[11:9] for PSRAM AXI CH3 (AHB1_X0).
 * @return CH3 priority field value.
 * @note value range is 0..7. Larger value means higher priority.
 */
static inline uint32_t ll_cpm_get_mprio0_ch3_priority(void)
{
    return im_field_read_32(CPM->mprio0,
                            MPRIO0_CH3_PRIO_MASK,
                            MPRIO0_CH3_PRIO_SHIFT);
}

/**
 * @brief Write CH3_PRIO[11:9] for PSRAM AXI CH3 (AHB1_X0).
 * @param priority CH3 priority field value.
 * @note priority range is 0..7. Larger value means higher priority.
 */
static inline void ll_cpm_set_mprio0_ch3_priority(uint32_t priority)
{
    CPM->mprio0 = im_field_write_32(CPM->mprio0,
                                    MPRIO0_CH3_PRIO_MASK,
                                    MPRIO0_CH3_PRIO_SHIFT,
                                    priority);
}

/**
 * @brief Read CH4_PRIO[14:12] for PSRAM AXI CH4 (AHB1_X1).
 * @return CH4 priority field value.
 * @note value range is 0..7. Larger value means higher priority.
 */
static inline uint32_t ll_cpm_get_mprio0_ch4_priority(void)
{
    return im_field_read_32(CPM->mprio0,
                            MPRIO0_CH4_PRIO_MASK,
                            MPRIO0_CH4_PRIO_SHIFT);
}

/**
 * @brief Write CH4_PRIO[14:12] for PSRAM AXI CH4 (AHB1_X1).
 * @param priority CH4 priority field value.
 * @note priority range is 0..7. Larger value means higher priority.
 */
static inline void ll_cpm_set_mprio0_ch4_priority(uint32_t priority)
{
    CPM->mprio0 = im_field_write_32(CPM->mprio0,
                                    MPRIO0_CH4_PRIO_MASK,
                                    MPRIO0_CH4_PRIO_SHIFT,
                                    priority);
}

/**
 * @brief Read CH5_PRIO[17:15] for PSRAM AXI CH5 (AHB2).
 * @return CH5 priority field value.
 * @note value range is 0..7. Larger value means higher priority.
 */
static inline uint32_t ll_cpm_get_mprio0_ch5_priority(void)
{
    return im_field_read_32(CPM->mprio0,
                            MPRIO0_CH5_PRIO_MASK,
                            MPRIO0_CH5_PRIO_SHIFT);
}

/**
 * @brief Write CH5_PRIO[17:15] for PSRAM AXI CH5 (AHB2).
 * @param priority CH5 priority field value.
 * @note priority range is 0..7. Larger value means higher priority.
 */
static inline void ll_cpm_set_mprio0_ch5_priority(uint32_t priority)
{
    CPM->mprio0 = im_field_write_32(CPM->mprio0,
                                    MPRIO0_CH5_PRIO_MASK,
                                    MPRIO0_CH5_PRIO_SHIFT,
                                    priority);
}

/**
 * @brief Read CH6_PRIO[20:18] for PSRAM AXI CH6 (AHB_MCU).
 * @return CH6 priority field value.
 * @note value range is 0..7. Larger value means higher priority.
 */
static inline uint32_t ll_cpm_get_mprio0_ch6_priority(void)
{
    return im_field_read_32(CPM->mprio0,
                            MPRIO0_CH6_PRIO_MASK,
                            MPRIO0_CH6_PRIO_SHIFT);
}

/**
 * @brief Write CH6_PRIO[20:18] for PSRAM AXI CH6 (AHB_MCU).
 * @param priority CH6 priority field value.
 * @note priority range is 0..7. Larger value means higher priority.
 */
static inline void ll_cpm_set_mprio0_ch6_priority(uint32_t priority)
{
    CPM->mprio0 = im_field_write_32(CPM->mprio0,
                                    MPRIO0_CH6_PRIO_MASK,
                                    MPRIO0_CH6_PRIO_SHIFT,
                                    priority);
}

/**
 * @brief Read CH7_PRIO[23:21] for PSRAM AXI CH7 (AHB0).
 * @return CH7 priority field value.
 * @note value range is 0..7. Larger value means higher priority.
 */
static inline uint32_t ll_cpm_get_mprio0_ch7_priority(void)
{
    return im_field_read_32(CPM->mprio0,
                            MPRIO0_CH7_PRIO_MASK,
                            MPRIO0_CH7_PRIO_SHIFT);
}

/**
 * @brief Write CH7_PRIO[23:21] for PSRAM AXI CH7 (AHB0).
 * @param priority CH7 priority field value.
 * @note priority range is 0..7. Larger value means higher priority.
 */
static inline void ll_cpm_set_mprio0_ch7_priority(uint32_t priority)
{
    CPM->mprio0 = im_field_write_32(CPM->mprio0,
                                    MPRIO0_CH7_PRIO_MASK,
                                    MPRIO0_CH7_PRIO_SHIFT,
                                    priority);
}

/**
 * @brief Check whether CH5_HREADY_SEL[30] is set.
 * @return true when HREADY waits for AXI handshake, otherwise false.
 * @note This controls the PSRAM AHB2AXI HREADY path for AHB_MCU.
 */
static inline bool ll_cpm_is_mprio0_ch5_hready_wait_enabled(void)
{
    return (CPM->mprio0 &
            ((uint32_t)1U << MPRIO0_CH5_HREADY_SEL_BIT)) != 0U;
}

/**
 * @brief Set CH5_HREADY_SEL[30].
 * @note Set to 1 so AHB2AXI returns HREADY after AXI handshake.
 */
static inline void ll_cpm_enable_mprio0_ch5_hready_wait(void)
{
    CPM->mprio0 |= ((uint32_t)1U << MPRIO0_CH5_HREADY_SEL_BIT);
}

/**
 * @brief Clear CH5_HREADY_SEL[30].
 * @note Clear to 0 so AHB2AXI returns HREADY without waiting for AXI handshake.
 */
static inline void ll_cpm_disable_mprio0_ch5_hready_wait(void)
{
    CPM->mprio0 &= ~((uint32_t)1U << MPRIO0_CH5_HREADY_SEL_BIT);
}

/**
 * @brief Check whether CH6_HREADY_SEL[31] is set.
 * @return true when HREADY waits for AXI handshake, otherwise false.
 * @note This controls the PSRAM AHB2AXI HREADY path for AHB2.
 */
static inline bool ll_cpm_is_mprio0_ch6_hready_wait_enabled(void)
{
    return (CPM->mprio0 &
            ((uint32_t)1U << MPRIO0_CH6_HREADY_SEL_BIT)) != 0U;
}

/**
 * @brief Set CH6_HREADY_SEL[31].
 * @note Set to 1 so AHB2AXI returns HREADY after AXI handshake.
 */
static inline void ll_cpm_enable_mprio0_ch6_hready_wait(void)
{
    CPM->mprio0 |= ((uint32_t)1U << MPRIO0_CH6_HREADY_SEL_BIT);
}

/**
 * @brief Clear CH6_HREADY_SEL[31].
 * @note Clear to 0 so AHB2AXI returns HREADY without waiting for AXI handshake.
 */
static inline void ll_cpm_disable_mprio0_ch6_hready_wait(void)
{
    CPM->mprio0 &= ~((uint32_t)1U << MPRIO0_CH6_HREADY_SEL_BIT);
}

/* ================================================================
 * MPRIO1 — Master Priority 1 (0x0CC)
 * bit layout: H0M2[31:30], H0M1[29:28], H0M0[27:26],
 *             X1M2[13:12], X1M1[11:10], X1M0[9:8],
 *             X0M3[7:6], X0M2[5:4], X0M1[3:2], X0M0[1:0]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the MPRIO1 register.
 * @return Current MPRIO1 register value.
 */
static inline uint32_t ll_cpm_get_mprio1(void)
{
    return CPM->mprio1;
}

/**
 * @brief Write the MPRIO1 register.
 * @param value MPRIO1 register value.
 * @note This is a whole-register write. Prefer field helpers when changing
 *       one master priority.
 */
static inline void ll_cpm_set_mprio1(uint32_t value)
{
    CPM->mprio1 = value;
}

/**
 * @brief Read X0M0[1:0] for AHB1_X0 AXI MASTER0 (MSC0).
 * @return X0M0 priority field value.
 * @note value range is 0..3. Larger value means higher priority.
 */
static inline uint32_t ll_cpm_get_mprio1_x0m0_priority(void)
{
    return im_field_read_32(CPM->mprio1,
                            MPRIO1_X0M0_PRIO_MASK,
                            MPRIO1_X0M0_PRIO_SHIFT);
}

/**
 * @brief Write X0M0[1:0] for AHB1_X0 AXI MASTER0 (MSC0).
 * @param priority X0M0 priority field value.
 * @note priority range is 0..3. Larger value means higher priority.
 */
static inline void ll_cpm_set_mprio1_x0m0_priority(uint32_t priority)
{
    CPM->mprio1 = im_field_write_32(CPM->mprio1,
                                    MPRIO1_X0M0_PRIO_MASK,
                                    MPRIO1_X0M0_PRIO_SHIFT,
                                    priority);
}

/**
 * @brief Read X0M1[3:2] for AHB1_X0 AXI MASTER1 (MSC1).
 * @return X0M1 priority field value.
 * @note value range is 0..3. Larger value means higher priority.
 */
static inline uint32_t ll_cpm_get_mprio1_x0m1_priority(void)
{
    return im_field_read_32(CPM->mprio1,
                            MPRIO1_X0M1_PRIO_MASK,
                            MPRIO1_X0M1_PRIO_SHIFT);
}

/**
 * @brief Write X0M1[3:2] for AHB1_X0 AXI MASTER1 (MSC1).
 * @param priority X0M1 priority field value.
 * @note priority range is 0..3. Larger value means higher priority.
 */
static inline void ll_cpm_set_mprio1_x0m1_priority(uint32_t priority)
{
    CPM->mprio1 = im_field_write_32(CPM->mprio1,
                                    MPRIO1_X0M1_PRIO_MASK,
                                    MPRIO1_X0M1_PRIO_SHIFT,
                                    priority);
}

/**
 * @brief Read X0M2[5:4] for AHB1_X0 AXI MASTER2 (IPU).
 * @return X0M2 priority field value.
 * @note value range is 0..3. Larger value means higher priority.
 */
static inline uint32_t ll_cpm_get_mprio1_x0m2_priority(void)
{
    return im_field_read_32(CPM->mprio1,
                            MPRIO1_X0M2_PRIO_MASK,
                            MPRIO1_X0M2_PRIO_SHIFT);
}

/**
 * @brief Write X0M2[5:4] for AHB1_X0 AXI MASTER2 (IPU).
 * @param priority X0M2 priority field value.
 * @note priority range is 0..3. Larger value means higher priority.
 */
static inline void ll_cpm_set_mprio1_x0m2_priority(uint32_t priority)
{
    CPM->mprio1 = im_field_write_32(CPM->mprio1,
                                    MPRIO1_X0M2_PRIO_MASK,
                                    MPRIO1_X0M2_PRIO_SHIFT,
                                    priority);
}

/**
 * @brief Read X0M3[7:6] for AHB1_X0 AXI MASTER3 (I2D).
 * @return X0M3 priority field value.
 * @note value range is 0..3. Larger value means higher priority.
 */
static inline uint32_t ll_cpm_get_mprio1_x0m3_priority(void)
{
    return im_field_read_32(CPM->mprio1,
                            MPRIO1_X0M3_PRIO_MASK,
                            MPRIO1_X0M3_PRIO_SHIFT);
}

/**
 * @brief Write X0M3[7:6] for AHB1_X0 AXI MASTER3 (I2D).
 * @param priority X0M3 priority field value.
 * @note priority range is 0..3. Larger value means higher priority.
 */
static inline void ll_cpm_set_mprio1_x0m3_priority(uint32_t priority)
{
    CPM->mprio1 = im_field_write_32(CPM->mprio1,
                                    MPRIO1_X0M3_PRIO_MASK,
                                    MPRIO1_X0M3_PRIO_SHIFT,
                                    priority);
}

/**
 * @brief Read X1M0[9:8] for AHB1_X1 AXI MASTER0 (DPU_AXI0).
 * @return X1M0 priority field value.
 * @note value range is 0..3. Larger value means higher priority.
 */
static inline uint32_t ll_cpm_get_mprio1_x1m0_priority(void)
{
    return im_field_read_32(CPM->mprio1,
                            MPRIO1_X1M0_PRIO_MASK,
                            MPRIO1_X1M0_PRIO_SHIFT);
}

/**
 * @brief Write X1M0[9:8] for AHB1_X1 AXI MASTER0 (DPU_AXI0).
 * @param priority X1M0 priority field value.
 * @note priority range is 0..3. Larger value means higher priority.
 */
static inline void ll_cpm_set_mprio1_x1m0_priority(uint32_t priority)
{
    CPM->mprio1 = im_field_write_32(CPM->mprio1,
                                    MPRIO1_X1M0_PRIO_MASK,
                                    MPRIO1_X1M0_PRIO_SHIFT,
                                    priority);
}

/**
 * @brief Read X1M1[11:10] for AHB1_X1 AXI MASTER1 (DPU_AXI1).
 * @return X1M1 priority field value.
 * @note value range is 0..3. Larger value means higher priority.
 */
static inline uint32_t ll_cpm_get_mprio1_x1m1_priority(void)
{
    return im_field_read_32(CPM->mprio1,
                            MPRIO1_X1M1_PRIO_MASK,
                            MPRIO1_X1M1_PRIO_SHIFT);
}

/**
 * @brief Write X1M1[11:10] for AHB1_X1 AXI MASTER1 (DPU_AXI1).
 * @param priority X1M1 priority field value.
 * @note priority range is 0..3. Larger value means higher priority.
 */
static inline void ll_cpm_set_mprio1_x1m1_priority(uint32_t priority)
{
    CPM->mprio1 = im_field_write_32(CPM->mprio1,
                                    MPRIO1_X1M1_PRIO_MASK,
                                    MPRIO1_X1M1_PRIO_SHIFT,
                                    priority);
}

/**
 * @brief Read X1M2[13:12] for AHB1_X1 AXI MASTER2 (ISP).
 * @return X1M2 priority field value.
 * @note value range is 0..3. Larger value means higher priority.
 */
static inline uint32_t ll_cpm_get_mprio1_x1m2_priority(void)
{
    return im_field_read_32(CPM->mprio1,
                            MPRIO1_X1M2_PRIO_MASK,
                            MPRIO1_X1M2_PRIO_SHIFT);
}

/**
 * @brief Write X1M2[13:12] for AHB1_X1 AXI MASTER2 (ISP).
 * @param priority X1M2 priority field value.
 * @note priority range is 0..3. Larger value means higher priority.
 */
static inline void ll_cpm_set_mprio1_x1m2_priority(uint32_t priority)
{
    CPM->mprio1 = im_field_write_32(CPM->mprio1,
                                    MPRIO1_X1M2_PRIO_MASK,
                                    MPRIO1_X1M2_PRIO_SHIFT,
                                    priority);
}

/**
 * @brief Read H0M0[27:26] for AHB0 AXI MASTER0 (MSCALER).
 * @return H0M0 priority field value.
 * @note value range is 0..3. Larger value means higher priority.
 */
static inline uint32_t ll_cpm_get_mprio1_h0m0_priority(void)
{
    return im_field_read_32(CPM->mprio1,
                            MPRIO1_H0M0_PRIO_MASK,
                            MPRIO1_H0M0_PRIO_SHIFT);
}

/**
 * @brief Write H0M0[27:26] for AHB0 AXI MASTER0 (MSCALER).
 * @param priority H0M0 priority field value.
 * @note priority range is 0..3. Larger value means higher priority.
 */
static inline void ll_cpm_set_mprio1_h0m0_priority(uint32_t priority)
{
    CPM->mprio1 = im_field_write_32(CPM->mprio1,
                                    MPRIO1_H0M0_PRIO_MASK,
                                    MPRIO1_H0M0_PRIO_SHIFT,
                                    priority);
}

/**
 * @brief Read H0M1[29:28] for AHB0 AXI MASTER1 (JPEG_ENC).
 * @return H0M1 priority field value.
 * @note value range is 0..3. Larger value means higher priority.
 */
static inline uint32_t ll_cpm_get_mprio1_h0m1_priority(void)
{
    return im_field_read_32(CPM->mprio1,
                            MPRIO1_H0M1_PRIO_MASK,
                            MPRIO1_H0M1_PRIO_SHIFT);
}

/**
 * @brief Write H0M1[29:28] for AHB0 AXI MASTER1 (JPEG_ENC).
 * @param priority H0M1 priority field value.
 * @note priority range is 0..3. Larger value means higher priority.
 */
static inline void ll_cpm_set_mprio1_h0m1_priority(uint32_t priority)
{
    CPM->mprio1 = im_field_write_32(CPM->mprio1,
                                    MPRIO1_H0M1_PRIO_MASK,
                                    MPRIO1_H0M1_PRIO_SHIFT,
                                    priority);
}

/**
 * @brief Read H0M2[31:30] for AHB0 AXI MASTER2 (JPEG_DEC).
 * @return H0M2 priority field value.
 * @note value range is 0..3. Larger value means higher priority.
 */
static inline uint32_t ll_cpm_get_mprio1_h0m2_priority(void)
{
    return im_field_read_32(CPM->mprio1,
                            MPRIO1_H0M2_PRIO_MASK,
                            MPRIO1_H0M2_PRIO_SHIFT);
}

/**
 * @brief Write H0M2[31:30] for AHB0 AXI MASTER2 (JPEG_DEC).
 * @param priority H0M2 priority field value.
 * @note priority range is 0..3. Larger value means higher priority.
 */
static inline void ll_cpm_set_mprio1_h0m2_priority(uint32_t priority)
{
    CPM->mprio1 = im_field_write_32(CPM->mprio1,
                                    MPRIO1_H0M2_PRIO_MASK,
                                    MPRIO1_H0M2_PRIO_SHIFT,
                                    priority);
}

/* ================================================================
 * DRCG — Dynamic Register Clock Gate (0x0D0)
 * bit layout: I2C_CLKGATE_BYPASS[8]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the DRCG register.
 * @return Current DRCG register value.
 */
static inline uint32_t ll_cpm_get_drcg(void)
{
    return CPM->drcg;
}

/**
 * @brief Write the DRCG register.
 * @param value DRCG register value.
 * @note Only bit 8 is used by current hardware for I2C clock-gate bypass.
 */
static inline void ll_cpm_set_drcg(uint32_t value)
{
    CPM->drcg = value;
}

/**
 * @brief Check whether I2C_CLKGATE_BYPASS[8] is set.
 * @return true when I2C clock-gate bypass is enabled, otherwise false.
 * @note true keeps the I2C working clock always on. This bit is shared by the
 *       two HP-domain I2C controllers.
 */
static inline bool ll_cpm_is_i2c_clkgate_bypassed(void)
{
    return (CPM->drcg &
            ((uint32_t)1U << DRCG_I2C_CLKGATE_BYPASS_BIT)) != 0U;
}

/**
 * @brief Clear I2C_CLKGATE_BYPASS[8].
 * @note Clear to 0 to let the I2C controller gate clocks when RX/TX FIFO is
 *       idle.
 */
static inline void ll_cpm_enable_i2c_auto_clkgate(void)
{
    CPM->drcg &= ~((uint32_t)1U << DRCG_I2C_CLKGATE_BYPASS_BIT);
}

/**
 * @brief Set I2C_CLKGATE_BYPASS[8].
 * @note Set to 1 to keep the HP-domain I2C working clock always on.
 */
static inline void ll_cpm_bypass_i2c_clkgate(void)
{
    CPM->drcg |= ((uint32_t)1U << DRCG_I2C_CLKGATE_BYPASS_BIT);
}

/* ================================================================
 * CPCSR — Clock Status (0x0D4)
 * bit layout: V0_MUX_STABLE[31], AHBM_MUX_STABLE[30],
 *             AHB2_MUX_STABLE[29], AHB1_MUX_STABLE[28],
 *             CPU_MUX_STABLE[27], SRC_MUX_STABLE[26],
 *             V0DIV_BUSY[4], HMDIV_BUSY[3], H2DIV_BUSY[2],
 *             H1DIV_BUSY[1], CDIV_BUSY[0]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the CPCSR register.
 * @return Current CPCSR register value.
 * @note CPCSR is a status register. MUX bits are stable when 1, and DIV_BUSY
 *       bits are idle when 0.
 */
static inline uint32_t ll_cpm_get_cpcsr(void)
{
    return CPM->cpcsr;
}

/**
 * @brief Check whether CDIV_BUSY[0] is set.
 * @return true when CDIV_BUSY is set, otherwise false.
 */
static inline bool ll_cpm_is_cdiv_busy(void)
{
    return (CPM->cpcsr &
            ((uint32_t)1U << CPCSR_CDIV_BUSY_BIT)) != 0U;
}

/**
 * @brief Check whether H1DIV_BUSY[1] is set.
 * @return true when H1DIV_BUSY is set, otherwise false.
 */
static inline bool ll_cpm_is_h1div_busy(void)
{
    return (CPM->cpcsr &
            ((uint32_t)1U << CPCSR_H1DIV_BUSY_BIT)) != 0U;
}

/**
 * @brief Check whether H2DIV_BUSY[2] is set.
 * @return true when H2DIV_BUSY is set, otherwise false.
 */
static inline bool ll_cpm_is_h2div_busy(void)
{
    return (CPM->cpcsr &
            ((uint32_t)1U << CPCSR_H2DIV_BUSY_BIT)) != 0U;
}

/**
 * @brief Check whether HMDIV_BUSY[3] is set.
 * @return true when HMDIV_BUSY is set, otherwise false.
 * @note Even though CPCCR1 bit 3:0 is reserved, this status bit still reports
 *       the HM/PM clock update sequence.
 */
static inline bool ll_cpm_is_hmdiv_busy(void)
{
    return (CPM->cpcsr &
            ((uint32_t)1U << CPCSR_HMDIV_BUSY_BIT)) != 0U;
}

/**
 * @brief Check whether V0DIV_BUSY[4] is set.
 * @return true when V0DIV_BUSY is set, otherwise false.
 */
static inline bool ll_cpm_is_v0div_busy(void)
{
    return (CPM->cpcsr &
            ((uint32_t)1U << CPCSR_V0DIV_BUSY_BIT)) != 0U;
}

/**
 * @brief Check whether SRC_MUX_STABLE[26] is set.
 * @return true when SRC_MUX is stable, otherwise false.
 */
static inline bool ll_cpm_is_src_mux_stable(void)
{
    return (CPM->cpcsr &
            ((uint32_t)1U << CPCSR_SRC_MUX_STABLE_BIT)) != 0U;
}

/**
 * @brief Check whether CPU_MUX_STABLE[27] is set.
 * @return true when CPU_MUX is stable, otherwise false.
 */
static inline bool ll_cpm_is_cpu_mux_stable(void)
{
    return (CPM->cpcsr &
            ((uint32_t)1U << CPCSR_CPU_MUX_STABLE_BIT)) != 0U;
}

/**
 * @brief Check whether AHB1_MUX_STABLE[28] is set.
 * @return true when AHB1_MUX is stable, otherwise false.
 */
static inline bool ll_cpm_is_ahb1_mux_stable(void)
{
    return (CPM->cpcsr &
            ((uint32_t)1U << CPCSR_AHB1_MUX_STABLE_BIT)) != 0U;
}

/**
 * @brief Check whether AHB2_MUX_STABLE[29] is set.
 * @return true when AHB2_MUX is stable, otherwise false.
 */
static inline bool ll_cpm_is_ahb2_mux_stable(void)
{
    return (CPM->cpcsr &
            ((uint32_t)1U << CPCSR_AHB2_MUX_STABLE_BIT)) != 0U;
}

/**
 * @brief Check whether AHBM_MUX_STABLE[30] is set.
 * @return true when AHBM_MUX is stable, otherwise false.
 */
static inline bool ll_cpm_is_ahbm_mux_stable(void)
{
    return (CPM->cpcsr &
            ((uint32_t)1U << CPCSR_AHBM_MUX_STABLE_BIT)) != 0U;
}

/**
 * @brief Check whether V0_MUX_STABLE[31] is set.
 * @return true when V0_MUX is stable, otherwise false.
 */
static inline bool ll_cpm_is_v0_mux_stable(void)
{
    return (CPM->cpcsr &
            ((uint32_t)1U << CPCSR_V0_MUX_STABLE_BIT)) != 0U;
}

/* ================================================================
 * MARBCTR — Memory Arbiter Control (0x0DC)
 * bit layout: H0_ARB_REGULATOR[31:24], H1X0_ARB_REGULATOR[23:16],
 *             H1X1_ARB_REGULATOR[15:8], PSRAM_ARB_REGULATOR[7:0]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the MARBCTR register.
 * @return Current MARBCTR register value.
 */
static inline uint32_t ll_cpm_get_marbctr(void)
{
    return CPM->marbctr;
}

/**
 * @brief Write the MARBCTR register.
 * @param value MARBCTR register value.
 * @note This is a whole-register write. Prefer field helpers when changing
 *       one arbiter regulator field.
 */
static inline void ll_cpm_set_marbctr(uint32_t value)
{
    CPM->marbctr = value;
}

/**
 * @brief Read PSRAM_ARB_REGULATOR[7:0].
 * @return PSRAM arbiter regulator field value.
 * @note This field tunes arbitration when master priorities differ.
 */
static inline uint32_t ll_cpm_get_psram_arb_regulator(void)
{
    return im_field_read_32(CPM->marbctr,
                            MARBCTR_PSRAM_ARB_REGULATOR_MASK,
                            MARBCTR_PSRAM_ARB_REGULATOR_SHIFT);
}

/**
 * @brief Write PSRAM_ARB_REGULATOR[7:0].
 * @param regulator PSRAM arbiter regulator field value.
 * @note This field tunes arbitration when master priorities differ.
 */
static inline void ll_cpm_set_psram_arb_regulator(uint32_t regulator)
{
    CPM->marbctr = im_field_write_32(CPM->marbctr,
                                     MARBCTR_PSRAM_ARB_REGULATOR_MASK,
                                     MARBCTR_PSRAM_ARB_REGULATOR_SHIFT,
                                     regulator);
}

/**
 * @brief Read H1X1_ARB_REGULATOR[15:8].
 * @return H1X1 arbiter regulator field value.
 * @note This field tunes arbitration when master priorities differ.
 */
static inline uint32_t ll_cpm_get_h1x1_arb_regulator(void)
{
    return im_field_read_32(CPM->marbctr,
                            MARBCTR_H1X1_ARB_REGULATOR_MASK,
                            MARBCTR_H1X1_ARB_REGULATOR_SHIFT);
}

/**
 * @brief Write H1X1_ARB_REGULATOR[15:8].
 * @param regulator H1X1 arbiter regulator field value.
 * @note This field tunes arbitration when master priorities differ.
 */
static inline void ll_cpm_set_h1x1_arb_regulator(uint32_t regulator)
{
    CPM->marbctr = im_field_write_32(CPM->marbctr,
                                     MARBCTR_H1X1_ARB_REGULATOR_MASK,
                                     MARBCTR_H1X1_ARB_REGULATOR_SHIFT,
                                     regulator);
}

/**
 * @brief Read H1X0_ARB_REGULATOR[23:16].
 * @return H1X0 arbiter regulator field value.
 * @note This field tunes arbitration when master priorities differ.
 */
static inline uint32_t ll_cpm_get_h1x0_arb_regulator(void)
{
    return im_field_read_32(CPM->marbctr,
                            MARBCTR_H1X0_ARB_REGULATOR_MASK,
                            MARBCTR_H1X0_ARB_REGULATOR_SHIFT);
}

/**
 * @brief Write H1X0_ARB_REGULATOR[23:16].
 * @param regulator H1X0 arbiter regulator field value.
 * @note This field tunes arbitration when master priorities differ.
 */
static inline void ll_cpm_set_h1x0_arb_regulator(uint32_t regulator)
{
    CPM->marbctr = im_field_write_32(CPM->marbctr,
                                     MARBCTR_H1X0_ARB_REGULATOR_MASK,
                                     MARBCTR_H1X0_ARB_REGULATOR_SHIFT,
                                     regulator);
}

/**
 * @brief Read H0_ARB_REGULATOR[31:24].
 * @return H0 arbiter regulator field value.
 * @note This field tunes arbitration when master priorities differ.
 */
static inline uint32_t ll_cpm_get_h0_arb_regulator(void)
{
    return im_field_read_32(CPM->marbctr,
                            MARBCTR_H0_ARB_REGULATOR_MASK,
                            MARBCTR_H0_ARB_REGULATOR_SHIFT);
}

/**
 * @brief Write H0_ARB_REGULATOR[31:24].
 * @param regulator H0 arbiter regulator field value.
 * @note This field tunes arbitration when master priorities differ.
 */
static inline void ll_cpm_set_h0_arb_regulator(uint32_t regulator)
{
    CPM->marbctr = im_field_write_32(CPM->marbctr,
                                     MARBCTR_H0_ARB_REGULATOR_MASK,
                                     MARBCTR_H0_ARB_REGULATOR_SHIFT,
                                     regulator);
}

/* ================================================================
 * MACPTP_TSP0 — MAC PTP Timestamp 0 (0x0E0)
 * ---------------------------------------------------------------- */

/**
 * @brief Read the low 32 bits of the MAC PTP timestamp.
 * @return MAC_PTP_TSP[31:0].
 * @note This register is read-only.
 */
static inline uint32_t ll_cpm_get_macptp_tsp0(void)
{
    return CPM->macptp_tsp0;
}

/* ================================================================
 * MACPTP_TSP1 — MAC PTP Timestamp 1 (0x0E4)
 * ---------------------------------------------------------------- */

/**
 * @brief Read the high 32 bits of the MAC PTP timestamp.
 * @return MAC_PTP_TSP[63:32].
 * @note This register is read-only.
 */
static inline uint32_t ll_cpm_get_macptp_tsp1(void)
{
    return CPM->macptp_tsp1;
}

/* ================================================================
 * MACPHYC — MAC PHY Control (0x0E8)
 * bit layout: MAC_SPEED[31:30], SOFT_RST[3], MAC_PTP_PPS[0]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the MACPHYC register.
 * @return Current MACPHYC register value.
 */
static inline uint32_t ll_cpm_get_macphyc(void)
{
    return CPM->macphyc;
}

/**
 * @brief Write the MACPHYC register.
 * @param value MACPHYC register value.
 * @note MAC_SPEED and MAC_PTP_PPS are read-only. Prefer the SOFT_RST helpers
 *       when only MAC reset changes.
 */
static inline void ll_cpm_set_macphyc(uint32_t value)
{
    CPM->macphyc = value;
}

/**
 * @brief Read MAC_PTP_PPS[0].
 * @return true when the MAC PTP PPS status bit is set, otherwise false.
 * @note This bit is read-only.
 */
static inline bool ll_cpm_is_mac_ptp_pps_set(void)
{
    return (CPM->macphyc & ((uint32_t)1U << MACPHYC_MAC_PTP_PPS_BIT)) != 0U;
}

/**
 * @brief Read SOFT_RST[3].
 * @return true when the MAC soft reset bit is set, otherwise false.
 * @note true means MAC reset is asserted.
 */
static inline bool ll_cpm_is_mac_soft_reset_set(void)
{
    return (CPM->macphyc & ((uint32_t)1U << MACPHYC_SOFT_RST_BIT)) != 0U;
}

/**
 * @brief Set SOFT_RST[3].
 * @note Set to 1 to reset MAC.
 */
static inline void ll_cpm_set_mac_soft_reset(void)
{
    CPM->macphyc |= ((uint32_t)1U << MACPHYC_SOFT_RST_BIT);
}

/**
 * @brief Clear SOFT_RST[3].
 * @note Clear to 0 to release MAC from reset.
 */
static inline void ll_cpm_clear_mac_soft_reset(void)
{
    CPM->macphyc &= ~((uint32_t)1U << MACPHYC_SOFT_RST_BIT);
}

/**
 * @brief Read MAC_SPEED[31:30].
 * @return MAC speed field value.
 * @note value: 0 = 1000 Mbps, 1 = reserved, 2 = 10 Mbps,
 *       3 = 100 Mbps.
 * @note This field is read-only.
 */
static inline uint32_t ll_cpm_get_mac_speed(void)
{
    return im_field_read_32(CPM->macphyc,
                            MACPHYC_MAC_SPEED_MASK,
                            MACPHYC_MAC_SPEED_SHIFT);
}


#ifdef __cplusplus
}
#endif

#endif /* LL_CPM_H */
