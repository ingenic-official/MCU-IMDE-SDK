/**
 * @file aon_cycle.h
 * @brief G32S107 AON mode cycle test.
 */
#ifndef AON_CYCLE_H
#define AON_CYCLE_H

#include "aon_cycle_config.h"
#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Run the cycle from the V1 side.
 *
 * Returns only when setup fails. Hibernate and deep may cold-restart V1.
 */
error_code_t aon_cycle_v1_run(void);

/**
 * @brief Run the V0 side of the cycle.
 *
 * Returns only when setup fails. The normal test loop is continuous.
 */
error_code_t aon_cycle_v0_run(void);

#ifdef __cplusplus
}
#endif

#endif /* AON_CYCLE_H */
