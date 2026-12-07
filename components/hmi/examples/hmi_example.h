#ifndef HMI_EXAMPLE_H
#define HMI_EXAMPLE_H

/**
 * @brief Run the HMI demo: init the service, exchange messages both ways and
 *        report the payload pool statistics.
 * @return 0 when every message was delivered, negative otherwise.
 */
int hmi_example_run(void);

#endif /* HMI_EXAMPLE_H */
