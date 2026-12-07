/**
 * @file main.c
 * @brief Entry point of the example image: the board, then the example.
 */

#include "im_ae_example.h"
#include "im_ae_example_board.h"
#include "im_error.h"

#ifndef IMAE_EXAMPLE_ENTRY
#error "IMAE_EXAMPLE_ENTRY is not defined"
#endif

int main(void)
{
    error_code_t ret;

    ret = im_ae_example_board_init();
    if (ret != IM_OK)
        goto board_down;

    ret = IMAE_EXAMPLE_ENTRY();

board_down:
    im_ae_example_board_deinit();

    return (int)ret;
}
