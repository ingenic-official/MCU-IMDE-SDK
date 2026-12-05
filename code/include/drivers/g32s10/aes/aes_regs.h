/**
 * @file aes_regs.h
 * @brief G32S10 AES register layout, base address, and bit fields.
 */
#ifndef G32S10_AES_REGS_H
#define G32S10_AES_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 AES register layout.
 */
struct aes_regs {
    __IO uint32_t ascr;    /**< 0x000 AES control register. */
    __IO uint32_t assr;    /**< 0x004 AES status register, write 1 to clear pending bits. */
    __IO uint32_t asinten; /**< 0x008 AES interrupt enable/mask register. */
    __IO uint32_t assa;    /**< 0x00C AES DMA source address register. */
    __IO uint32_t asstc;   /**< 0x010 AES DMA source transfer count register. */
    __IO uint32_t asda;    /**< 0x014 AES DMA destination address register. */
    __IO uint32_t asdtc;   /**< 0x018 AES DMA destination transfer count register. */
    __IO uint32_t asbnum;  /**< 0x01C AES block number register. */
    __O  uint32_t asdi;    /**< 0x020 AES data input register. */
    __I  uint32_t asdo;    /**< 0x024 AES data output register. */
    __O  uint32_t asky;    /**< 0x028 AES key input register. */
    __O  uint32_t asiv;    /**< 0x02C AES IV input register. */
};

/** @brief AES register block type. */
typedef struct aes_regs aes_regs_t;

/** @name AES instance
 *  @{
 */
#define AES  ((aes_regs_t *)(uintptr_t)AES_IOBASE) /**< AES registers. */
/** @} */

/** @name ASCR bit fields, offset 0x000
 *  @{
 */
#define AES_ASCR_PS_SHIFT           28U
#define AES_ASCR_PS_MASK            ((uint32_t)0xFUL << AES_ASCR_PS_SHIFT)
#define AES_ASCR_EKEY_CLR_SHIFT     20U
#define AES_ASCR_EKEY_CLR_MASK      ((uint32_t)0x1UL << AES_ASCR_EKEY_CLR_SHIFT)
#define AES_ASCR_EKEY_USE_SHIFT     19U
#define AES_ASCR_EKEY_USE_MASK      ((uint32_t)0x1UL << AES_ASCR_EKEY_USE_SHIFT)
#define AES_ASCR_ID_FUSION_SHIFT    18U
#define AES_ASCR_ID_FUSION_MASK     ((uint32_t)0x1UL << AES_ASCR_ID_FUSION_SHIFT)
#define AES_ASCR_EKEY_MODE_SHIFT    16U
#define AES_ASCR_EKEY_MODE_MASK     ((uint32_t)0x3UL << AES_ASCR_EKEY_MODE_SHIFT)
#define AES_ASCR_EID_RD_SHIFT       15U
#define AES_ASCR_EID_RD_MASK        ((uint32_t)0x1UL << AES_ASCR_EID_RD_SHIFT)
#define AES_ASCR_EKEY_RD_SHIFT      14U
#define AES_ASCR_EKEY_RD_MASK       ((uint32_t)0x1UL << AES_ASCR_EKEY_RD_SHIFT)
#define AES_ASCR_DOUT_ENDIAN_SHIFT  13U
#define AES_ASCR_DOUT_ENDIAN_MASK   ((uint32_t)0x1UL << AES_ASCR_DOUT_ENDIAN_SHIFT)
#define AES_ASCR_DIN_ENDIAN_SHIFT   12U
#define AES_ASCR_DIN_ENDIAN_MASK    ((uint32_t)0x1UL << AES_ASCR_DIN_ENDIAN_SHIFT)
#define AES_ASCR_CLR_SHIFT          10U
#define AES_ASCR_CLR_MASK           ((uint32_t)0x1UL << AES_ASCR_CLR_SHIFT)
#define AES_ASCR_DMAS_SHIFT         9U
#define AES_ASCR_DMAS_MASK          ((uint32_t)0x1UL << AES_ASCR_DMAS_SHIFT)
#define AES_ASCR_DMAE_SHIFT         8U
#define AES_ASCR_DMAE_MASK          ((uint32_t)0x1UL << AES_ASCR_DMAE_SHIFT)
#define AES_ASCR_KEYL_SHIFT         6U
#define AES_ASCR_KEYL_MASK          ((uint32_t)0x3UL << AES_ASCR_KEYL_SHIFT)
#define AES_ASCR_MODE_SHIFT         5U
#define AES_ASCR_MODE_MASK          ((uint32_t)0x1UL << AES_ASCR_MODE_SHIFT)
#define AES_ASCR_DECE_SHIFT         4U
#define AES_ASCR_DECE_MASK          ((uint32_t)0x1UL << AES_ASCR_DECE_SHIFT)
#define AES_ASCR_AESS_SHIFT         3U
#define AES_ASCR_AESS_MASK          ((uint32_t)0x1UL << AES_ASCR_AESS_SHIFT)
#define AES_ASCR_KEYS_SHIFT         2U
#define AES_ASCR_KEYS_MASK          ((uint32_t)0x1UL << AES_ASCR_KEYS_SHIFT)
#define AES_ASCR_INIT_IV_SHIFT      1U
#define AES_ASCR_INIT_IV_MASK       ((uint32_t)0x1UL << AES_ASCR_INIT_IV_SHIFT)
#define AES_ASCR_EN_SHIFT           0U
#define AES_ASCR_EN_MASK            ((uint32_t)0x1UL << AES_ASCR_EN_SHIFT)
/** @} */

