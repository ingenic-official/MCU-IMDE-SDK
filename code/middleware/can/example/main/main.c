#include "im_can.h"

#include "im_error.h"
#include "im_log.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define CAN_EXAMPLE_CLOCK_HZ       24000000U
#define CAN_EXAMPLE_BITRATE        1000000U
#define CAN_EXAMPLE_TIMEOUT_MS     1000U
#define CAN_EXAMPLE_FRAME_ID       0x123U
#define CAN_EXAMPLE_FRAME_LEN      8U
#define CAN_EXAMPLE_QUEUE_COUNT    2U

static im_can_frame_t s_can_example_rx_queue[CAN_EXAMPLE_QUEUE_COUNT];
static im_can_frame_t s_can0_example_rx_queue[CAN_EXAMPLE_QUEUE_COUNT];
static im_can_t s_can0_example;
static im_can_t s_can1_example;

static error_code_t can_example_open(im_can_t *dev,
                                     can_regs_t *instance,
                                     im_can_frame_t *rx_queue,
                                     const char *irq_name)
{
    im_can_config_t config;
    im_can_filter_t filter;
    error_code_t ret;

    im_can_config_struct_init(&config);
    config.hal_config.instance = instance;
    config.hal_config.module_clock_hz = CAN_EXAMPLE_CLOCK_HZ;
    config.hal_config.fd_enable = false;
    config.nominal_bitrate = CAN_EXAMPLE_BITRATE;
    config.tx_mode = IM_CAN_TRANSFER_IRQ;
    config.rx_mode = IM_CAN_TRANSFER_IRQ;
    config.irq_name = irq_name;
    config.rx_queue = rx_queue;
    config.rx_queue_count = CAN_EXAMPLE_QUEUE_COUNT;

    ret = im_can_init(dev, &config);
    if (ret != IM_OK) {
        IM_LOGE("CAN example: init failed ret=%d", (int)ret);
        return ret;
    }

    im_can_filter_struct_init(&filter);
    filter.id = CAN_EXAMPLE_FRAME_ID;
    filter.mask = 0U;
    ret = im_can_filter_config(dev, 0U, &filter, true);
    if (ret != IM_OK) {
        IM_LOGE("CAN example: filter failed ret=%d", (int)ret);
        (void)im_can_deinit(dev);
    }
    return ret;
}

static error_code_t can_example_verify(const im_can_frame_t *expected,
                                       const im_can_frame_t *actual)
{
    if ((actual->id != expected->id) ||
        (actual->len != expected->len) ||
        (actual->is_extended != expected->is_extended) ||
        (actual->is_remote != expected->is_remote) ||
        (actual->is_fd != expected->is_fd) ||
        (memcmp(actual->data, expected->data, expected->len) != 0)) {
        IM_LOGE("CAN example: received frame mismatch");
        return IM_ERR_IO;
    }
    return IM_OK;
}

static error_code_t can_example_run(void)
{
    im_can_frame_t tx_frame;
    im_can_frame_t rx_frame;
    error_code_t ret;
    error_code_t deinit_ret;
    bool can0_ready = false;
    bool can1_ready = false;
    uint32_t index;

    IM_LOGI("CAN example: start");

    IM_LOGI("CAN example: opening CAN0");
    ret = can_example_open(&s_can0_example,
                           CAN0,
                           s_can0_example_rx_queue,
                           "can0_example");
    if (ret != IM_OK) {
        return ret;
    }
    can0_ready = true;

    IM_LOGI("CAN example: CAN0 ready, opening CAN1");
    ret = can_example_open(&s_can1_example,
                           CAN1,
                           s_can_example_rx_queue,
                           "can1_example");
    if (ret != IM_OK) {
        (void)im_can_deinit(&s_can0_example);
        return ret;
    }
    can1_ready = true;

    im_can_frame_struct_init(&tx_frame);
    tx_frame.id = CAN_EXAMPLE_FRAME_ID;
    tx_frame.len = CAN_EXAMPLE_FRAME_LEN;
    for (index = 0U; index < tx_frame.len; index++) {
        tx_frame.data[index] = (uint8_t)(0xA0U + index);
    }

    IM_LOGI("CAN example: CAN1 ready, transmitting CAN0 -> CAN1");
    ret = im_can_transfer(&s_can0_example,
                          &tx_frame,
                          CAN_EXAMPLE_TIMEOUT_MS);
    if (ret == IM_OK) {
        IM_LOGI("CAN example: transmit completed, receiving on CAN1");
        ret = im_can_receive(&s_can1_example,
                             &rx_frame,
                             CAN_EXAMPLE_TIMEOUT_MS);
    }
    if (ret == IM_OK) {
        ret = can_example_verify(&tx_frame, &rx_frame);
    }
    if (ret == IM_OK) {
        IM_LOGI("CAN example: CAN0 -> CAN1 IRQ transfer passed");
    } else {
        IM_LOGE("CAN example: transfer failed ret=%d", (int)ret);
    }

    if (can1_ready) {
        deinit_ret = im_can_deinit(&s_can1_example);
        if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
            ret = deinit_ret;
        }
    }
    if (can0_ready) {
        deinit_ret = im_can_deinit(&s_can0_example);
        if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
            ret = deinit_ret;
        }
    }
    return ret;
}

int main(void)
{
    error_code_t ret = can_example_run();

    if (ret != IM_OK) {
        IM_LOGE("CAN example: exit ret=%d", (int)ret);
    }
    return (int)ret;
}
