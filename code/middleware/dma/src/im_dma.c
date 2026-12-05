/**
 * @file im_dma.c
 * @brief DMA middleware implementation for G32S10 devices.
 */

#include "im_dma.h"

#include <stdbool.h>
#include <malloc.h>
#include <string.h>

#include "hal_dma.h"
#include "im_irq.h"
#include "irqflags.h"

#define IM_DMA_IRQ_COUNT                   4U

typedef enum {
    IM_DMA_INIT_STATE_UNINITIALIZED = 0,
    IM_DMA_INIT_STATE_INITIALIZING,
    IM_DMA_INIT_STATE_READY,
} im_dma_init_state_t;

typedef enum {
    IM_DMA_TRANSFER_NORMAL = 0,
    IM_DMA_TRANSFER_LINKED,
    IM_DMA_TRANSFER_CYCLIC,
} im_dma_transfer_type_t;

typedef struct {
    hal_dma_controller_t controller;
    uint32_t irq_id;
    const char *name;
} im_dma_irq_config_t;

typedef struct {
    bool registered;
    bool enabled;
} im_dma_irq_state_t;

typedef struct im_dma_context im_dma_context_t;

struct im_dma_context {
    hal_dma_handle_t hal_handle;
    im_dma_t *owner;
    im_dma_callback_t callback;
    void *user_data;
    void *descriptor;
    uint32_t descriptor_capacity;
    uint32_t unit_size;
    hal_dma_request_t request;
    hal_dma_bus_width_t hal_bus_width;
    im_dma_state_t state;
    bool requested;
    bool opening;
    bool hal_opened;
};


static const im_dma_irq_config_t s_im_dma_irq_configs[IM_DMA_IRQ_COUNT] = {
    { HAL_DMA_CONTROLLER_PDMA0, (uint32_t)IRQ_PDMA0, "pdma0" },
    { HAL_DMA_CONTROLLER_PDMA0, (uint32_t)IRQ_PDMA0_DIP, "pdma0_dip" },
    { HAL_DMA_CONTROLLER_PDMA1, (uint32_t)IRQ_PDMA1, "pdma1" },
    { HAL_DMA_CONTROLLER_PDMA1, (uint32_t)IRQ_PDMA1_DIP, "pdma1_dip" },
};

static im_dma_irq_state_t s_im_dma_irq_states[IM_DMA_IRQ_COUNT];
static im_dma_init_state_t s_im_dma_init_state;

/*
 * Returns the active context owned by dma.
 * Caller must hold the local IRQ critical section.
 */
static im_dma_context_t *im_dma_context_get(const im_dma_t *dma)
{
    im_dma_context_t *impl;

    if ((dma == NULL) || (dma->private_context == NULL)) {
        return NULL;
    }

    impl = dma->private_context;
    if (!impl->requested || (impl->owner != dma)) {
        return NULL;
    }

    return impl;
}

static bool im_dma_bus_width_is_valid(im_dma_bus_width_t bus_width)
{
    return (bus_width == IM_DMA_BUS_WIDTH_8BIT) ||
           (bus_width == IM_DMA_BUS_WIDTH_16BIT) ||
           (bus_width == IM_DMA_BUS_WIDTH_32BIT);
}

static bool im_dma_unit_size_is_valid(uint32_t unit_size)
{
    return (unit_size == IM_DMA_UNIT_SIZE_AUTO) ||
           (unit_size == 1U) ||
           (unit_size == 2U) ||
           (unit_size == 4U) ||
           (unit_size == 8U) ||
           (unit_size == 16U) ||
           (unit_size == 32U) ||
           (unit_size == 64U) ||
           (unit_size >= 128U);
}

static uint32_t im_dma_descriptor_alignment_get(uint32_t descriptor_count)
{
    uint32_t alignment = HAL_DMA_DESCRIPTOR_ALIGN;
    uint32_t required_size = descriptor_count * HAL_DMA_DESCRIPTOR_SIZE;

    while (alignment < required_size) {
        alignment <<= 1U;
    }

    return alignment;
}

