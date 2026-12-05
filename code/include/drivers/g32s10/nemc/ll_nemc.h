/**
 * @file ll_nemc.h
 * @brief Inline low-level helpers for the G32S10 NEMC register block.
 * @note LL APIs do not validate parameters. The caller must pass a valid
 *       nemc_regs_t instance and values within the documented hardware ranges.
 */
#ifndef LL_NEMC_H
#define LL_NEMC_H

#include <stdbool.h>
#include <stdint.h>

#include "nemc_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a pointer refers to a supported NEMC instance.
 * @param nemcx NEMC register block pointer.
 * @return true when @p nemcx is a known NEMC instance, otherwise false.
 */
static inline bool ll_nemc_is_instance(const nemc_regs_t *nemcx)
{
    return nemcx == NEMC;
}

/**
 * @brief Read the NEMC SMC0R register.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @return SMC0R value.
 */
static inline uint32_t ll_nemc_smc0_get(const nemc_regs_t *nemcx)
{
    return nemcx->smc0r;
}

/**
 * @brief Write the NEMC SMC0R register.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @param value Raw 32-bit SMC0R value.
 */
static inline void ll_nemc_smc0_set(nemc_regs_t *nemcx, uint32_t value)
{
    nemcx->smc0r = value;
}

/**
 * @brief Read SMC0R.TCH.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @return TCH timing field encoding.
 */
static inline uint8_t ll_nemc_smc0_tch_get(const nemc_regs_t *nemcx)
{
    return (uint8_t)((nemcx->smc0r & NEMC_SMC0_TCH_MASK) >> NEMC_SMC0_TCH_SHIFT);
}

/**
 * @brief Program SMC0R.TCH.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @param value TCH timing encoding, 0x00 through 0xFF; only the target 4-bit field is written.
 */
static inline void ll_nemc_smc0_tch_set(nemc_regs_t *nemcx, uint8_t value)
{
    NEMC_WRITE_FIELD(nemcx, smc0r, NEMC_SMC0_TCH_MASK,
                     NEMC_SMC0_TCH_SHIFT, value);
}

/**
 * @brief Read SMC0R.TAW_OE.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @return TAW_OE timing field encoding.
 */
static inline uint8_t ll_nemc_smc0_taw_oe_get(const nemc_regs_t *nemcx)
{
    return (uint8_t)((nemcx->smc0r & NEMC_SMC0_TAW_OE_MASK) >> NEMC_SMC0_TAW_OE_SHIFT);
}

/**
 * @brief Program SMC0R.TAW_OE.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @param value TAW_OE timing encoding, 0x00 through 0xFF; only the target 4-bit field is written.
 */
static inline void ll_nemc_smc0_taw_oe_set(nemc_regs_t *nemcx, uint8_t value)
{
    NEMC_WRITE_FIELD(nemcx, smc0r, NEMC_SMC0_TAW_OE_MASK,
                     NEMC_SMC0_TAW_OE_SHIFT, value);
}

/**
 * @brief Read SMC0R.TBP_DS.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @return TBP_DS timing field encoding.
 */
static inline uint8_t ll_nemc_smc0_tbp_ds_get(const nemc_regs_t *nemcx)
{
    return (uint8_t)((nemcx->smc0r & NEMC_SMC0_TBP_DS_MASK) >> NEMC_SMC0_TBP_DS_SHIFT);
}

/**
 * @brief Program SMC0R.TBP_DS.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @param value TBP_DS timing encoding, 0x00 through 0xFF; only the target 4-bit field is written.
 */
static inline void ll_nemc_smc0_tbp_ds_set(nemc_regs_t *nemcx, uint8_t value)
{
    NEMC_WRITE_FIELD(nemcx, smc0r, NEMC_SMC0_TBP_DS_MASK,
                     NEMC_SMC0_TBP_DS_SHIFT, value);
}

/**
 * @brief Read SMC0R.TRAS.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @return TRAS timing field encoding.
 */
static inline uint8_t ll_nemc_smc0_tras_get(const nemc_regs_t *nemcx)
{
    return (uint8_t)((nemcx->smc0r & NEMC_SMC0_TRAS_MASK) >> NEMC_SMC0_TRAS_SHIFT);
}

