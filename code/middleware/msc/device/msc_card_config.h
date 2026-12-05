#ifndef IM_MSC_CARD_CONFIG_INTERNAL_H
#define IM_MSC_CARD_CONFIG_INTERNAL_H

#define MSC_CARD_OCR_165_195  0x00000080U
#define MSC_CARD_OCR_32_33    0x00100000U
#define MSC_CARD_OCR_33_34    0x00200000U

/*
 * Host capabilities (the internal MSC attachment `capacity` field).
 *
 * These bit positions follow PWK's mmc-mmc.h.  `capacity` and `capacity2`
 * are separate 32-bit namespaces; a bit number in one field does not
 * conflict with the same bit number in the other field.
 */
#define MSC_CARD_CAP_4_BIT_DATA      (1UL << 0)
#define MSC_CARD_CAP_EMMC_HIGHSPEED  (1UL << 1)
#define MSC_CARD_CAP_SD_HIGHSPEED    (1UL << 2)
#define MSC_CARD_CAP_SDIO_IRQ        (1UL << 3)
#define MSC_CARD_CAP_8_BIT_DATA      (1UL << 6)
#define MSC_CARD_CAP_ERASE           (1UL << 10)
#define MSC_CARD_CAP_EMMC_DDR52      (1UL << 11)
#define MSC_CARD_CAP_UHS_SDR12       (1UL << 15)
#define MSC_CARD_CAP_UHS_SDR25       (1UL << 16)
#define MSC_CARD_CAP_UHS_SDR50       (1UL << 17)
#define MSC_CARD_CAP_UHS_SDR104      (1UL << 18)
#define MSC_CARD_CAP_UHS_DDR50       (1UL << 19)

/* Host capabilities 2 (the internal MSC attachment `capacity2` field). */
/* The G32S10 device interface exposes only HS200 at 1.8V. */
#define MSC_CARD_CAP2_HS200_1_8V_SDR (1UL << 5)
#define MSC_CARD_CAP2_HS200           MSC_CARD_CAP2_HS200_1_8V_SDR

#endif
