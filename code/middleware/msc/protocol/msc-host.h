/*
 * Copyright (c) 2021, Ingenic Semiconductor
 *
 */

#ifndef __MSC_HOST_H__
#define __MSC_HOST_H__

#include <stdint.h>
#include <msc-core.h>

static inline bool msc_card_hs(struct msc_host *msc)
{
    return (msc->timing == MSC_TIMING_SD_HS ||
            msc->timing == MSC_TIMING_EMMC_HS);
}

static inline bool msc_card_uhs(struct msc_host *msc)
{
    return (msc->timing >= MSC_TIMING_UHS_SDR12 &&
            msc->timing <= MSC_TIMING_UHS_DDR50);
}

static inline bool msc_card_hs200(struct msc_host *msc)
{
    return (msc->timing == MSC_TIMING_EMMC_HS200);
}

static inline bool msc_card_ddr52(struct msc_host *msc)
{
    return (msc->timing == MSC_TIMING_EMMC_DDR52);
}

static inline bool msc_card_hs400(struct msc_host *msc)
{
    return (msc->timing == MSC_TIMING_EMMC_HS400);
}

static inline bool msc_host_uhs(struct msc_host *msc)
{
    return msc->capacity &
        (MSC_CAP_UHS_SDR12 | MSC_CAP_UHS_SDR25 |
        MSC_CAP_UHS_SDR50 | MSC_CAP_UHS_SDR104 |
        MSC_CAP_UHS_DDR50) &&
        msc->capacity & MSC_CAP_4_BIT_DATA;
}


#endif /* __MSC_HOST_H__ */