/**
 * @brief Program SMC0R.TRAS.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @param value TRAS timing encoding, 0x00 through 0xFF; only the target 4-bit field is written.
 */
static inline void ll_nemc_smc0_tras_set(nemc_regs_t *nemcx, uint8_t value)
{
    NEMC_WRITE_FIELD(nemcx, smc0r, NEMC_SMC0_TRAS_MASK,
                     NEMC_SMC0_TRAS_SHIFT, value);
}

/**
 * @brief Read SMC0R.TWAS.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @return TWAS timing field encoding.
 */
static inline uint8_t ll_nemc_smc0_twas_get(const nemc_regs_t *nemcx)
{
    return (uint8_t)((nemcx->smc0r & NEMC_SMC0_TWAS_MASK) >> NEMC_SMC0_TWAS_SHIFT);
}

/**
 * @brief Program SMC0R.TWAS.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @param value TWAS timing encoding, 0x00 through 0xFF; only the target 4-bit field is written.
 */
static inline void ll_nemc_smc0_twas_set(nemc_regs_t *nemcx, uint8_t value)
{
    NEMC_WRITE_FIELD(nemcx, smc0r, NEMC_SMC0_TWAS_MASK,
                     NEMC_SMC0_TWAS_SHIFT, value);
}

/**
 * @brief Read SMC0R.BW.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @return Bus width field value.
 */
static inline uint8_t ll_nemc_smc0_bus_width_get(const nemc_regs_t *nemcx)
{
    return (uint8_t)((nemcx->smc0r & NEMC_SMC0_BW_MASK) >> NEMC_SMC0_BW_SHIFT);
}

/**
 * @brief Program SMC0R.BW.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @param value Bus width field value; use NEMC_SMC0_BW_*.
 */
static inline void ll_nemc_smc0_bus_width_set(nemc_regs_t *nemcx, uint8_t value)
{
    NEMC_WRITE_FIELD(nemcx, smc0r, NEMC_SMC0_BW_MASK,
                     NEMC_SMC0_BW_SHIFT, value);
}

/**
 * @brief Read SMC0R.SMT.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @return Static memory type field value.
 */
static inline uint8_t ll_nemc_smc0_smt_get(const nemc_regs_t *nemcx)
{
    return (uint8_t)(nemcx->smc0r & NEMC_SMC0_SMT_MASK);
}

/**
 * @brief Program SMC0R.SMT.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @param value Static memory type field value; G32S10 supports NEMC_SMC0_SMT_ADM.
 * @note Other SMT encodings are reserved. Only NEMC_SMC0_SMT_ADM is valid.
 */
static inline void ll_nemc_smc0_smt_set(nemc_regs_t *nemcx, uint8_t value)
{
    NEMC_WRITE_FIELD(nemcx, smc0r, NEMC_SMC0_SMT_MASK,
                     NEMC_SMC0_SMT_SHIFT, value);
}

/**
 * @brief Read the NEMC SACR register.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @return SACR value.
 */
static inline uint32_t ll_nemc_sacr_get(const nemc_regs_t *nemcx)
{
    return nemcx->sacr;
}

/**
 * @brief Write the NEMC SACR register.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @param value Raw 32-bit SACR value.
 */
static inline void ll_nemc_sacr_set(nemc_regs_t *nemcx, uint32_t value)
{
    nemcx->sacr = value;
}

/**
 * @brief Read SACR.BASE.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @return BASE field value.
 */
static inline uint8_t ll_nemc_sacr_base_get(const nemc_regs_t *nemcx)
{
    return (uint8_t)((nemcx->sacr & NEMC_SACR_BASE_MASK) >> NEMC_SACR_BASE_SHIFT);
}

/**
 * @brief Program SACR.BASE.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @param value BASE field value, 0 through 0xFF.
 */
static inline void ll_nemc_sacr_base_set(nemc_regs_t *nemcx, uint8_t value)
{
    NEMC_WRITE_FIELD(nemcx, sacr, NEMC_SACR_BASE_MASK,
                     NEMC_SACR_BASE_SHIFT, value);
}

/**
 * @brief Read SACR.MASK.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @return MASK field value.
 */
