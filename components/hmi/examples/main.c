/**
 * @file main.c
 * @brief Entry point of the HMI example application.
 */
#include "hmi_example.h"

int main(void)
{
    int ret;

    ret = hmi_example_run();

    return ret;
}
