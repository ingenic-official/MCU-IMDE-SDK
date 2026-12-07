/**
 * @file main.c
 * @brief Entry point of the time_stats sample application.
 */
#include <os/thread.h>

#include "time_stats_sample.h"

int main(void)
{
    int ret;

    ret = time_stats_sample_run();

    return ret;
}