/** @name ASCR page size values
 *  @{
 */
typedef enum {
    AES_ASCR_PS_DONT_CARE = 0U, /**< Don't-care page size. */
    AES_ASCR_PS_1KB = 1U,       /**< 1 KB page size. */
    AES_ASCR_PS_2KB = 2U,       /**< 2 KB page size. */
    AES_ASCR_PS_4KB = 3U,       /**< 4 KB page size, hardware default value. */
    AES_ASCR_PS_8KB = 4U,       /**< 8 KB page size. */
    AES_ASCR_PS_16KB = 5U,      /**< 16 KB page size. */
} aes_ascr_page_size_t;
/** @} */

/** @name ASCR key length values
 *  @{
 */
typedef enum {
    AES_ASCR_KEYL_128 = 0U, /**< AES-128 key length, 4 key words. */
    AES_ASCR_KEYL_192 = 1U, /**< AES-192 key length, 6 key words. */
    AES_ASCR_KEYL_256 = 2U, /**< AES-256 key length, 8 key words. */
} aes_ascr_key_length_t;
/** @} */

/** @name ASCR mode values
 *  @{
 */
typedef enum {
    AES_ASCR_MODE_ECB = 0U, /**< ECB mode. */
    AES_ASCR_MODE_CBC = 1U, /**< CBC mode. */
} aes_ascr_mode_t;
/** @} */

/** @name ASCR endian values
 *  @{
 */
typedef enum {
    AES_ENDIAN_BIG = 0U,    /**< Big-endian data path value. */
    AES_ENDIAN_LITTLE = 1U, /**< Little-endian data path value. */
} aes_endian_t;
/** @} */

/** @name ASCR EFUSE key mode values
 *  @{
 */
typedef enum {
    AES_ASCR_EKEY_MODE_0 = 0U, /**< EFUSE key mode 0. */
    AES_ASCR_EKEY_MODE_1 = 1U, /**< EFUSE key mode 1. */
    AES_ASCR_EKEY_MODE_2 = 2U, /**< EFUSE key mode 2. */
    AES_ASCR_EKEY_MODE_3 = 3U, /**< EFUSE key mode 3. */
} aes_ascr_efuse_key_mode_t;
/** @} */

/** @name ASSR bit fields, offset 0x004
 *  @{
 */
#define AES_ASSR_EKEY_RSTD_SHIFT  4U
#define AES_ASSR_EKEY_RSTD_MASK   ((uint32_t)0x1UL << AES_ASSR_EKEY_RSTD_SHIFT)
#define AES_ASSR_EID_RDD_SHIFT    3U
#define AES_ASSR_EID_RDD_MASK     ((uint32_t)0x1UL << AES_ASSR_EID_RDD_SHIFT)
#define AES_ASSR_EKEY_RDD_SHIFT   2U
#define AES_ASSR_EKEY_RDD_MASK    ((uint32_t)0x1UL << AES_ASSR_EKEY_RDD_SHIFT)
#define AES_ASSR_DMAD_SHIFT       1U
#define AES_ASSR_DMAD_MASK        ((uint32_t)0x1UL << AES_ASSR_DMAD_SHIFT)
#define AES_ASSR_AESD_SHIFT       0U
#define AES_ASSR_AESD_MASK        ((uint32_t)0x1UL << AES_ASSR_AESD_SHIFT)
/** @} */

/** @name ASINTEN bit fields, offset 0x008
 *  @{
 */
