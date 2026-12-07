#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <im_msc.h>
#include <os/os.h>

#include "im_msc_device_internal.h"
#include "msc_ctrl.h"

typedef enum {
    IM_MSC_CLAIM_ACQUIRING = 0,
    IM_MSC_CLAIM_ACTIVE,
    IM_MSC_CLAIM_RELEASING,
} im_msc_claim_state_t;

struct im_msc_consumer_guard_registration {
    im_msc_consumer_guard_ops_t ops;
    void *context;
    uint32_t callback_inflight;
    uint32_t hold_count;
    struct im_msc_consumer_guard_registration *next;
};

struct im_msc_claim_hold {
    im_msc_consumer_guard_registration_t *registration;
    void *token;
};

struct im_msc_io_claim {
    im_msc_device_t *device;
    im_msc_claim_state_t state;
    struct mutex lock;
    uint32_t io_inflight;
    im_msc_card_info_t identity;
    struct im_msc_claim_hold *holds;
    size_t hold_capacity;
    size_t hold_count;
};

static DEFINE_MUTEX(s_guard_registry_lock);
static im_msc_consumer_guard_registration_t *s_guard_head;
static im_msc_consumer_guard_registration_t *s_guard_tail;
static uint32_t s_guard_generation;
static bool s_test_suite_active;
static thread_ptr_t s_test_suite_owner;

static bool test_suite_blocks_current(void)
{
    return s_test_suite_active && os_thread_get_current() != s_test_suite_owner;
}

static bool registry_has_claim_locked(void)
{
    uint32_t ctrl_id;

    for (ctrl_id = 0U; ctrl_id < msc_ctrl_count(); ++ctrl_id) {
        im_msc_device_t *device = msc_ctrl_registered_device_get(ctrl_id);

        if (device == NULL)
            continue;
        os_mutex_lock(&device->lock);
        if (device->io_claim != NULL) {
            os_mutex_unlock(&device->lock);
            return true;
        }
        os_mutex_unlock(&device->lock);
    }
    return false;
}