static void *im_dma_descriptor_allocate(uint32_t descriptor_count)
{
    uint32_t alignment;
    size_t size_bytes;

    if ((descriptor_count == 0U) ||
        (descriptor_count > IM_DMA_MAX_SEGMENT_COUNT)) {
        return NULL;
    }

    alignment = im_dma_descriptor_alignment_get(descriptor_count);
    size_bytes = (size_t)HAL_DMA_DESCRIPTOR_BUFFER_SIZE(descriptor_count);
    return memalign(alignment, size_bytes);
}

static error_code_t im_dma_bus_width_to_hal(im_dma_bus_width_t bus_width,
                                             hal_dma_bus_width_t *hal_width)
{
    if (hal_width == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    switch (bus_width) {
    case IM_DMA_BUS_WIDTH_8BIT:
        *hal_width = HAL_DMA_BUS_WIDTH_8BIT;
        return IM_OK;
    case IM_DMA_BUS_WIDTH_16BIT:
        *hal_width = HAL_DMA_BUS_WIDTH_16BIT;
        return IM_OK;
    case IM_DMA_BUS_WIDTH_32BIT:
        *hal_width = HAL_DMA_BUS_WIDTH_32BIT;
        return IM_OK;
    default:
        return IM_ERR_INVALID_PARAM;
    }
}

static void im_dma_hal_callback(hal_dma_handle_t *handle, void *user_data)
{
    im_dma_context_t *impl = (im_dma_context_t *)user_data;
    hal_dma_event_info_t event;
    im_dma_callback_t callback;
    im_dma_t *owner;
    void *callback_user_data;
    error_code_t status;
    error_code_t ret;
    irq_flags_t irq_state;

    if ((impl == NULL) || (handle != &impl->hal_handle)) {
        return;
    }

    ret = hal_dma_get_last_event(handle, &event);
    status = IM_ERR_HARDWARE;

    local_irq_save(irq_state);
    if (!impl->requested || (impl->owner == NULL)) {
        local_irq_restore(irq_state);
        return;
    }

    if (ret != IM_OK) {
        impl->state = IM_DMA_STATE_ERROR;
        status = ret;
    } else {
        switch (event.type) {
        case HAL_DMA_EVENT_DESCRIPTOR_COMPLETE:
            status = IM_OK;
            break;
        case HAL_DMA_EVENT_TRANSFER_COMPLETE:
            impl->state = IM_DMA_STATE_READY;
            status = IM_OK;
            break;
        case HAL_DMA_EVENT_ERROR:
        default:
            impl->state = IM_DMA_STATE_ERROR;
            status = IM_ERR_HARDWARE;
            break;
        }
    }

    callback = impl->callback;
    owner = impl->owner;
    callback_user_data = impl->user_data;
    local_irq_restore(irq_state);

    if ((callback != NULL) && (owner != NULL)) {
        callback(owner, status, callback_user_data);
    }
}

static error_code_t im_dma_hal_callbacks_register(im_dma_context_t *impl)
{
    error_code_t ret;
    uint32_t callback_id;

    ret = hal_dma_user_data_set(&impl->hal_handle, impl);
    if (ret != IM_OK) {
        return ret;
    }

    for (callback_id = 0U; callback_id < (uint32_t)HAL_DMA_CALLBACK_COUNT;
         callback_id++) {
        ret = hal_dma_callback_register(&impl->hal_handle,
                                        (hal_dma_callback_id_t)callback_id,
                                        im_dma_hal_callback);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}

static error_code_t im_dma_hal_open(im_dma_context_t *impl,
                                    hal_dma_bus_width_t hal_width)
{
    hal_dma_config_t config;
    error_code_t ret;

    config.request = impl->request;
    config.bus_width = hal_width;
    config.unit_size = impl->unit_size;
    config.descriptor = impl->descriptor;
    config.descriptor_capacity = impl->descriptor_capacity;

    ret = hal_dma_open(&impl->hal_handle, &config);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_dma_hal_callbacks_register(impl);
    if (ret != IM_OK) {
        (void)hal_dma_close(&impl->hal_handle);
        return ret;
    }

    impl->hal_opened = true;
    return IM_OK;
}

static error_code_t im_dma_prepare_start_resources(im_dma_context_t *impl,
                                                    uint32_t descriptor_count)
{
    void *new_descriptor = NULL;
    void *old_descriptor;
    uint32_t old_capacity;
    bool was_hal_opened;
    error_code_t ret;

    if ((impl == NULL) || (descriptor_count == 0U) ||
        (descriptor_count > IM_DMA_MAX_SEGMENT_COUNT)) {
        return IM_ERR_INVALID_PARAM;
    }

    if (impl->descriptor_capacity < descriptor_count) {
        new_descriptor = im_dma_descriptor_allocate(descriptor_count);
        if (new_descriptor == NULL) {
            return IM_ERR_NO_MEMORY;
        }
    } else if (impl->hal_opened) {
        return IM_OK;
    }

    was_hal_opened = impl->hal_opened;
    if (was_hal_opened) {
        ret = hal_dma_close(&impl->hal_handle);
        if (ret != IM_OK) {
            free(new_descriptor);
            return ret;
        }
        impl->hal_opened = false;
    }

    old_descriptor = impl->descriptor;
    old_capacity = impl->descriptor_capacity;
    if (new_descriptor != NULL) {
        impl->descriptor = new_descriptor;
        impl->descriptor_capacity = descriptor_count;
    }

    ret = im_dma_hal_open(impl, impl->hal_bus_width);
    if (ret == IM_OK) {
        if (new_descriptor != NULL) {
            free(old_descriptor);
        }
        return IM_OK;
    }

    if (new_descriptor != NULL) {
        impl->descriptor = old_descriptor;
        impl->descriptor_capacity = old_capacity;
        free(new_descriptor);
    }
    if (was_hal_opened) {
        (void)im_dma_hal_open(impl, impl->hal_bus_width);
    }
    return ret;
}

static void im_dma_irq_entry(uint32_t irq_id, void *user_data)
{
    (void)irq_id;
    hal_dma_irq_handler((hal_dma_controller_t)(uintptr_t)user_data);
}

static void im_dma_irq_close(uint32_t index)
{
    const im_dma_irq_config_t *config = &s_im_dma_irq_configs[index];
    im_dma_irq_state_t *state = &s_im_dma_irq_states[index];

    if (state->enabled) {
        (void)sys_irq_disable(config->irq_id);
        state->enabled = false;
    }
    if (state->registered) {
        (void)sys_irq_release(config->irq_id);
        state->registered = false;
    }
}

/* Roll back the IRQs opened before DMA initialization failed. */
static void im_dma_irq_rollback(uint32_t opened_count)
{
    while (opened_count > 0U) {
        opened_count--;
        im_dma_irq_close(opened_count);
    }
}

static error_code_t im_dma_irq_open(uint32_t index)
{
    const im_dma_irq_config_t *config = &s_im_dma_irq_configs[index];
    im_dma_irq_state_t *state = &s_im_dma_irq_states[index];
    error_code_t ret;

    ret = sys_irq_request(config->irq_id,
                         im_dma_irq_entry,
                         config->name,
                         (void *)(uintptr_t)config->controller);
    if (ret != IM_OK) {
        return ret;
    }
    state->registered = true;

    ret = sys_irq_enable(config->irq_id);
    if (ret != IM_OK) {
        im_dma_irq_close(index);
        return ret;
    }
    state->enabled = true;
    return IM_OK;
}

static error_code_t im_dma_initialize(void)
{
    irq_flags_t irq_state;
    error_code_t ret;
    uint32_t index;

    local_irq_save(irq_state);
    if (s_im_dma_init_state == IM_DMA_INIT_STATE_READY) {
        local_irq_restore(irq_state);
        return IM_OK;
    }
    if (s_im_dma_init_state == IM_DMA_INIT_STATE_INITIALIZING) {
        local_irq_restore(irq_state);
        return IM_ERR_BUSY;
    }
    s_im_dma_init_state = IM_DMA_INIT_STATE_INITIALIZING;
    local_irq_restore(irq_state);

    ret = hal_dma_init();
    if (ret == IM_OK) {
        for (index = 0U; index < IM_DMA_IRQ_COUNT; index++) {
            ret = im_dma_irq_open(index);
            if (ret != IM_OK) {
                im_dma_irq_rollback(index);
                break;
            }
        }
    }

    local_irq_save(irq_state);
    s_im_dma_init_state = (ret == IM_OK) ? IM_DMA_INIT_STATE_READY :
                                            IM_DMA_INIT_STATE_UNINITIALIZED;
    local_irq_restore(irq_state);
    return ret;
}

error_code_t im_dma_request(im_dma_t *dma,
                            hal_dma_request_t request,
                            im_dma_bus_width_t bus_width,
                            uint32_t unit_size,
                            im_dma_callback_t callback,
                            void *user_data)
{
    im_dma_context_t *impl;
    hal_dma_bus_width_t hal_width;
    error_code_t ret;
    irq_flags_t irq_state;

    if ((dma == NULL) || !im_dma_unit_size_is_valid(unit_size) ||
        !im_dma_bus_width_is_valid(bus_width)) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((unit_size == IM_DMA_UNIT_SIZE_AUTO) &&
        (bus_width != IM_DMA_BUS_WIDTH_32BIT)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = im_dma_bus_width_to_hal(bus_width, &hal_width);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_dma_initialize();
    if (ret != IM_OK) {
        return ret;
    }

    impl = malloc(sizeof(*impl));
    if (impl == NULL) {
        return IM_ERR_NO_MEMORY;
    }

    (void)memset(impl, 0, sizeof(*impl));
    impl->requested = true;
    impl->owner = dma;
    impl->request = request;
    impl->callback = callback;
    impl->user_data = user_data;
    impl->unit_size = unit_size;
    impl->hal_bus_width = hal_width;
    impl->state = IM_DMA_STATE_READY;

    local_irq_save(irq_state);
    if (im_dma_context_get(dma) != NULL) {
        local_irq_restore(irq_state);
        free(impl);
        return IM_ERR_ALREADY_EXISTS;
    }
    dma->private_context = impl;
    local_irq_restore(irq_state);
    return IM_OK;
}

static error_code_t im_dma_start_common(im_dma_t *dma,
                                        const void *source,
                                        void *destination,
                                        uint32_t length,
                                        im_dma_transfer_type_t type,
                                        uint32_t segment_count)
{
    im_dma_context_t *impl;
    error_code_t ret;
    irq_flags_t irq_state;

    if ((dma == NULL) || (source == NULL) || (destination == NULL) ||
        (length == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((type != IM_DMA_TRANSFER_NORMAL) &&
        ((segment_count == 0U) || (segment_count > IM_DMA_MAX_SEGMENT_COUNT))) {
        return IM_ERR_INVALID_PARAM;
    }

    local_irq_save(irq_state);
    impl = im_dma_context_get(dma);
    if (impl == NULL) {
        local_irq_restore(irq_state);
        return IM_ERR_NOT_READY;
    }
    if (impl->opening || (impl->state == IM_DMA_STATE_BUSY)) {
        local_irq_restore(irq_state);
        return IM_ERR_BUSY;
    }
    impl->opening = true;
    local_irq_restore(irq_state);

    ret = im_dma_prepare_start_resources(impl,
                                         (type == IM_DMA_TRANSFER_NORMAL) ? 1U :
                                                                           segment_count);

    local_irq_save(irq_state);
    if (ret != IM_OK) {
        impl->state = (ret == IM_ERR_HARDWARE) ? IM_DMA_STATE_ERROR :
                                                  IM_DMA_STATE_READY;
        impl->opening = false;
        local_irq_restore(irq_state);
        return ret;
    }

    switch (type) {
    case IM_DMA_TRANSFER_NORMAL:
        ret = hal_dma_start(&impl->hal_handle, (void *)source, destination, length);
        break;
    case IM_DMA_TRANSFER_LINKED:
        ret = hal_dma_start_linked(&impl->hal_handle,
                                   (void *)source,
                                   destination,
                                   length,
                                   segment_count);
        break;
    case IM_DMA_TRANSFER_CYCLIC:
        ret = hal_dma_start_cyclic(&impl->hal_handle,
                                   (void *)source,
                                   destination,
                                   length,
                                   segment_count);
        break;
    default:
        ret = IM_ERR_INVALID_PARAM;
        break;
    }

    if (ret == IM_OK) {
        impl->state = IM_DMA_STATE_BUSY;
    } else {
        impl->state = (ret == IM_ERR_HARDWARE) ? IM_DMA_STATE_ERROR :
                                                  IM_DMA_STATE_READY;
    }
    impl->opening = false;
    local_irq_restore(irq_state);
    return ret;
}

error_code_t im_dma_start(im_dma_t *dma,
                          const void *source,
                          void *destination,
                          uint32_t length)
{
    return im_dma_start_common(dma,
                               source,
                               destination,
                               length,
                               IM_DMA_TRANSFER_NORMAL,
                               1U);
}

error_code_t im_dma_start_linked(im_dma_t *dma,
                                 const void *source,
                                 void *destination,
                                 uint32_t length,
                                 uint32_t segment_count)
{
    return im_dma_start_common(dma,
                               source,
                               destination,
                               length,
                               IM_DMA_TRANSFER_LINKED,
                               segment_count);
}

error_code_t im_dma_start_cyclic(im_dma_t *dma,
                                 const void *source,
                                 void *destination,
                                 uint32_t length,
                                 uint32_t segment_count)
{
    return im_dma_start_common(dma,
                               source,
                               destination,
                               length,
                               IM_DMA_TRANSFER_CYCLIC,
                               segment_count);
}

error_code_t im_dma_stop(im_dma_t *dma)
{
    im_dma_context_t *impl;
    error_code_t ret;
    irq_flags_t irq_state;

    if (dma == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    local_irq_save(irq_state);
    impl = im_dma_context_get(dma);
    if (impl == NULL) {
        local_irq_restore(irq_state);
        return IM_ERR_NOT_READY;
    }
    if (impl->opening) {
        local_irq_restore(irq_state);
        return IM_ERR_BUSY;
    }
    if (impl->state != IM_DMA_STATE_BUSY) {
        local_irq_restore(irq_state);
        return IM_OK;
    }
    if (!impl->hal_opened) {
        local_irq_restore(irq_state);
        return IM_ERR_NOT_READY;
    }

    ret = hal_dma_stop(&impl->hal_handle);
    if (ret == IM_OK) {
        impl->state = IM_DMA_STATE_READY;
    }
    local_irq_restore(irq_state);
    return ret;
}

static void im_dma_event_convert(const hal_dma_event_info_t *hal_event,
                                 im_dma_event_info_t *event)
{
    switch (hal_event->type) {
    case HAL_DMA_EVENT_DESCRIPTOR_COMPLETE:
        event->type = IM_DMA_EVENT_DESCRIPTOR_COMPLETE;
        break;
    case HAL_DMA_EVENT_TRANSFER_COMPLETE:
        event->type = IM_DMA_EVENT_TRANSFER_COMPLETE;
        break;
    case HAL_DMA_EVENT_ERROR:
        event->type = IM_DMA_EVENT_ERROR;
        break;
    case HAL_DMA_EVENT_NONE:
    default:
        event->type = IM_DMA_EVENT_NONE;
        break;
    }
    event->descriptor_index = hal_event->descriptor_index;
    event->descriptor_advance = hal_event->descriptor_advance;
}

error_code_t im_dma_get_last_event(const im_dma_t *dma,
                                   im_dma_event_info_t *event_out)
{
    im_dma_context_t *impl;
    hal_dma_event_info_t hal_event;
    irq_flags_t irq_state;
    error_code_t ret;

    if ((dma == NULL) || (event_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    local_irq_save(irq_state);
    impl = im_dma_context_get(dma);
    if ((impl == NULL) || !impl->hal_opened) {
        local_irq_restore(irq_state);
        return IM_ERR_NOT_READY;
    }

    ret = hal_dma_get_last_event(&impl->hal_handle, &hal_event);
    if (ret == IM_OK) {
        im_dma_event_convert(&hal_event, event_out);
    }
    local_irq_restore(irq_state);
    return ret;
}

static error_code_t im_dma_read_addr(const im_dma_t *dma,
                                     uintptr_t *address,
                                     bool source)
{
    im_dma_context_t *impl;
    error_code_t ret;
    irq_flags_t irq_state;

    if ((dma == NULL) || (address == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    local_irq_save(irq_state);
    impl = im_dma_context_get(dma);
    if (impl == NULL) {
        local_irq_restore(irq_state);
        return IM_ERR_NOT_READY;
    }
    if (impl->opening || !impl->hal_opened) {
        local_irq_restore(irq_state);
        return impl->opening ? IM_ERR_BUSY : IM_ERR_NOT_READY;
    }

    ret = source ? hal_dma_get_src_addr(&impl->hal_handle, address) :
                   hal_dma_get_dst_addr(&impl->hal_handle, address);
    local_irq_restore(irq_state);
    return ret;
}

error_code_t im_dma_read_src_addr(const im_dma_t *dma, uintptr_t *address)
{
    return im_dma_read_addr(dma, address, true);
}

error_code_t im_dma_read_dst_addr(const im_dma_t *dma, uintptr_t *address)
{
    return im_dma_read_addr(dma, address, false);
}

error_code_t im_dma_release(im_dma_t *dma)
{
    im_dma_context_t *impl;
    void *descriptor;
    error_code_t ret;
    irq_flags_t irq_state;

    if (dma == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    local_irq_save(irq_state);
    impl = im_dma_context_get(dma);
    if (impl == NULL) {
        local_irq_restore(irq_state);
        return IM_ERR_NOT_READY;
    }
    if (impl->opening || (impl->state == IM_DMA_STATE_BUSY)) {
        local_irq_restore(irq_state);
        return IM_ERR_BUSY;
    }
    impl->opening = true;
    local_irq_restore(irq_state);

    ret = impl->hal_opened ? hal_dma_close(&impl->hal_handle) : IM_OK;
    if (ret != IM_OK) {
        local_irq_save(irq_state);
        impl->opening = false;
        local_irq_restore(irq_state);
        return ret;
    }

    impl->hal_opened = false;
    descriptor = impl->descriptor;
    impl->descriptor = NULL;
    impl->descriptor_capacity = 0U;
    free(descriptor);

    local_irq_save(irq_state);
    dma->private_context = NULL;
    impl->owner = NULL;
    impl->requested = false;
    local_irq_restore(irq_state);
    free(impl);
    return IM_OK;
}

error_code_t im_dma_get_state(const im_dma_t *dma, im_dma_state_t *state)
{
    im_dma_context_t *impl;
    irq_flags_t irq_state;

    if ((dma == NULL) || (state == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    local_irq_save(irq_state);
    impl = im_dma_context_get(dma);
    *state = (impl == NULL) ? IM_DMA_STATE_RELEASED : impl->state;
    local_irq_restore(irq_state);
    return IM_OK;
}