static inline uint8_t ll_nemc_sacr_mask_get(const nemc_regs_t *nemcx)
{
    return (uint8_t)(nemcx->sacr & NEMC_SACR_MASK_MASK);
}

/**
 * @brief Program SACR.MASK.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @param value MASK field value, 0 through 0xFF.
 */
static inline void ll_nemc_sacr_mask_set(nemc_regs_t *nemcx, uint8_t value)
{
    NEMC_WRITE_FIELD(nemcx, sacr, NEMC_SACR_MASK_MASK,
                     NEMC_SACR_MASK_SHIFT, value);
}

/**
 * @brief Read the NEMC SMC1R register.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @return SMC1R value.
 */
static inline uint32_t ll_nemc_smc1_get(const nemc_regs_t *nemcx)
{
    return nemcx->smc1r;
}

/**
 * @brief Write the NEMC SMC1R register.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @param value Raw 32-bit SMC1R value.
 */
static inline void ll_nemc_smc1_set(nemc_regs_t *nemcx, uint32_t value)
{
    nemcx->smc1r = value;
}

/**
 * @brief Enable WAIT# pin use in SMC1R.WP_EN.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 */
static inline void ll_nemc_smc1_wait_pin_enable(nemc_regs_t *nemcx)
{
    nemcx->smc1r |= NEMC_SMC1_WAIT_PIN_ENABLE;
}

/**
 * @brief Disable WAIT# pin use in SMC1R.WP_EN.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 */
static inline void ll_nemc_smc1_wait_pin_disable(nemc_regs_t *nemcx)
{
    nemcx->smc1r &= ~((uint32_t)NEMC_SMC1_WAIT_PIN_ENABLE);
}

/**
 * @brief Enable SMC1R.DOUBLE.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 */
static inline void ll_nemc_smc1_double_timing_enable(nemc_regs_t *nemcx)
{
    nemcx->smc1r |= NEMC_SMC1_DOUBLE;
}

/**
 * @brief Disable SMC1R.DOUBLE.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 */
static inline void ll_nemc_smc1_double_timing_disable(nemc_regs_t *nemcx)
{
    nemcx->smc1r &= ~((uint32_t)NEMC_SMC1_DOUBLE);
}

/**
 * @brief Read SMC1R.STRV.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @return STRV wait-cycle field encoding.
 */
static inline uint8_t ll_nemc_smc1_strv_get(const nemc_regs_t *nemcx)
{
    return (uint8_t)((nemcx->smc1r & NEMC_SMC1_STRV_MASK) >> NEMC_SMC1_STRV_SHIFT);
}

/**
 * @brief Program SMC1R.STRV.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @param value STRV wait-cycle field encoding, 0 through NEMC_SMC1_STRV_CYCLE_MAX.
 */
static inline void ll_nemc_smc1_strv_set(nemc_regs_t *nemcx, uint8_t value)
{
    NEMC_WRITE_FIELD(nemcx, smc1r, NEMC_SMC1_STRV_MASK,
                     NEMC_SMC1_STRV_SHIFT, value);
}

/**
 * @brief Read SMC1R.TRDRV.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @return TRDRV timing field encoding.
 */
static inline uint8_t ll_nemc_smc1_trdrv_get(const nemc_regs_t *nemcx)
{
    return (uint8_t)((nemcx->smc1r & NEMC_SMC1_TRDRV_MASK) >> NEMC_SMC1_TRDRV_SHIFT);
}

/**
 * @brief Program SMC1R.TRDRV.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @param value TRDRV timing encoding, 0x00 through 0xFF; only the target 4-bit field is written.
 */
static inline void ll_nemc_smc1_trdrv_set(nemc_regs_t *nemcx, uint8_t value)
{
    NEMC_WRITE_FIELD(nemcx, smc1r, NEMC_SMC1_TRDRV_MASK,
                     NEMC_SMC1_TRDRV_SHIFT, value);
}

/**
 * @brief Read SMC1R.TWRRV.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @return TWRRV timing field encoding.
 */
static inline uint8_t ll_nemc_smc1_twrrv_get(const nemc_regs_t *nemcx)
{
    return (uint8_t)((nemcx->smc1r & NEMC_SMC1_TWRRV_MASK) >> NEMC_SMC1_TWRRV_SHIFT);
}

