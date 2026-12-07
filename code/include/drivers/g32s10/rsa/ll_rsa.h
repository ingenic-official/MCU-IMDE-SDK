/**
 * @file ll_rsa.h
 * @brief Inline low-level helpers for the G32S10 RSA register block.
 * @note LL helpers access the RSA register block supplied by rsax and do not
 *       validate pointers, field ranges, FIFO word counts, or word order.
 * @note RSAC and RSAEN read-modify-write helpers do not provide concurrency
 *       protection. Callers must serialize RSA register access.
 * @note ISR context: ll_rsa_get_status() and ll_rsa_clear_status() may be used
 *       by the RSA IRQ handler. Other helpers are intended for serialized HAL
 *       task context while no active IRQ path can access the same registers.
 */
#ifndef LL_RSA_H
#define LL_RSA_H

#include "im_mmio.h"
#include "rsa_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @name RSA instance helpers
 *  @{ */
/**
 * @brief Check whether rsax is a supported RSA register block.
 * @param rsax RSA register block pointer.
 * @return true when rsax is a supported RSA instance, otherwise false.
 */
static inline bool ll_rsa_is_supported_instance(const rsa_regs_t *rsax)
{
    return rsax == RSA;
}
/** @} */

/** @name RSAC(0x0000) control helpers
 *  @{ */
/**
 * @brief Clear RSAC to a known idle control value.
 * @param rsax RSA register block pointer.
 * @note This helper writes the whole RSAC register as 0. Call it only when no
 *       RSA operation is active and before programming a new modulus length.
 */
static inline void ll_rsa_clear_control(rsa_regs_t *rsax)
{
    rsax->rsac = 0U;
}

/**
 * @brief Program the RSA modulus length in 32-bit words.
 * @param rsax RSA register block pointer.
 * @param word_count RSAC.N_LEN field value, valid range is 3 to 128.
 * @note LL does not validate word_count. Callers must pass n_bits / 32, where
 *       n_bits is 96 to 4096 and 32-bit aligned, before starting the operation.
 */
static inline void ll_rsa_set_modulus_word_count(rsa_regs_t *rsax, uint32_t word_count)
{
    im_mmio_field_write_32((uintptr_t)&rsax->rsac,
                           RSA_RSAC_N_LEN_MASK,
                           RSA_RSAC_N_LEN_SHIFT,
                           word_count);
}

/**
 * @brief Start RSA modular exponentiation by setting RSAC.EN.
 * @param rsax RSA register block pointer.
 * @note Callers must finish parameter FIFO writes and wait for N_CFG_DONE
 *       before starting the operation.
 */
static inline void ll_rsa_start_operation(rsa_regs_t *rsax)
{
    im_mmio_set_bits_32((uintptr_t)&rsax->rsac, RSA_RSAC_EN_MASK);
}

/**
 * @brief Check whether RSAC.EN is set.
 * @param rsax RSA register block pointer.
 * @return true when RSAC.EN is set, otherwise false.
 */
static inline bool ll_rsa_is_operation_enabled(const rsa_regs_t *rsax)
{
    return (rsax->rsac & RSA_RSAC_EN_MASK) != 0U;
}
/** @} */

/** @name RSAE(0x0004), RSAN(0x0008), and RSAM(0x000C) input FIFO helpers
 *  @{ */
/**
 * @brief Write one 32-bit exponent/key word to RSAE.
 * @param rsax RSA register block pointer.
 * @param word Exponent/key word.
 * @note RSAE is a word write-only FIFO. Callers must provide words in the
 *       hardware-required padded order.
 */
static inline void ll_rsa_write_exponent_word(rsa_regs_t *rsax, uint32_t word)
{
    rsax->rsae = word;
}

/**
 * @brief Write one 32-bit modulus word to RSAN.
 * @param rsax RSA register block pointer.
 * @param word Modulus word.
 * @note RSAN is a word write-only FIFO. Callers must write exactly the modulus
 *       word count given to ll_rsa_set_modulus_word_count(), in the order
 *       required by the hardware.
 */
static inline void ll_rsa_write_modulus_word(rsa_regs_t *rsax, uint32_t word)
{
    rsax->rsan = word;
}

/**
 * @brief Write one 32-bit message/G word to RSAM.
 * @param rsax RSA register block pointer.
 * @param word Message/G word.
 * @note RSAM is a word write-only FIFO. Callers must provide words in the
 *       hardware-required padded order.
 */
static inline void ll_rsa_write_message_word(rsa_regs_t *rsax, uint32_t word)
{
    rsax->rsam = word;
}
/** @} */

/** @name RSAP(0x0010) output FIFO helper
 *  @{ */
/**
 * @brief Read one 32-bit RSA result word from RSAP.
 * @param rsax RSA register block pointer.
 * @note Call this function only after INT_DONE is observed. Complete results
 *       require reading the configured modulus word count.
 * @return One RSA result word.
 */
static inline uint32_t ll_rsa_read_result_word(const rsa_regs_t *rsax)
{
    return rsax->rsap;
}
/** @} */

/** @name RSACLR(0x0014) status clear helper
 *  @note RSACLR is a write-one-to-clear register. RSAINFO is the architected
 *        status source for software flow control, so RSACLR is not exposed as
 *        a readable status helper.
 *  @{ */
/**
 * @brief Clear RSA status flags through RSACLR.
 * @param rsax RSA register block pointer.
 * @param clear_mask RSA_RSACLR_*_MASK bits to write.
 * @note RSACLR is write-one-to-clear. This helper writes a clear value
 *       directly and does not read RSACLR first.
 */
static inline void ll_rsa_clear_status(rsa_regs_t *rsax, uint32_t clear_mask)
{
    rsax->rsaclr = clear_mask & RSA_RSACLR_ALL_STATUS_MASK;
}
/** @} */

/** @name RSAINFO(0x0018) status helper
 *  @{ */
/**
 * @brief Read valid RSA status flags.
 * @param rsax RSA register block pointer.
 * @return RSAINFO status value masked by RSA_RSAINFO_STATUS_MASK.
 */
static inline uint32_t ll_rsa_get_status(const rsa_regs_t *rsax)
{
    return rsax->rsainfo & RSA_RSAINFO_STATUS_MASK;
}
/** @} */

/** @name RSAEN(0x001C) interrupt enable helpers
 *  @{ */
/**
 * @brief Enable selected RSA interrupts.
 * @param rsax RSA register block pointer.
 * @param interrupt_mask RSA_RSAEN_*_MASK bits to enable.
 */
static inline void ll_rsa_enable_interrupts(rsa_regs_t *rsax, uint32_t interrupt_mask)
{
    im_mmio_set_bits_32((uintptr_t)&rsax->rsaen, interrupt_mask & RSA_RSAEN_ALL_MASK);
}

/**
 * @brief Disable selected RSA interrupts.
 * @param rsax RSA register block pointer.
 * @param interrupt_mask RSA_RSAEN_*_MASK bits to disable.
 */
static inline void ll_rsa_disable_interrupts(rsa_regs_t *rsax, uint32_t interrupt_mask)
{
    im_mmio_clear_bits_32((uintptr_t)&rsax->rsaen, interrupt_mask & RSA_RSAEN_ALL_MASK);
}

/**
 * @brief Read enabled RSA interrupt bits.
 * @param rsax RSA register block pointer.
 * @return RSAEN value masked by RSA_RSAEN_ALL_MASK.
 */
static inline uint32_t ll_rsa_get_enabled_interrupts(const rsa_regs_t *rsax)
{
    return rsax->rsaen & RSA_RSAEN_ALL_MASK;
}
/** @} */

/** @name RSADBG0(0x0020) debug helper
 *  @note RSADBG0.STATE is exposed as a field-level helper because it provides
 *        architected diagnostic status for timeout and error reporting. Other
 *        RSADBG0 fields expose hardware trace counters or internal RAM
 *        addresses; they are not wrapped as individual LL helpers because they
 *        do not define architected status or control conditions.
 *  @{ */
/**
 * @brief Read RSADBG0.STATE.
 * @param rsax RSA register block pointer.
 * @return Raw RSADBG0.STATE field value.
 * @note This helper is intended for timeout diagnostics. Normal completion is
 *       still determined from RSAINFO.N_CFG_DONE and RSAINFO.INT_DONE.
 * @note Undefined STATE values are hardware-reserved or abnormal read values.
 *       Callers must not treat them as valid RSA state machine states.
 */
static inline uint32_t ll_rsa_get_debug_state(const rsa_regs_t *rsax)
{
    return im_mmio_field_read_32((uintptr_t)&rsax->rsadbg0,
                                 RSA_RSADBG0_STATE_MASK,
                                 RSA_RSADBG0_STATE_SHIFT);
}
/** @} */

/** @name RSADBG1(0x0024) debug helper
 *  @note RSADBG1.P_LENGTH is exposed as a field-level helper because it
 *        provides architected diagnostic progress information. Other RSADBG1
 *        fields expose hardware-internal trace or control-path signals; they
 *        are not wrapped as individual LL helpers because they do not define
 *        architected status or control conditions.
 *  @{ */
/**
 * @brief Read RSADBG1.P_LENGTH.
 * @param rsax RSA register block pointer.
 * @return Raw RSADBG1.P_LENGTH field value.
 */
static inline uint32_t ll_rsa_get_p_length(const rsa_regs_t *rsax)
{
    return im_mmio_field_read_32((uintptr_t)&rsax->rsadbg1,
                                 RSA_RSADBG1_P_LENGTH_MASK,
                                 RSA_RSADBG1_P_LENGTH_SHIFT);
}
/** @} */

/** @name RSARSTN(0x0028) software reset helpers
 *  @{ */
/**
 * @brief Trigger RSA software reset by writing 0 to RSARSTN.RSTN.
 * @param rsax RSA register block pointer.
 * @note The register manual requires callers to poll RSARSTN.RSTN until it
 *       reads back as 1 before reconfiguring RSA.
 */
static inline void ll_rsa_trigger_software_reset(rsa_regs_t *rsax)
{
    rsax->rsarstn = 0U;
}

/**
 * @brief Check whether RSA software reset has completed.
 * @param rsax RSA register block pointer.
 * @return true when RSARSTN.RSTN reads back as 1, otherwise false.
 */
static inline bool ll_rsa_is_reset_done(const rsa_regs_t *rsax)
{
    return (rsax->rsarstn & RSA_RSARSTN_RSTN_MASK) != 0U;
}
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* LL_RSA_H */