error_code_t im_msc_consumer_guard_register(
    const im_msc_consumer_guard_ops_t *ops, void *context,
    im_msc_consumer_guard_registration_t **registration_out)
{
    im_msc_consumer_guard_registration_t *registration;
    im_msc_consumer_guard_registration_t *current;

    if (ops == NULL || ops->name == NULL || ops->acquire == NULL ||
        ops->release == NULL || registration_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *registration_out = NULL;
    registration = malloc(sizeof(*registration));
    if (registration == NULL)
        return IM_ERR_NO_MEMORY;
    registration->ops = *ops;
    registration->context = context;
    registration->callback_inflight = 0U;
    registration->hold_count = 0U;
    registration->next = NULL;

    os_mutex_lock(&s_guard_registry_lock);
    if (test_suite_blocks_current() || registry_has_claim_locked()) {
        os_mutex_unlock(&s_guard_registry_lock);
        free(registration);
        return IM_ERR_BUSY;
    }
    for (current = s_guard_head; current != NULL; current = current->next) {
        if (current->context == context &&
            current->ops.acquire == ops->acquire &&
            current->ops.release == ops->release) {
            os_mutex_unlock(&s_guard_registry_lock);
            free(registration);
            return IM_ERR_ALREADY_REGISTERED;
        }
    }
    if (s_guard_tail == NULL)
        s_guard_head = registration;
    else
        s_guard_tail->next = registration;
    s_guard_tail = registration;
    s_guard_generation++;
    os_mutex_unlock(&s_guard_registry_lock);
    *registration_out = registration;
    return IM_OK;
}

error_code_t im_msc_consumer_guard_unregister(
    im_msc_consumer_guard_registration_t *registration)
{
    im_msc_consumer_guard_registration_t *current;
    im_msc_consumer_guard_registration_t *previous = NULL;

    if (registration == NULL)
        return IM_ERR_INVALID_PARAM;
    os_mutex_lock(&s_guard_registry_lock);
    for (current = s_guard_head; current != NULL; current = current->next) {
        if (current == registration)
            break;
        previous = current;
    }
    if (current == NULL) {
        os_mutex_unlock(&s_guard_registry_lock);
        return IM_ERR_NOT_FOUND;
    }
    if (current->callback_inflight != 0U || current->hold_count != 0U) {
        os_mutex_unlock(&s_guard_registry_lock);
        return IM_ERR_BUSY;
    }
    if (previous == NULL)
        s_guard_head = current->next;
    else
        previous->next = current->next;
    if (s_guard_tail == current)
        s_guard_tail = previous;
    s_guard_generation++;
    os_mutex_unlock(&s_guard_registry_lock);
    free(current);
    return IM_OK;
}

static void claim_provider_release(struct im_msc_claim_hold *hold)
{
    im_msc_consumer_guard_registration_t *registration =
        hold->registration;

    registration->ops.release(registration->context, hold->token);
    hold->token = NULL;
    os_mutex_lock(&s_guard_registry_lock);
    if (registration->hold_count != 0U)
        registration->hold_count--;
    os_mutex_unlock(&s_guard_registry_lock);
}

static void claim_provider_release_all(im_msc_io_claim_t *claim)
{
    while (claim->hold_count != 0U) {
        claim->hold_count--;
        claim_provider_release(&claim->holds[claim->hold_count]);
    }
}

static void claim_destroy(im_msc_io_claim_t *claim)
{
    if (claim == NULL)
        return;
    os_mutex_uninit(&claim->lock);
    free(claim->holds);
    free(claim);
}

static void claim_clear_device(im_msc_io_claim_t *claim)
{
    im_msc_device_t *device = claim->device;

    os_mutex_lock(&device->lock);
    if (device->io_claim == claim)
        device->io_claim = NULL;
    os_mutex_unlock(&device->lock);
}

static void claim_rollback(im_msc_io_claim_t *claim)
{
    claim_provider_release_all(claim);
    claim_clear_device(claim);
    claim_destroy(claim);
}

static error_code_t claim_snapshot_providers(im_msc_io_claim_t *claim)
{
    im_msc_device_t *device = claim->device;

    for (;;) {
        im_msc_consumer_guard_registration_t *registration;
        struct im_msc_claim_hold *holds = NULL;
        uint32_t generation;
        size_t count = 0U;
        size_t index = 0U;

        os_mutex_lock(&s_guard_registry_lock);
        generation = s_guard_generation;
        for (registration = s_guard_head; registration != NULL;
             registration = registration->next)
            count++;
        os_mutex_unlock(&s_guard_registry_lock);

        if (count != 0U) {
            holds = calloc(count, sizeof(*holds));
            if (holds == NULL)
                return IM_ERR_NO_MEMORY;
        }

        os_mutex_lock(&s_guard_registry_lock);
        if (generation != s_guard_generation) {
            os_mutex_unlock(&s_guard_registry_lock);
            free(holds);
            continue;
        }
        os_mutex_lock(&device->lock);
        if (test_suite_blocks_current()) {
            os_mutex_unlock(&device->lock);
            os_mutex_unlock(&s_guard_registry_lock);
            free(holds);
            return IM_ERR_BUSY;
        }
        if (device->unregistering ||
            msc_ctrl_registered_device_get(device->ctrl_id) != device) {
            os_mutex_unlock(&device->lock);
            os_mutex_unlock(&s_guard_registry_lock);
            free(holds);
            return IM_ERR_NO_DEVICE;
        }
        if (device->io_claim != NULL) {
            os_mutex_unlock(&device->lock);
            os_mutex_unlock(&s_guard_registry_lock);
            free(holds);
            return IM_ERR_BUSY;
        }
        device->io_claim = claim;
        os_mutex_unlock(&device->lock);

        for (registration = s_guard_head; registration != NULL;
             registration = registration->next) {
            holds[index++].registration = registration;
            registration->callback_inflight++;
        }
        os_mutex_unlock(&s_guard_registry_lock);
        claim->holds = holds;
        claim->hold_capacity = count;
        return IM_OK;
    }
}

static error_code_t claim_acquire_providers(im_msc_io_claim_t *claim)
{
    size_t index;

    for (index = 0U; index < claim->hold_capacity; ++index) {
        struct im_msc_claim_hold *hold = &claim->holds[index];
        im_msc_consumer_guard_registration_t *registration =
            hold->registration;
        error_code_t status;

        status = registration->ops.acquire(registration->context,
                                           claim->device->ctrl_id,
                                           &hold->token);
        if (status == IM_OK && hold->token == NULL)
            status = IM_ERR_UNKNOWN;

        os_mutex_lock(&s_guard_registry_lock);
        registration->callback_inflight--;
        if (status == IM_OK)
            registration->hold_count++;
        os_mutex_unlock(&s_guard_registry_lock);

        if (status != IM_OK) {
            size_t remaining;

            os_mutex_lock(&s_guard_registry_lock);
            for (remaining = index + 1U;
                 remaining < claim->hold_capacity; ++remaining)
                claim->holds[remaining].registration->callback_inflight--;
            os_mutex_unlock(&s_guard_registry_lock);
            if (!s_test_suite_active) {
                printf("msc claim: guard %s acquire failed (%d)\n",
                       registration->ops.name, (int)status);
            }
            return status;
        }
        claim->hold_count++;
    }
    return IM_OK;
}

static error_code_t current_media_info_locked(
    im_msc_device_t *device, im_msc_card_info_t *info_out)
{
    if (device->card == NULL || !device->block_device.available)
        return IM_ERR_NO_DEVICE;
    if (device->state != IM_MSC_DEVICE_READY)
        return IM_ERR_NOT_READY;
    return msc_card_info_get(device->card, info_out);
}

static bool media_identity_matches(const im_msc_card_info_t *expected,
                                   const im_msc_card_info_t *actual)
{
    return expected->type == actual->type &&
        expected->block_size == actual->block_size &&
        expected->block_count == actual->block_count &&
        memcmp(expected->raw_cid, actual->raw_cid,
               sizeof(expected->raw_cid)) == 0;
}

error_code_t im_msc_device_io_claim_acquire(
    im_msc_device_t *device, im_msc_io_claim_t **claim_out)
{
    im_msc_io_claim_t *claim;
    error_code_t status;

    if (device == NULL || claim_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *claim_out = NULL;
    claim = malloc(sizeof(*claim));
    if (claim == NULL)
        return IM_ERR_NO_MEMORY;
    memset(claim, 0, sizeof(*claim));
    claim->device = device;
    claim->state = IM_MSC_CLAIM_ACQUIRING;
    os_mutex_init(&claim->lock);

    status = claim_snapshot_providers(claim);
    if (status != IM_OK) {
        claim_destroy(claim);
        return status;
    }
    status = claim_acquire_providers(claim);
    if (status != IM_OK) {
        claim_rollback(claim);
        return status;
    }

    os_mutex_lock(&device->io_lock);
    status = current_media_info_locked(device, &claim->identity);
    os_mutex_unlock(&device->io_lock);
    if (status != IM_OK) {
        claim_rollback(claim);
        return status;
    }

    os_mutex_lock(&device->lock);
    os_mutex_lock(&claim->lock);
    claim->state = IM_MSC_CLAIM_ACTIVE;
    os_mutex_unlock(&claim->lock);
    os_mutex_unlock(&device->lock);
    *claim_out = claim;
    return IM_OK;
}

static error_code_t claim_io_enter(im_msc_io_claim_t *claim)
{
    im_msc_device_t *device;
    error_code_t status = IM_OK;

    if (claim == NULL)
        return IM_ERR_INVALID_PARAM;
    device = claim->device;
    os_mutex_lock(&device->lock);
    os_mutex_lock(&claim->lock);
    if (device->io_claim != claim || device->unregistering)
        status = IM_ERR_NO_DEVICE;
    else if (claim->state != IM_MSC_CLAIM_ACTIVE)
        status = IM_ERR_BUSY;
    else
        claim->io_inflight++;
    os_mutex_unlock(&claim->lock);
    os_mutex_unlock(&device->lock);
    return status;
}

static void claim_io_exit(im_msc_io_claim_t *claim)
{
    os_mutex_lock(&claim->lock);
    if (claim->io_inflight != 0U)
        claim->io_inflight--;
    os_mutex_unlock(&claim->lock);
}

static error_code_t claim_range_validate(const im_msc_io_claim_t *claim,
                                         uint64_t lba,
                                         uint32_t block_count)
{
    if (block_count == 0U || lba >= claim->identity.block_count ||
        (uint64_t)block_count > claim->identity.block_count - lba)
        return IM_ERR_INVALID_PARAM;
    return IM_OK;
}

static error_code_t claim_media_validate_locked(
    im_msc_io_claim_t *claim, im_msc_card_info_t *current_out)
{
    error_code_t status = current_media_info_locked(claim->device,
                                                    current_out);

    if (status != IM_OK)
        return status;
    return media_identity_matches(&claim->identity, current_out) ?
        IM_OK : IM_ERR_CROSS_DEVICE;
}

error_code_t im_msc_io_claim_card_info_get(
    im_msc_io_claim_t *claim, im_msc_card_info_t *info_out)
{
    error_code_t status;

    if (claim == NULL || info_out == NULL)
        return IM_ERR_INVALID_PARAM;
    status = claim_io_enter(claim);
    if (status != IM_OK)
        return status;
    os_mutex_lock(&claim->device->io_lock);
    status = claim_media_validate_locked(claim, info_out);
    os_mutex_unlock(&claim->device->io_lock);
    claim_io_exit(claim);
    return status;
}

error_code_t im_msc_io_claim_read(
    im_msc_io_claim_t *claim, uint64_t lba, uint32_t block_count,
    void *buffer, uint32_t *completed_blocks_out)
{
    im_msc_card_info_t current;
    error_code_t status;

    if (completed_blocks_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *completed_blocks_out = 0U;
    if (claim == NULL || buffer == NULL)
        return IM_ERR_INVALID_PARAM;
    status = claim_range_validate(claim, lba, block_count);
    if (status != IM_OK)
        return status;
    status = claim_io_enter(claim);
    if (status != IM_OK)
        return status;
    os_mutex_lock(&claim->device->io_lock);
    status = claim_media_validate_locked(claim, &current);
    if (status == IM_OK)
        status = msc_card_read(claim->device->card, lba, buffer, block_count,
                               completed_blocks_out);
    os_mutex_unlock(&claim->device->io_lock);
    claim_io_exit(claim);
    return status;
}

error_code_t im_msc_io_claim_write(
    im_msc_io_claim_t *claim, uint64_t lba, uint32_t block_count,
    const void *buffer, uint32_t *completed_blocks_out)
{
    im_msc_card_info_t current;
    error_code_t status;

    if (completed_blocks_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *completed_blocks_out = 0U;
    if (claim == NULL || buffer == NULL)
        return IM_ERR_INVALID_PARAM;
    status = claim_range_validate(claim, lba, block_count);
    if (status != IM_OK)
        return status;
    status = claim_io_enter(claim);
    if (status != IM_OK)
        return status;
    os_mutex_lock(&claim->device->io_lock);
    status = claim_media_validate_locked(claim, &current);
    if (status == IM_OK && current.read_only)
        status = IM_ERR_READ_ONLY;
    if (status == IM_OK)
        status = msc_card_write(claim->device->card, lba, buffer, block_count,
                                completed_blocks_out);
    os_mutex_unlock(&claim->device->io_lock);
    claim_io_exit(claim);
    return status;
}

error_code_t im_msc_io_claim_erase(
    im_msc_io_claim_t *claim, uint64_t lba, uint32_t block_count)
{
    im_msc_card_info_t current;
    error_code_t status;

    if (claim == NULL)
        return IM_ERR_INVALID_PARAM;
    if (claim->device->block_device.geometry.erase_granularity_blocks == 0U)
        return IM_ERR_UNSUPPORTED;
    if (lba % claim->device->block_device.geometry.erase_granularity_blocks !=
            0U ||
        block_count %
            claim->device->block_device.geometry.erase_granularity_blocks !=
            0U)
        return IM_ERR_INVALID_PARAM;
    status = claim_range_validate(claim, lba, block_count);
    if (status != IM_OK)
        return status;
    status = claim_io_enter(claim);
    if (status != IM_OK)
        return status;
    os_mutex_lock(&claim->device->io_lock);
    status = claim_media_validate_locked(claim, &current);
    if (status == IM_OK && current.read_only)
        status = IM_ERR_READ_ONLY;
    if (status == IM_OK)
        status = msc_card_erase(claim->device->card, lba, block_count);
    os_mutex_unlock(&claim->device->io_lock);
    claim_io_exit(claim);
    return status;
}

error_code_t im_msc_io_claim_release(im_msc_io_claim_t *claim)
{
    im_msc_device_t *device;

    if (claim == NULL)
        return IM_ERR_INVALID_PARAM;
    device = claim->device;
    os_mutex_lock(&device->lock);
    os_mutex_lock(&claim->lock);
    if (device->io_claim != claim ||
        claim->state != IM_MSC_CLAIM_ACTIVE) {
        os_mutex_unlock(&claim->lock);
        os_mutex_unlock(&device->lock);
        return IM_ERR_BUSY;
    }
    claim->state = IM_MSC_CLAIM_RELEASING;
    if (claim->io_inflight != 0U) {
        claim->state = IM_MSC_CLAIM_ACTIVE;
        os_mutex_unlock(&claim->lock);
        os_mutex_unlock(&device->lock);
        return IM_ERR_BUSY;
    }
    os_mutex_unlock(&claim->lock);
    os_mutex_unlock(&device->lock);

    claim_provider_release_all(claim);
    claim_clear_device(claim);
    claim_destroy(claim);
    return IM_OK;
}

error_code_t im_msc_device_consumer_access_check(im_msc_device_t *device)
{
    error_code_t status;

    if (device == NULL)
        return IM_ERR_INVALID_PARAM;
    os_mutex_lock(&device->lock);
    if (device->unregistering)
        status = IM_ERR_NO_DEVICE;
    else
        status = device->io_claim == NULL ? IM_OK : IM_ERR_BUSY;
    os_mutex_unlock(&device->lock);
    return status;
}

error_code_t im_msc_device_root_io_access_check(
    const im_msc_device_t *device)
{
    if (device == NULL)
        return IM_ERR_INVALID_PARAM;
    if (device->unregistering)
        return IM_ERR_NO_DEVICE;
    return device->io_claim == NULL ? IM_OK : IM_ERR_BUSY;
}

error_code_t im_msc_device_unregister_claim_begin(im_msc_device_t *device)
{
    error_code_t status = IM_OK;

    if (device == NULL)
        return IM_ERR_INVALID_PARAM;
    os_mutex_lock(&s_guard_registry_lock);
    os_mutex_lock(&device->lock);
    if (device->io_claim != NULL)
        status = IM_ERR_BUSY;
    else
        device->unregistering = true;
    os_mutex_unlock(&device->lock);
    os_mutex_unlock(&s_guard_registry_lock);
    return status;
}

void im_msc_io_claim_test_inflight_set(im_msc_io_claim_t *claim,
                                       uint32_t count)
{
    if (claim == NULL)
        return;
    os_mutex_lock(&claim->lock);
    claim->io_inflight = count;
    os_mutex_unlock(&claim->lock);
}

error_code_t im_msc_io_claim_test_suite_begin(void)
{
    error_code_t status = IM_OK;

    os_mutex_lock(&s_guard_registry_lock);
    if (s_test_suite_active || registry_has_claim_locked())
        status = IM_ERR_BUSY;
    else {
        s_test_suite_active = true;
        s_test_suite_owner = os_thread_get_current();
    }
    os_mutex_unlock(&s_guard_registry_lock);
    return status;
}

void im_msc_io_claim_test_suite_end(void)
{
    os_mutex_lock(&s_guard_registry_lock);
    s_test_suite_active = false;
    s_test_suite_owner = NULL;
    os_mutex_unlock(&s_guard_registry_lock);
}
