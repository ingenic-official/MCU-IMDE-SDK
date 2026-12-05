#ifndef HAL_CPM_INTERNAL_H
#define HAL_CPM_INTERNAL_H

#include "hal_cpm.h"
#include "im_check.h"

typedef uint16_t hal_cpm_clk_id_t;

#define HAL_CPM_CLK_ID_INVALID  0xFFFFU

typedef enum {
    HAL_CPM_CLK_TYPE_BASE = 0,
    HAL_CPM_CLK_TYPE_PLL,
    HAL_CPM_CLK_TYPE_CGU,
    HAL_CPM_CLK_TYPE_I2S_CGU,
    HAL_CPM_CLK_TYPE_COUNT,
} hal_cpm_clk_type_t;

typedef struct {
    hal_cpm_clk_id_t id;
    hal_cpm_clk_type_t type;
    hal_cpm_clk_id_t parent_id;
    uint32_t rate_hz;
    uint16_t enable_count;
} hal_cpm_clk_t;

const hal_cpm_clk_t *hal_cpm_clk_data_get(hal_cpm_id_t id);
hal_cpm_id_t hal_cpm_clk_physical_id(hal_cpm_id_t id);
error_code_t hal_cpm_clk_refresh_cache(void);

error_code_t hal_cpm_gate_open(hal_cpm_id_t id);
error_code_t hal_cpm_gate_close(hal_cpm_id_t id);
error_code_t hal_cpm_gate_is_open(hal_cpm_id_t id, bool *is_open_out);

error_code_t hal_cpm_pll_enable(hal_cpm_id_t id);
error_code_t hal_cpm_pll_disable(hal_cpm_id_t id);
error_code_t hal_cpm_pll_get_rate_hz(hal_cpm_id_t id,
                                     uint32_t *rate_hz_out);
error_code_t hal_cpm_pll_set_rate_hz(hal_cpm_id_t id, uint32_t rate_hz);
error_code_t hal_cpm_pll_is_enabled(hal_cpm_id_t id, bool *is_enabled_out);
error_code_t hal_cpm_pll_get_parent(hal_cpm_id_t id,
                                    hal_cpm_id_t *parent_id_out);
error_code_t hal_cpm_pll_set_parent(hal_cpm_id_t id, hal_cpm_id_t parent_id);

error_code_t hal_cpm_i2s_cgu_enable(hal_cpm_id_t id);
error_code_t hal_cpm_i2s_cgu_disable(hal_cpm_id_t id);
error_code_t hal_cpm_i2s_cgu_is_enabled(hal_cpm_id_t id,
                                        bool *is_enabled_out);
error_code_t hal_cpm_i2s_cgu_get_rate_hz(hal_cpm_id_t id,
                                         uint32_t *rate_hz_out);
error_code_t hal_cpm_i2s_cgu_set_rate_hz(hal_cpm_id_t id, uint32_t rate_hz);
error_code_t hal_cpm_i2s_cgu_get_parent(hal_cpm_id_t id,
                                        hal_cpm_id_t *parent_id_out);
error_code_t hal_cpm_i2s_cgu_set_parent(hal_cpm_id_t id,
                                        hal_cpm_id_t parent_id);
error_code_t hal_cpm_i2s_cgu_get_divider(hal_cpm_id_t id,
                                         uint32_t *div_num_out,
                                         uint32_t *div_den_out);
error_code_t hal_cpm_i2s_cgu_is_busy(hal_cpm_id_t id, bool *busy_out);

error_code_t hal_cpm_cgu_enable(hal_cpm_id_t id);
error_code_t hal_cpm_cgu_disable(hal_cpm_id_t id);
error_code_t hal_cpm_cgu_is_enabled(hal_cpm_id_t id, bool *is_enabled_out);
error_code_t hal_cpm_cgu_get_rate_hz(hal_cpm_id_t id, uint32_t *rate_hz_out);
error_code_t hal_cpm_cgu_set_rate_hz(hal_cpm_id_t id, uint32_t rate_hz);
error_code_t hal_cpm_cgu_get_parent(hal_cpm_id_t id, hal_cpm_id_t *parent_id_out);
error_code_t hal_cpm_cgu_set_parent(hal_cpm_id_t id, hal_cpm_id_t parent_id);
error_code_t hal_cpm_cgu_get_divider(hal_cpm_id_t id, uint32_t *divider_out);
error_code_t hal_cpm_cgu_is_busy(hal_cpm_id_t id, bool *busy_out);

error_code_t hal_cpm_apply_cdr_update(volatile uint32_t *cdr);
error_code_t hal_cpm_clk_get_divider(hal_cpm_id_t id,
                                     uint32_t *div_num_out,
                                     uint32_t *div_den_out);
error_code_t hal_cpm_clk_is_busy(hal_cpm_id_t id, bool *busy_out);
uint32_t hal_cpm_calc_not_greater_divider(uint32_t parent_rate_hz,
                                          uint32_t rate_hz,
                                          uint32_t max_divider,
                                          uint32_t coefficient);

error_code_t hal_cpm_base_clock_enable(hal_cpm_id_t id);
error_code_t hal_cpm_base_clock_disable(hal_cpm_id_t id);
error_code_t hal_cpm_base_clock_is_enabled(hal_cpm_id_t id,
                                           bool *is_enabled_out);
error_code_t hal_cpm_base_clock_get_rate_hz(hal_cpm_id_t id,
                                            uint32_t *rate_hz_out);
error_code_t hal_cpm_base_clock_set_rate_hz(hal_cpm_id_t id,
                                            uint32_t rate_hz);
error_code_t hal_cpm_base_clock_get_parent(hal_cpm_id_t id,
                                           hal_cpm_id_t *parent_id_out);
error_code_t hal_cpm_base_clock_set_parent(hal_cpm_id_t id,
                                           hal_cpm_id_t parent_id);

#endif /* HAL_CPM_INTERNAL_H */
