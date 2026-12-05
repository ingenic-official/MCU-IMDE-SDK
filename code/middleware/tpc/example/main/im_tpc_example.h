/**
 * @file im_tpc_example.h
 * @brief Selectable TPC middleware usage examples.
 */
#ifndef IM_TPC_EXAMPLE_H
#define IM_TPC_EXAMPLE_H

#include "im_tpc.h"

/** Application example selected by main.c. */
typedef enum {
    IM_TPC_EXAMPLE_SINGLE_PRINT = 0,          /**< One synchronous MID print. */
    IM_TPC_EXAMPLE_MULTI_PRINT,               /**< Multiple prints in one MID session. */
    IM_TPC_EXAMPLE_SINGLE_PRINT_NON_ALIGN,    /**< One automatic non-align print. */
    IM_TPC_EXAMPLE_SINGLE_PRINT_ALIGN,        /**< One automatic align print. */
    IM_TPC_EXAMPLE_COUNT,                     /**< Number of selectable identifiers. */
} im_tpc_example_id_t;

/**
 * @brief Run one synchronous TPC MID print.
 * @return IM_OK on success, otherwise an SDK error code.
 */
error_code_t im_tpc_example_single_print_run(void);

/**
 * @brief Run repeated TPC MID prints in one session.
 * @return IM_OK when every configured round succeeds.
 */
error_code_t im_tpc_example_multi_print_run(void);

/**
 * @brief Run one automatic non-align TPC MID print.
 * @return IM_OK on success, otherwise an SDK error code.
 */
error_code_t im_tpc_example_single_print_non_align_run(void);

/**
 * @brief Run one automatic align TPC MID print.
 * @return IM_OK on success, otherwise an SDK error code.
 */
error_code_t im_tpc_example_single_print_align_run(void);

#endif /* IM_TPC_EXAMPLE_H */
