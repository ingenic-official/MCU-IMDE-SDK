/**
 * @file adc_voltage.h
 * @brief G32S10 12-bit ADC code to millivolt conversion helpers.
 */
#ifndef G32S10_ADC_VOLTAGE_H
#define G32S10_ADC_VOLTAGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ADC_VREF_MV_DEFAULT  (3300U)
#define ADC_12BIT_FULL_SCALE (4095U)

/**
 * @brief Convert a 12-bit ADC code to millivolts with rounding.
 *
 * @param raw 12-bit conversion code (0..4095).
 * @param vref_mv ADC reference voltage in millivolts.
 * @return Equivalent input voltage in millivolts.
 */
static inline uint32_t adc_raw_to_mv(uint32_t raw, uint32_t vref_mv)
{
    return (raw * vref_mv + (ADC_12BIT_FULL_SCALE / 2U)) /
           ADC_12BIT_FULL_SCALE;
}

#define ADC_RAW_TO_MV(raw) adc_raw_to_mv((raw), ADC_VREF_MV_DEFAULT)

#ifdef __cplusplus
}
#endif

#endif /* G32S10_ADC_VOLTAGE_H */