#define AES_ASINTEN_EIDRD_INT_EN_SHIFT       3U
#define AES_ASINTEN_EIDRD_INT_EN_MASK        ((uint32_t)0x1UL << AES_ASINTEN_EIDRD_INT_EN_SHIFT)
#define AES_ASINTEN_EKEYRD_INT_EN_SHIFT      2U
#define AES_ASINTEN_EKEYRD_INT_EN_MASK       ((uint32_t)0x1UL << AES_ASINTEN_EKEYRD_INT_EN_SHIFT)
#define AES_ASINTEN_DMA_INT_EN_SHIFT         1U
#define AES_ASINTEN_DMA_INT_EN_MASK          ((uint32_t)0x1UL << AES_ASINTEN_DMA_INT_EN_SHIFT)
#define AES_ASINTEN_AES_INT_EN_SHIFT         0U
#define AES_ASINTEN_AES_INT_EN_MASK          ((uint32_t)0x1UL << AES_ASINTEN_AES_INT_EN_SHIFT)
/** @} */

/** @name ASSA bit fields, offset 0x00C
 *  @{
 */
#define AES_ASSA_SA_SHIFT  0U
#define AES_ASSA_SA_MASK   ((uint32_t)0xFFFFFFFFUL << AES_ASSA_SA_SHIFT)
/** @} */

/** @name ASSTC bit fields, offset 0x010
 *  @{
 */
#define AES_ASSTC_STC_SHIFT  0U
#define AES_ASSTC_STC_MASK   ((uint32_t)0xFFFFFFFFUL << AES_ASSTC_STC_SHIFT)
/** @} */

/** @name ASDA bit fields, offset 0x014
 *  @{
 */
#define AES_ASDA_DA_SHIFT  0U
#define AES_ASDA_DA_MASK   ((uint32_t)0xFFFFFFFFUL << AES_ASDA_DA_SHIFT)
/** @} */

/** @name ASDTC bit fields, offset 0x018
 *  @{
 */
#define AES_ASDTC_DTC_SHIFT  0U
#define AES_ASDTC_DTC_MASK   ((uint32_t)0xFFFFFFFFUL << AES_ASDTC_DTC_SHIFT)
/** @} */

/** @name ASBNUM bit fields, offset 0x01C
 *  @{
 */
#define AES_ASBNUM_BNUM_SHIFT  0U
#define AES_ASBNUM_BNUM_MASK   ((uint32_t)0xFFFFFFFFUL << AES_ASBNUM_BNUM_SHIFT)
/** @} */

/** @name ASDI bit fields, offset 0x020
 *  @{
 */
#define AES_ASDI_DIN_SHIFT  0U
#define AES_ASDI_DIN_MASK   ((uint32_t)0xFFFFFFFFUL << AES_ASDI_DIN_SHIFT)
/** @} */

/** @name ASDO bit fields, offset 0x024
 *  @{
 */
#define AES_ASDO_DOUT_SHIFT  0U
#define AES_ASDO_DOUT_MASK   ((uint32_t)0xFFFFFFFFUL << AES_ASDO_DOUT_SHIFT)
/** @} */

/** @name ASKY bit fields, offset 0x028
 *  @{
 */
#define AES_ASKY_ASKY_SHIFT  0U
#define AES_ASKY_ASKY_MASK   ((uint32_t)0xFFFFFFFFUL << AES_ASKY_ASKY_SHIFT)
/** @} */

/** @name ASIV bit fields, offset 0x02C
 *  @{
 */
#define AES_ASIV_ASIV_SHIFT  0U
#define AES_ASIV_ASIV_MASK   ((uint32_t)0xFFFFFFFFUL << AES_ASIV_ASIV_SHIFT)
/** @} */

/** @brief AES hardware block size in bytes. */
#define AES_BLOCK_SIZE_BYTES  16U

/** @brief AES hardware block size in 32-bit words. */
#define AES_BLOCK_SIZE_WORDS  4U

/** @brief AES-128 key size in 32-bit words. */
#define AES_KEY_128_WORDS  4U

/** @brief AES-192 key size in 32-bit words. */
#define AES_KEY_192_WORDS  6U

/** @brief AES-256 key size in 32-bit words. */
#define AES_KEY_256_WORDS  8U

/** @brief AES maximum key size in 32-bit words. */
#define AES_KEY_MAX_WORDS  AES_KEY_256_WORDS

/** @brief AES CBC IV size in 32-bit words. */
#define AES_IV_WORDS  4U

/** @brief AES default page size field value. */
#define AES_ASCR_PS_DEFAULT  AES_ASCR_PS_4KB

#ifdef __cplusplus
}
#endif

#endif /* G32S10_AES_REGS_H */