/**
 * @brief Program SMC1R.TWRRV.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @param value TWRRV timing encoding, 0x00 through 0xFF; only the target 4-bit field is written.
 */
static inline void ll_nemc_smc1_twrrv_set(nemc_regs_t *nemcx, uint8_t value)
{
    NEMC_WRITE_FIELD(nemcx, smc1r, NEMC_SMC1_TWRRV_MASK,
                     NEMC_SMC1_TWRRV_SHIFT, value);
}

/**
 * @brief Read SMC1R.TAVDH.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @return TAVDH timing field encoding.
 */
static inline uint8_t ll_nemc_smc1_tavdh_get(const nemc_regs_t *nemcx)
{
    return (uint8_t)((nemcx->smc1r & NEMC_SMC1_TAVDH_MASK) >> NEMC_SMC1_TAVDH_SHIFT);
}

/**
 * @brief Program SMC1R.TAVDH.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @param value TAVDH timing encoding, 0x00 through 0xFF; only the target 4-bit field is written.
 */
static inline void ll_nemc_smc1_tavdh_set(nemc_regs_t *nemcx, uint8_t value)
{
    NEMC_WRITE_FIELD(nemcx, smc1r, NEMC_SMC1_TAVDH_MASK,
                     NEMC_SMC1_TAVDH_SHIFT, value);
}

/**
 * @brief Read SMC1R.TAVDP.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @return TAVDP timing field encoding.
 */
static inline uint8_t ll_nemc_smc1_tavdp_get(const nemc_regs_t *nemcx)
{
    return (uint8_t)((nemcx->smc1r & NEMC_SMC1_TAVDP_MASK) >> NEMC_SMC1_TAVDP_SHIFT);
}

/**
 * @brief Program SMC1R.TAVDP.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @param value TAVDP timing encoding, 0x00 through 0xFF; only the target 4-bit field is written.
 */
static inline void ll_nemc_smc1_tavdp_set(nemc_regs_t *nemcx, uint8_t value)
{
    NEMC_WRITE_FIELD(nemcx, smc1r, NEMC_SMC1_TAVDP_MASK,
                     NEMC_SMC1_TAVDP_SHIFT, value);
}

/**
 * @brief Read SMC1R.TAVDS.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @return TAVDS timing field encoding.
 */
static inline uint8_t ll_nemc_smc1_tavds_get(const nemc_regs_t *nemcx)
{
    return (uint8_t)(nemcx->smc1r & NEMC_SMC1_TAVDS_MASK);
}

/**
 * @brief Program SMC1R.TAVDS.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @param value TAVDS timing encoding, 0x00 through 0xFF; only the target 4-bit field is written.
 */
static inline void ll_nemc_smc1_tavds_set(nemc_regs_t *nemcx, uint8_t value)
{
    NEMC_WRITE_FIELD(nemcx, smc1r, NEMC_SMC1_TAVDS_MASK,
                     NEMC_SMC1_TAVDS_SHIFT, value);
}

/**
 * @brief Trigger NEMC software reset.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @note This function only starts the reset sequence. Poll
 *       ll_nemc_soft_reset_status_get() until it returns nonzero before
 *       reconfiguring or accessing other NEMC registers.
 */
static inline void ll_nemc_soft_reset_start(nemc_regs_t *nemcx)
{
    nemcx->swrst = NEMC_SWRST_START;
}

/**
 * @brief Read the NEMC SWRST register.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @return SWRST register value.
 */
static inline uint32_t ll_nemc_swrst_get(const nemc_regs_t *nemcx)
{
    return nemcx->swrst;
}

/**
 * @brief Read NEMC software reset status.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 * @return NEMC_SWRST_FLAG when reset is done, otherwise 0.
 */
static inline uint32_t ll_nemc_soft_reset_status_get(const nemc_regs_t *nemcx)
{
    return nemcx->swrst & NEMC_SWRST_FLAG;
}

/**
 * @brief Clear NEMC software reset done status.
 * @param nemcx Valid NEMC register block pointer; must not be NULL.
 */
static inline void ll_nemc_soft_reset_status_clear(nemc_regs_t *nemcx)
{
    nemcx->swrst = NEMC_SWRST_CLEAR;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_NEMC_H */
