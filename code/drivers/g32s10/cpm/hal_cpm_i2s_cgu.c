#include "hal_cpm_internal.h"
#include "ll_aon.h"
#include "ll_cpm.h"
#include "base.h"

typedef enum {
    HAL_CPM_I2S_CGU_PATH_CPM = 0,
    HAL_CPM_I2S_CGU_PATH_AON,
} hal_cpm_i2s_cgu_path_t;

typedef struct {
    bool divider_saved;
    uint32_t saved_m;
    uint32_t saved_n;
    /** Source the saved divider was computed for. */
    hal_cpm_id_t saved_parent_id;
} hal_cpm_i2s_cgu_state_t;

static hal_cpm_i2s_cgu_state_t s_hal_cpm_i2s_cgu_states[2];

static hal_cpm_i2s_cgu_state_t *hal_cpm_i2s_cgu_get_state(hal_cpm_id_t id)
{
    switch (id) {
    case HAL_CPM_ID_CLK_CGU_I2S_TX:
        return &s_hal_cpm_i2s_cgu_states[0];
    case HAL_CPM_ID_CLK_CGU_I2S_RX:
        return &s_hal_cpm_i2s_cgu_states[1];
    default:
        return NULL;
    }
}

error_code_t hal_cpm_i2s_cgu_get_parent(hal_cpm_id_t id, hal_cpm_id_t *parent_id_out)
{
    uint32_t aon_source;
    uint32_t cpm_source;

    IM_HAL_PARAM_CHECK(parent_id_out != NULL);

    switch (id) {
    case HAL_CPM_ID_CLK_CGU_I2S_TX:
    case HAL_CPM_ID_CLK_CGU_I2S_RX:
        aon_source = ll_aon_i2stcdr_get_source();
        break;
    default:
        return IM_ERR_UNSUPPORTED;
    }

    switch (aon_source) {
    case AON_I2S_SOURCE_AON:
        *parent_id_out = HAL_CPM_ID_CLK_ROSC2;
        return IM_OK;
    case AON_I2S_SOURCE_CPM:
        break;
    default:
        return IM_ERR_UNSUPPORTED;
    }

    cpm_source = ll_cpm_i2stcdr_get_source();

    switch (cpm_source) {
    case CPM_I2S_CLOCK_SOURCE_SCLK_A:
        *parent_id_out = HAL_CPM_ID_CLK_SCLK_A;
        return IM_OK;
    case CPM_I2S_CLOCK_SOURCE_MPLL:
        *parent_id_out = HAL_CPM_ID_CLK_MPLL;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t hal_cpm_i2s_cgu_get_path(hal_cpm_id_t id,
                                             hal_cpm_i2s_cgu_path_t *path_out)
{
    hal_cpm_id_t parent_id;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(path_out != NULL);

    ret = hal_cpm_i2s_cgu_get_parent(id, &parent_id);
    if (ret != IM_OK) {
        return ret;
    }

    *path_out = (parent_id == HAL_CPM_ID_CLK_ROSC2) ?
                HAL_CPM_I2S_CGU_PATH_AON :
                HAL_CPM_I2S_CGU_PATH_CPM;
    return IM_OK;
}

static error_code_t hal_cpm_i2s_cgu_get_path_divider(hal_cpm_id_t id,
                                                     hal_cpm_i2s_cgu_path_t path,
                                                     uint32_t *m_out,
                                                     uint32_t *n_out)
{
    IM_HAL_PARAM_CHECK(m_out != NULL);
    IM_HAL_PARAM_CHECK(n_out != NULL);

    switch (id) {
    case HAL_CPM_ID_CLK_CGU_I2S_TX:
        if (path == HAL_CPM_I2S_CGU_PATH_AON) {
            *m_out = ll_aon_i2stcdr_get_m();
            *n_out = ll_aon_i2stcdr_get_n();
        } else {
            *m_out = ll_cpm_i2stcdr_get_m();
            *n_out = ll_cpm_i2stcdr_get_n();
        }

        return IM_OK;
    case HAL_CPM_ID_CLK_CGU_I2S_RX:
        if (path == HAL_CPM_I2S_CGU_PATH_AON) {
            *m_out = ll_aon_i2srcdr_get_m();
            *n_out = ll_aon_i2srcdr_get_n();
        } else {
            *m_out = ll_cpm_i2srcdr_get_m();
            *n_out = ll_cpm_i2srcdr_get_n();
        }

        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static void hal_cpm_i2s_cgu_set_divider(hal_cpm_id_t id,
                                        hal_cpm_i2s_cgu_path_t path,
                                        uint32_t m,
                                        uint32_t n)
{
    switch (id) {
    case HAL_CPM_ID_CLK_CGU_I2S_TX:
        if (path == HAL_CPM_I2S_CGU_PATH_AON) {
            ll_aon_i2stcdr_set_m(m);
            ll_aon_i2stcdr_set_n(n);
        } else {
            ll_cpm_i2stcdr_set_m(m);
            ll_cpm_i2stcdr_set_n(n);
        }

        break;
    case HAL_CPM_ID_CLK_CGU_I2S_RX:
        if (path == HAL_CPM_I2S_CGU_PATH_AON) {
            ll_aon_i2srcdr_set_m(m);
            ll_aon_i2srcdr_set_n(n);
        } else {
            ll_cpm_i2srcdr_set_m(m);
            ll_cpm_i2srcdr_set_n(n);
        }

        break;
    default:
        break;
    }
}

static void hal_cpm_i2s_cgu_save_divider(hal_cpm_id_t id,
                                         uint32_t m,
                                         uint32_t n)
{
    hal_cpm_i2s_cgu_state_t *state = hal_cpm_i2s_cgu_get_state(id);
    hal_cpm_id_t parent_id = HAL_CPM_ID_INVALID;

    if (state == NULL) {
        return;
    }

    /* Remember which source the divider belongs to: the shared mux can be
     * re-sourced later while this path is still idle. */
    (void)hal_cpm_i2s_cgu_get_parent(id, &parent_id);

    state->divider_saved = true;
    state->saved_m = m;
    state->saved_n = n;
    state->saved_parent_id = parent_id;
}

static void hal_cpm_i2s_cgu_clear_saved_divider(hal_cpm_id_t id)
{
    hal_cpm_i2s_cgu_state_t *state = hal_cpm_i2s_cgu_get_state(id);

    if (state == NULL) {
        return;
    }

    state->divider_saved = false;
    state->saved_m = 0U;
    state->saved_n = 0U;
    state->saved_parent_id = HAL_CPM_ID_INVALID;
}

static bool hal_cpm_i2s_cgu_get_saved_divider(hal_cpm_id_t id,
                                              uint32_t *m_out,
                                              uint32_t *n_out)
{
    hal_cpm_i2s_cgu_state_t *state = hal_cpm_i2s_cgu_get_state(id);

    if ((state == NULL) || !state->divider_saved) {
        return false;
    }

    *m_out = state->saved_m;
    *n_out = state->saved_n;
    return true;
}

static bool hal_cpm_i2s_cgu_get_saved_parent(hal_cpm_id_t id,
                                             hal_cpm_id_t *parent_out)
{
    hal_cpm_i2s_cgu_state_t *state = hal_cpm_i2s_cgu_get_state(id);

    if ((state == NULL) || !state->divider_saved) {
        return false;
    }

    *parent_out = state->saved_parent_id;
    return true;
}

static bool hal_cpm_i2s_cgu_is_path_enabled(hal_cpm_id_t id, hal_cpm_i2s_cgu_path_t path)
{
    switch (id) {
    case HAL_CPM_ID_CLK_CGU_I2S_TX:
        return (path == HAL_CPM_I2S_CGU_PATH_AON) ?
               ll_aon_i2stcdr_is_enabled() :
               ll_cpm_i2stcdr_is_enabled();
    case HAL_CPM_ID_CLK_CGU_I2S_RX:
        return (path == HAL_CPM_I2S_CGU_PATH_AON) ?
               ll_aon_i2srcdr_is_enabled() :
               ll_cpm_i2srcdr_is_enabled();
    default:
        return false;
    }
}

static void hal_cpm_i2s_cgu_enable_path(hal_cpm_id_t id,
                                        hal_cpm_i2s_cgu_path_t path,
                                        bool enabled)
{
    switch (id) {
    case HAL_CPM_ID_CLK_CGU_I2S_TX:
        if (path == HAL_CPM_I2S_CGU_PATH_AON) {
            if (enabled) {
                ll_aon_i2stcdr_enable();
            } else {
                ll_aon_i2stcdr_disable();
            }
        } else {
            if (enabled) {
                ll_cpm_i2stcdr_enable();
            } else {
                ll_cpm_i2stcdr_disable();
            }
        }

        break;
    case HAL_CPM_ID_CLK_CGU_I2S_RX:
        if (path == HAL_CPM_I2S_CGU_PATH_AON) {
            if (enabled) {
                ll_aon_i2srcdr_enable();
            } else {
                ll_aon_i2srcdr_disable();
            }
        } else {
            if (enabled) {
                ll_cpm_i2srcdr_enable();
            } else {
                ll_cpm_i2srcdr_disable();
            }
        }

        break;
    default:
        break;
    }
}

static error_code_t hal_cpm_i2s_cgu_set_source(hal_cpm_id_t id,
                                               hal_cpm_id_t parent_id)
{
    if ((id != HAL_CPM_ID_CLK_CGU_I2S_TX) &&
        (id != HAL_CPM_ID_CLK_CGU_I2S_RX)) {
        return IM_ERR_UNSUPPORTED;
    }

    /*
     * The I2S clock source is a single shared mux, selected through
     * I2STCDR[31:30] (CPM path) and AON_I2STCDR[31:30] (AON path). The RX
     * registers have no source field, so both directions write the same
     * registers here.
     */
    switch (parent_id) {
    case HAL_CPM_ID_CLK_SCLK_A:
        ll_aon_i2stcdr_set_source(AON_I2S_SOURCE_CPM);
        ll_cpm_i2stcdr_set_source(CPM_I2S_CLOCK_SOURCE_SCLK_A);
        return IM_OK;
    case HAL_CPM_ID_CLK_MPLL:
        ll_aon_i2stcdr_set_source(AON_I2S_SOURCE_CPM);
        ll_cpm_i2stcdr_set_source(CPM_I2S_CLOCK_SOURCE_MPLL);
        return IM_OK;
    case HAL_CPM_ID_CLK_ROSC2:
        ll_aon_i2stcdr_set_source(AON_I2S_SOURCE_AON);
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t hal_cpm_i2s_cgu_calc_divider(uint32_t parent_rate_hz,
                                                 uint32_t rate_hz,
                                                 uint32_t *m_out,
                                                 uint32_t *n_out)
{
    uint64_t actual_rate_hz;
    uint64_t best_delta = UINT64_MAX;
    uint64_t delta;
    uint32_t best_m = 0U;
    uint32_t best_n = 0U;
    uint32_t m;
    uint32_t n;

    IM_HAL_PARAM_CHECK(parent_rate_hz != 0U);
    IM_HAL_PARAM_CHECK(rate_hz != 0U);
    IM_HAL_PARAM_CHECK(m_out != NULL);
    IM_HAL_PARAM_CHECK(n_out != NULL);

    for (m = 1U; m <= 0x1FFU; m++) {
        n = (uint32_t)((((uint64_t)parent_rate_hz * (uint64_t)m) +
                       ((uint64_t)rate_hz / 2U)) /
                       (uint64_t)rate_hz);
        if ((n == 0U) || (n > 0xFFFFFU)) {
            continue;
        }

        actual_rate_hz = ((uint64_t)parent_rate_hz * (uint64_t)m) /
                         (uint64_t)n;
        if (actual_rate_hz > (uint64_t)rate_hz) {
            delta = actual_rate_hz - (uint64_t)rate_hz;
        } else {
            delta = (uint64_t)rate_hz - actual_rate_hz;
        }

        if (delta < best_delta) {
            best_delta = delta;
            best_m = m;
            best_n = n;
        }
    }

    if ((best_m == 0U) || (best_n == 0U)) {
        return IM_ERR_UNSUPPORTED;
    }

    *m_out = best_m;
    *n_out = best_n;
    return IM_OK;
}

error_code_t hal_cpm_i2s_cgu_get_rate_hz(hal_cpm_id_t id,
                                         uint32_t *rate_hz_out)
{
    hal_cpm_i2s_cgu_path_t path;
    hal_cpm_id_t parent_id;
    uint32_t parent_rate_hz;
    uint32_t m;
    uint32_t n;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(rate_hz_out != NULL);

    ret = hal_cpm_i2s_cgu_get_parent(id, &parent_id);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_i2s_cgu_get_path(id, &path);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_get_rate_hz(parent_id, &parent_rate_hz);
    if (ret != IM_OK) {
        return ret;
    }

    if (hal_cpm_i2s_cgu_is_path_enabled(id, path) ||
        !hal_cpm_i2s_cgu_get_saved_divider(id, &m, &n)) {
        ret = hal_cpm_i2s_cgu_get_path_divider(id, path, &m, &n);
        if (ret != IM_OK) {
            return ret;
        }
    }

    if (n == 0U) {
        *rate_hz_out = 0U;
        return IM_OK;
    }

    *rate_hz_out = (uint32_t)(((uint64_t)parent_rate_hz * (uint64_t)m) /
                              (uint64_t)n);
    return IM_OK;
}

error_code_t hal_cpm_i2s_cgu_get_divider(hal_cpm_id_t id,
                                         uint32_t *div_num_out,
                                         uint32_t *div_den_out)
{
    hal_cpm_i2s_cgu_path_t path;
    error_code_t ret;

    IM_HAL_PARAM_CHECK((div_num_out != NULL) && (div_den_out != NULL));
    ret = hal_cpm_i2s_cgu_get_path(id, &path);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_cpm_i2s_cgu_get_path_divider(id, path, div_num_out, div_den_out);
    if (ret != IM_OK) {
        return ret;
    }
    return IM_OK;
}

error_code_t hal_cpm_i2s_cgu_is_busy(hal_cpm_id_t id, bool *busy_out)
{
    (void)id;
    IM_HAL_PARAM_CHECK(busy_out != NULL);
    *busy_out = false;
    return IM_OK;
}

error_code_t hal_cpm_i2s_cgu_set_rate_hz(hal_cpm_id_t id, uint32_t rate_hz)
{
    hal_cpm_i2s_cgu_path_t path;
    hal_cpm_id_t parent_id;
    uint32_t parent_rate_hz;
    uint32_t m;
    uint32_t n;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(rate_hz != 0U);

    ret = hal_cpm_i2s_cgu_get_parent(id, &parent_id);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_i2s_cgu_get_path(id, &path);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_get_rate_hz(parent_id, &parent_rate_hz);
    if (ret != IM_OK) {
        return ret;
    }

    if (parent_rate_hz == 0U) {
        return IM_ERR_NOT_READY;
    }

    ret = hal_cpm_i2s_cgu_calc_divider(parent_rate_hz, rate_hz, &m, &n);
    if (ret != IM_OK) {
        return ret;
    }

    if (hal_cpm_i2s_cgu_is_path_enabled(id, path)) {
        hal_cpm_i2s_cgu_set_divider(id, path, m, n);
        hal_cpm_i2s_cgu_clear_saved_divider(id);
    } else {
        hal_cpm_i2s_cgu_save_divider(id, m, n);
    }

    return IM_OK;
}

static error_code_t hal_cpm_i2s_cgu_set_enabled(hal_cpm_id_t id, bool enabled)
{
    hal_cpm_i2s_cgu_path_t path;
    error_code_t ret;

    ret = hal_cpm_i2s_cgu_get_path(id, &path);
    if (ret != IM_OK) {
        return ret;
    }

    if (enabled) {
        uint32_t m;
        uint32_t n;

        if (hal_cpm_i2s_cgu_get_saved_divider(id, &m, &n)) {
            hal_cpm_i2s_cgu_set_divider(id, path, m, n);
        }
    }

    hal_cpm_i2s_cgu_enable_path(id, path, enabled);
    return IM_OK;
}

error_code_t hal_cpm_i2s_cgu_enable(hal_cpm_id_t id)
{
    return hal_cpm_i2s_cgu_set_enabled(id, true);
}

error_code_t hal_cpm_i2s_cgu_disable(hal_cpm_id_t id)
{
    return hal_cpm_i2s_cgu_set_enabled(id, false);
}

error_code_t hal_cpm_i2s_cgu_is_enabled(hal_cpm_id_t id,
                                        bool *is_enabled_out)
{
    hal_cpm_i2s_cgu_path_t path;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(is_enabled_out != NULL);

    ret = hal_cpm_i2s_cgu_get_path(id, &path);
    if (ret != IM_OK) {
        return ret;
    }

    *is_enabled_out = hal_cpm_i2s_cgu_is_path_enabled(id, path);
    return IM_OK;
}

/*
 * The I2S clock source mux is shared by TX and RX, so switching it re-sources
 * both directions. Reject a request that would either re-source a running peer
 * or strand a divider the idle peer already computed for the current source.
 */
static error_code_t hal_cpm_i2s_cgu_check_peer_source(hal_cpm_id_t id,
                                                      hal_cpm_id_t parent_id)
{
    hal_cpm_id_t peer_id;
    hal_cpm_i2s_cgu_path_t peer_path;
    hal_cpm_id_t peer_parent;
    error_code_t ret;

    if (id == HAL_CPM_ID_CLK_CGU_I2S_TX) {
        peer_id = HAL_CPM_ID_CLK_CGU_I2S_RX;
    } else if (id == HAL_CPM_ID_CLK_CGU_I2S_RX) {
        peer_id = HAL_CPM_ID_CLK_CGU_I2S_TX;
    } else {
        return IM_ERR_UNSUPPORTED;
    }

    ret = hal_cpm_i2s_cgu_get_path(peer_id, &peer_path);
    if (ret != IM_OK) {
        return ret;
    }

    if (hal_cpm_i2s_cgu_is_path_enabled(peer_id, peer_path)) {
        ret = hal_cpm_i2s_cgu_get_parent(peer_id, &peer_parent);
        if (ret != IM_OK) {
            return ret;
        }
        return (peer_parent == parent_id) ? IM_OK : IM_ERR_UNSUPPORTED;
    }

    /*
     * The idle peer can still hold a divider that was computed for the current
     * source; re-sourcing now would make that divider stale and the peer would
     * be enabled at the wrong rate.
     */
    if (hal_cpm_i2s_cgu_get_saved_parent(peer_id, &peer_parent) &&
        (peer_parent != parent_id)) {
        return IM_ERR_UNSUPPORTED;
    }

    return IM_OK;
}

error_code_t hal_cpm_i2s_cgu_set_parent(hal_cpm_id_t id,
                                        hal_cpm_id_t parent_id)
{
    hal_cpm_i2s_cgu_path_t new_path;
    hal_cpm_i2s_cgu_path_t old_path;
    bool was_enabled = false;
    uint32_t old_rate_hz = 0U;
    uint32_t parent_rate_hz;
    uint32_t m = 0U;
    uint32_t n = 0U;
    error_code_t ret;

    switch (parent_id) {
    case HAL_CPM_ID_CLK_SCLK_A:
    case HAL_CPM_ID_CLK_MPLL:
        new_path = HAL_CPM_I2S_CGU_PATH_CPM;
        break;
    case HAL_CPM_ID_CLK_ROSC2:
        new_path = HAL_CPM_I2S_CGU_PATH_AON;
        break;
    default:
        return IM_ERR_UNSUPPORTED;
    }

    ret = hal_cpm_i2s_cgu_check_peer_source(id, parent_id);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_i2s_cgu_get_path(id, &old_path);
    if (ret == IM_OK) {
        was_enabled = hal_cpm_i2s_cgu_is_path_enabled(id, old_path);
        ret = hal_cpm_i2s_cgu_get_rate_hz(id, &old_rate_hz);
        if (ret != IM_OK) {
            return ret;
        }

        if (old_rate_hz != 0U) {
            ret = hal_cpm_clk_get_rate_hz(parent_id, &parent_rate_hz);
            if (ret != IM_OK) {
                return ret;
            }

            if (parent_rate_hz == 0U) {
                return IM_ERR_NOT_READY;
            }

            ret = hal_cpm_i2s_cgu_calc_divider(parent_rate_hz,
                                                 old_rate_hz,
                                                 &m,
                                                 &n);
            if (ret != IM_OK) {
                return ret;
            }
        }
    }

    if (was_enabled) {
        hal_cpm_i2s_cgu_enable_path(id, old_path, false);
    }

    ret = hal_cpm_i2s_cgu_set_source(id, parent_id);
    if (ret != IM_OK) {
        return ret;
    }

    if (old_rate_hz != 0U) {
        if (was_enabled) {
            hal_cpm_i2s_cgu_set_divider(id, new_path, m, n);
            hal_cpm_i2s_cgu_clear_saved_divider(id);
        } else {
            hal_cpm_i2s_cgu_save_divider(id, m, n);
        }
    }

    if (was_enabled) {
        hal_cpm_i2s_cgu_enable_path(id, new_path, true);
    }

    return IM_OK;
}
