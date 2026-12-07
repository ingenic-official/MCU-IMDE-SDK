/**
 * @file main.c
 * @brief I2D single-case example entry: only calls i2d_single_transform_run().
 *
 * The actual flow, buffers and tunables (resolution / format / rotation)
 * live in i2d_single_transform.c; this file does not configure I2D at all.
 */

#include "im_error.h"
#include "im_log.h"

/* The only exported symbol; there is no companion header for it. */
error_code_t i2d_single_transform_run(void);

int main(void)
{
    error_code_t ret;

    ret = i2d_single_transform_run();

    if (ret != IM_OK) {
        IM_LOGE("I2D example: exit ret=%d", (int)ret);
    }

    return (int)ret;
}
