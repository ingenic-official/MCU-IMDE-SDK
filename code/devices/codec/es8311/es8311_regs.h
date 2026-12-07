/**
 * @file es8311_regs.h
 * @brief ES8311 register addresses and field encodings used by the driver.
 */
#ifndef ES8311_REGS_H
#define ES8311_REGS_H

#include "im_types.h"

#define ES8311_REG_RESET                (0x00U)
#define ES8311_REG_CLK_MANAGER_01       (0x01U)
#define ES8311_REG_CLK_MANAGER_02       (0x02U)
#define ES8311_REG_CLK_MANAGER_03       (0x03U)
#define ES8311_REG_CLK_MANAGER_04       (0x04U)
#define ES8311_REG_CLK_MANAGER_05       (0x05U)
#define ES8311_REG_SDP_INPUT            (0x09U)
#define ES8311_REG_SDP_OUTPUT           (0x0AU)
#define ES8311_REG_SYSTEM_0B            (0x0BU)
#define ES8311_REG_SYSTEM_0C            (0x0CU)
#define ES8311_REG_SYSTEM_0D            (0x0DU)
#define ES8311_REG_SYSTEM_0E            (0x0EU)
#define ES8311_REG_SYSTEM_0F            (0x0FU)
#define ES8311_REG_SYSTEM_10            (0x10U)
#define ES8311_REG_SYSTEM_11            (0x11U)
#define ES8311_REG_SYSTEM_12            (0x12U)
#define ES8311_REG_SYSTEM_13            (0x13U)
#define ES8311_REG_SYSTEM_14            (0x14U)
#define ES8311_REG_ADC_15               (0x15U)
#define ES8311_REG_ADC_16               (0x16U)
#define ES8311_REG_ADC_GAIN             (0x17U)
#define ES8311_REG_ADC_1B               (0x1BU)
#define ES8311_REG_ADC_1C               (0x1CU)
#define ES8311_REG_DAC_31               (0x31U)
#define ES8311_REG_DAC_GAIN             (0x32U)
#define ES8311_REG_DAC_37               (0x37U)
#define ES8311_REG_GPIO_44              (0x44U)
#define ES8311_REG_GP_45                (0x45U)

#define ES8311_ADC_DOUBLE_SPEED_MASK    (0x40U)

#define ES8311_SDP_FORMAT_MASK          (0x03U)
#define ES8311_SDP_FORMAT_I2S           (0x00U)
#define ES8311_SDP_FORMAT_LEFT_JUSTIFIED (0x01U)
#define ES8311_SDP_FORMAT_PCM           (0x03U)
#define ES8311_SDP_WORD_LENGTH_MASK     (0x1CU)
#define ES8311_SDP_WORD_LENGTH_24       (0x00U)
#define ES8311_SDP_WORD_LENGTH_20       (0x04U)
#define ES8311_SDP_WORD_LENGTH_16       (0x0CU)
#define ES8311_SDP_WORD_LENGTH_32       (0x10U)
#define ES8311_SDP_LRP_MASK             (0x20U)
#define ES8311_SDP_CONFIG_MASK          (ES8311_SDP_FORMAT_MASK | \
                                         ES8311_SDP_WORD_LENGTH_MASK | \
                                         ES8311_SDP_LRP_MASK)

#define ES8311_DAC_MUTE_MASK            (0x60U)

#endif /* ES8311_REGS_H */
