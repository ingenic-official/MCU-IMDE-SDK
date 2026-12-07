/* Shared task-to-Host command delivery for shell tests and future modules. */
#include <stddef.h>
#include <string.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

#include "btstack_run_loop.h"
#include "swtbt_stack_demo_dispatch.h"

#define IM_BT_DEMO_QUEUE_LENGTH 8

typedef struct {
    swtbt_stack_demo_request_handler_t handler;
    uint16_t size;
    uint8_t classic;
    uint32_t generation;
    /* Word alignment also permits handlers to decode small struct payloads. */
    uint32_t data[BTSTACK_DEMO_REQUEST_BYTES / sizeof(uint32_t)];
} swtbt_stack_demo_request_t;

static QueueHandle_t request_queue;
static swtbt_stack_context_callback_registration_t dispatch_registration;
static uint32_t classic_generation;
static int classic_blocked;

uint32_t swtbt_stack_demo_dispatch_generation(void)
{
    return __atomic_load_n(&classic_generation, __ATOMIC_ACQUIRE);
}

void swtbt_stack_demo_dispatch_gate_classic(int blocked)
{
    if (blocked) {
        __atomic_store_n(&classic_blocked, 1, __ATOMIC_RELEASE);
        __atomic_add_fetch(&classic_generation, 1U, __ATOMIC_ACQ_REL);
    } else {
        __atomic_store_n(&classic_blocked, 0, __ATOMIC_RELEASE);
    }
}

static void dispatch_on_host(void *context)
{
    swtbt_stack_demo_request_t request;
    (void)context;

    while (xQueueReceive(request_queue, &request, 0) == pdTRUE) {
        if (!request.classic || (!__atomic_load_n(&classic_blocked, __ATOMIC_ACQUIRE) &&
                                 request.generation == swtbt_stack_demo_dispatch_generation())) {
            request.handler(request.data, request.size);
        }
    }
}

int swtbt_stack_demo_dispatch_init(void)
{
    QueueHandle_t queue;

    if (request_queue != NULL) {
        return BTSTACK_DEMO_POST_OK;
    }
    queue = xQueueCreate(IM_BT_DEMO_QUEUE_LENGTH, sizeof(swtbt_stack_demo_request_t));
    if (queue == NULL) {
        return BTSTACK_DEMO_POST_NOT_READY;
    }
    dispatch_registration.callback = dispatch_on_host;
    dispatch_registration.context = NULL;
    taskENTER_CRITICAL();
    request_queue = queue;
    taskEXIT_CRITICAL();
    return BTSTACK_DEMO_POST_OK;
}

static int dispatch_post(swtbt_stack_demo_request_handler_t handler, const void *data,
                         uint16_t size, int classic)
{
    swtbt_stack_demo_request_t request;
    QueueHandle_t queue;

    if (handler == NULL || size > BTSTACK_DEMO_REQUEST_BYTES || (size != 0 && data == NULL)) {
        return BTSTACK_DEMO_POST_INVALID;
    }
    taskENTER_CRITICAL();
    queue = request_queue;
    taskEXIT_CRITICAL();
    if (queue == NULL) {
        return BTSTACK_DEMO_POST_NOT_READY;
    }
    memset(&request, 0, sizeof(request));
    /* Capture the epoch before checking the gate: a preempted producer must
     * not acquire the new epoch after a complete stop/rebuild/unblock cycle. */
    request.generation = swtbt_stack_demo_dispatch_generation();
    if (classic && __atomic_load_n(&classic_blocked, __ATOMIC_ACQUIRE)) {
        return BTSTACK_DEMO_POST_QUEUE_FULL;
    }
    request.classic = classic != 0;
    request.handler = handler;
    request.size = size;
    if (size != 0) {
        memcpy(request.data, data, size);
    }
    if (xQueueSend(queue, &request, 0) != pdTRUE) {
        return BTSTACK_DEMO_POST_QUEUE_FULL;
    }
    /* Repeated wakes may coalesce; the queue retains every accepted request. */
    swtbt_stack_run_loop_execute_on_main_thread(&dispatch_registration);
    return BTSTACK_DEMO_POST_OK;
}

int swtbt_stack_demo_dispatch_post(swtbt_stack_demo_request_handler_t handler, const void *data,
                                   uint16_t size)
{
    return dispatch_post(handler, data, size, 0);
}

int swtbt_stack_demo_dispatch_post_classic(swtbt_stack_demo_request_handler_t handler,
                                           const void *data, uint16_t size)
{
    return dispatch_post(handler, data, size, 1);
}
