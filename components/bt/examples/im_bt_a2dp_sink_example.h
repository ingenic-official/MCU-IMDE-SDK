/**
 * @file im_bt_a2dp_sink_example.h
 * @brief How a product uses Bluetooth as an A2DP Sink speaker.
 */
#ifndef IM_BT_A2DP_SINK_EXAMPLE_H
#define IM_BT_A2DP_SINK_EXAMPLE_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Start the example in its own task.
 *
 * @return 0 when the task was created, -1 on failure
 */
int im_bt_a2dp_sink_example_start(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_BT_A2DP_SINK_EXAMPLE_H */
