/**
 * @file im_pm.c
 * @brief Cross-SoC power-management middleware implementation.
 */

#include "im_pm.h"

#include <stdbool.h>
#include <stdint.h>

#include "im_check.h"
#include "im_config.h"
#if defined(CONFIG_BUILD_CORE_V1)
#include "im_cache.h"
#endif
#include "os/mutex.h"

#define IM_PM_MAX_CLIENTS        16U
#define IM_PM_RESUME_MAGIC       0x504D5243U /* 'PMRC' */
#define IM_PM_RESUME_VERSION     4U
#define IM_PM_VALID_CLIENT_MODES \
    ((IM_PM_MODE_MASK(IM_PM_MODE_COUNT) - 1U) & \
     ~IM_PM_MODE_MASK(IM_PM_MODE_ACTIVE))

typedef enum {
    IM_PM_RECORD_INVALID = 0,
    IM_PM_RECORD_ARMED,
    IM_PM_RECORD_SLEEPING,
    IM_PM_RECORD_RESUMING,
} im_pm_record_phase_t;

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t mode;
    uint32_t sequence;
    uint32_t client_count;
    uint32_t suspended_mask;
    uint32_t wake_source;
    uint32_t phase;
    uint32_t owner;
    uint32_t crc;
} im_pm_resume_record_t;

#if defined(CONFIG_BUILD_CORE_V1)
#define IM_PM_LOCAL_OWNER  1U
#elif defined(CONFIG_BUILD_CORE_V0)
#define IM_PM_LOCAL_OWNER  2U
#else
#define IM_PM_LOCAL_OWNER  0U
#endif

static im_pm_config_t s_config;
static im_pm_capabilities_t s_capabilities;
static im_pm_state_t s_state = IM_PM_STATE_RESET;
static im_pm_mode_t s_mode = IM_PM_MODE_ACTIVE;
static hal_pm_request_config_t s_request_config;
static error_code_t s_fault = IM_OK;
static uint32_t s_sequence;
static uint32_t s_prepared_mask;
static uint32_t s_suspended_mask;
static const im_pm_client_t *s_suspend_stack[IM_PM_MAX_CLIENTS];
static error_code_t s_resume_status[IM_PM_MAX_CLIENTS];
static uint32_t s_suspend_depth;
static DEFINE_MUTEX_RECURSIVE(s_pm_lock);
/* Keep transaction metadata in the current core's retention-safe NOLOAD
 * region. The V0 and V1 linker scripts provide separate storage. */
__attribute__((section(".pm_ctx"), used))
static im_pm_resume_record_t s_resume_record;

static uint32_t im_pm_mode_mask(im_pm_mode_t mode)
{
    return (mode < IM_PM_MODE_COUNT) ? IM_PM_MODE_MASK(mode) : 0U;
}

static uint32_t im_pm_resume_crc(const im_pm_resume_record_t *record)
{
    uint32_t crc = 0U;
    const uint32_t *words = (const uint32_t *)record;
    uint32_t index;

    for (index = 0U; index < (sizeof(*record) / sizeof(uint32_t)) - 1U; index++) {
        crc ^= words[index] + 0x9E3779B9U + (crc << 6) + (crc >> 2);
    }

    return crc;
}

static void im_pm_resume_record_sync(void)
{
#if defined(CONFIG_BUILD_CORE_V1)
    sys_cache_data_clean_all();
#else
    __asm__ volatile ("fence rw, rw" ::: "memory");
#endif
}

static bool im_pm_resume_record_is_valid(void)
{
    return (s_resume_record.magic == IM_PM_RESUME_MAGIC) &&
           (s_resume_record.version == IM_PM_RESUME_VERSION) &&
           (s_resume_record.mode > (uint32_t)IM_PM_MODE_ACTIVE) &&
           (s_resume_record.mode < (uint32_t)IM_PM_MODE_COUNT) &&
           (s_resume_record.client_count <= IM_PM_MAX_CLIENTS) &&
           (s_resume_record.wake_source < (uint32_t)HAL_PM_WAKE_COUNT) &&
           (s_resume_record.phase == (uint32_t)IM_PM_RECORD_SLEEPING) &&
           (s_resume_record.owner == 1U || s_resume_record.owner == 2U) &&
           (s_resume_record.crc == im_pm_resume_crc(&s_resume_record));
}

static void im_pm_resume_record_commit(im_pm_record_phase_t phase)
{
    s_resume_record.phase = (uint32_t)phase;
    s_resume_record.crc = im_pm_resume_crc(&s_resume_record);
    im_pm_resume_record_sync();
}

static void im_pm_resume_record_invalidate(void)
{
    s_resume_record.magic = 0U;
    s_resume_record.phase = (uint32_t)IM_PM_RECORD_INVALID;
    s_resume_record.crc = 0U;
    im_pm_resume_record_sync();
}

static error_code_t im_pm_call_prepare(const im_pm_client_t *client)
{
    if ((client == NULL) || (client->ops == NULL) || (client->ops->prepare == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    return client->ops->prepare(client->context, s_mode);
}

static error_code_t im_pm_call_suspend(const im_pm_client_t *client)
{
    if ((client == NULL) || (client->ops == NULL) || (client->ops->suspend == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    return client->ops->suspend(client->context, s_mode);
}

static void im_pm_call_complete(const im_pm_client_t *client, error_code_t status)
{
    if ((client != NULL) && (client->ops != NULL) && (client->ops->complete != NULL)) {
        client->ops->complete(client->context, s_mode, status);
    }
}

static error_code_t im_pm_call_resume_early(const im_pm_client_t *client)
{
    if ((client != NULL) && (client->ops != NULL) &&
        (client->ops->resume_early != NULL)) {
        return client->ops->resume_early(client->context, s_mode);
    }

    return IM_OK;
}

static error_code_t im_pm_call_resume(const im_pm_client_t *client)
{
    if ((client != NULL) && (client->ops != NULL) && (client->ops->resume != NULL)) {
        return client->ops->resume(client->context, s_mode);
    }

    return IM_OK;
}

static void im_pm_rollback_prepared(void)
{
    const im_pm_client_t *client = s_config.suspend_list;
    uint32_t index = 0U;

    while ((client != NULL) && (index < s_config.client_count)) {
        if ((s_prepared_mask & (1U << index)) != 0U) {
            s_prepared_mask &= ~(1U << index);
            im_pm_call_complete(client, s_fault);
        }
        client = client->next;
        index++;
    }

    s_prepared_mask = 0U;
}

static void im_pm_complete_client(const im_pm_client_t *client,
                                  error_code_t status)
{
    const im_pm_client_t *current = s_config.suspend_list;
    uint32_t index;

    for (index = 0U; (current != NULL) && (index < s_config.client_count);
         index++, current = current->next) {
        if (current == client) {
            if ((s_prepared_mask & (1U << index)) != 0U) {
                s_prepared_mask &= ~(1U << index);
                im_pm_call_complete(client, status);
            }
            return;
        }
    }
}

static error_code_t im_pm_resume_clients(error_code_t transaction_status)
{
    error_code_t first_error = IM_OK;
    uint32_t depth;

    for (depth = s_suspend_depth; depth > 0U; depth--) {
        error_code_t client_status;

        client_status = im_pm_call_resume_early(s_suspend_stack[depth - 1U]);
        s_resume_status[depth - 1U] = client_status;
        if ((client_status != IM_OK) && (first_error == IM_OK)) {
            first_error = client_status;
        }
    }

    while (s_suspend_depth > 0U) {
        const im_pm_client_t *client = s_suspend_stack[--s_suspend_depth];
        error_code_t client_status = s_resume_status[s_suspend_depth];

        if (client_status == IM_OK) {
            client_status = im_pm_call_resume(client);
        }
        if ((client_status != IM_OK) && (first_error == IM_OK)) {
            first_error = client_status;
        }
        im_pm_complete_client(client, (client_status != IM_OK) ?
                              client_status : transaction_status);
    }

    s_suspended_mask = 0U;
    if (first_error != IM_OK) {
        return first_error;
    }
    return IM_OK;
}

static error_code_t im_pm_enter_mode(im_pm_mode_t mode,
                                     const hal_pm_request_config_t *cfg)
{
    return hal_pm_enter_mode((int)mode, cfg);
}

static error_code_t im_pm_exit_mode(im_pm_mode_t mode,
                                    const hal_pm_request_config_t *cfg)
{
    return hal_pm_exit_mode((int)mode, cfg);
}

void im_pm_config_default(im_pm_config_t *config)
{
    IM_PARAM_CHECK_RETURN_VOID(config != NULL);

    config->suspend_list = NULL;
    config->client_count = 0U;
    config->resume_from_retained_record = false;
}

error_code_t im_pm_init(const im_pm_config_t *config)
{
    error_code_t ret;
    hal_pm_capabilities_t hal_capabilities;
    const im_pm_client_t *client;
    uint32_t count;
    uint32_t valid_client_mask;
    bool retained_record_valid;
    bool resume_pending;

    IM_PARAM_CHECK(config != NULL);
    IM_PARAM_CHECK(config->client_count <= IM_PM_MAX_CLIENTS);
    IM_PARAM_CHECK((config->client_count == 0U) ==
                   (config->suspend_list == NULL));

    client = config->suspend_list;
    for (count = 0U; count < config->client_count; count++) {
        IM_PARAM_CHECK(client != NULL);
        IM_PARAM_CHECK(client->name != NULL);
        IM_PARAM_CHECK(client->ops != NULL);
        IM_PARAM_CHECK(client->ops->prepare != NULL);
        IM_PARAM_CHECK(client->ops->suspend != NULL);
        IM_PARAM_CHECK((client->supported_mode_mask &
                        ~IM_PM_VALID_CLIENT_MODES) == 0U);
        client = client->next;
    }
    IM_PARAM_CHECK(client == NULL);

    os_mutex_lock(&s_pm_lock);
    if ((s_state != IM_PM_STATE_RESET) && (s_state != IM_PM_STATE_READY)) {
        os_mutex_unlock(&s_pm_lock);
        return IM_ERR_BUSY;
    }

    s_config = *config;
    s_state = IM_PM_STATE_RESET;
    ret = hal_pm_init();
    if (ret != IM_OK) {
        s_fault = ret;
        s_state = IM_PM_STATE_FAULT;
        os_mutex_unlock(&s_pm_lock);
        return ret;
    }

    ret = hal_pm_get_capabilities(&hal_capabilities);
    if (ret != IM_OK) {
        s_fault = ret;
        s_state = IM_PM_STATE_FAULT;
        os_mutex_unlock(&s_pm_lock);
        return ret;
    }
    s_capabilities.supported_mode_mask = hal_capabilities.supported_mode_mask;
    s_capabilities.power_off_supported = hal_capabilities.power_off_supported;

    retained_record_valid = im_pm_resume_record_is_valid();
    resume_pending = config->resume_from_retained_record &&
                     retained_record_valid &&
                     (s_resume_record.owner == IM_PM_LOCAL_OWNER);
    valid_client_mask = (config->client_count == 0U) ? 0U :
                        ((1U << config->client_count) - 1U);
    resume_pending = resume_pending &&
                     (s_resume_record.client_count == config->client_count) &&
                     ((s_resume_record.suspended_mask & ~valid_client_mask) == 0U);
    if (resume_pending) {
        if ((s_resume_record.mode == (uint32_t)IM_PM_MODE_POWER_OFF) ?
            !s_capabilities.power_off_supported :
            ((s_capabilities.supported_mode_mask &
              im_pm_mode_mask((im_pm_mode_t)s_resume_record.mode)) == 0U)) {
            /* A retained transaction from a different image/capability set
             * must never strand the middleware in SLEEPING. */
            resume_pending = false;
        }
    }

    if (config->resume_from_retained_record && !resume_pending) {
        im_pm_resume_record_invalidate();
        s_fault = IM_ERR_IO;
        s_state = IM_PM_STATE_FAULT;
        os_mutex_unlock(&s_pm_lock);
        return IM_ERR_IO;
    }

    s_prepared_mask = resume_pending ? s_resume_record.suspended_mask : 0U;
    s_suspended_mask = resume_pending ? s_resume_record.suspended_mask : 0U;
    s_suspend_depth = 0U;
    s_sequence = resume_pending ? s_resume_record.sequence : 0U;
    s_mode = resume_pending ? (im_pm_mode_t)s_resume_record.mode : IM_PM_MODE_ACTIVE;
    s_request_config.wake_source = resume_pending ?
        (hal_pm_wake_source_t)s_resume_record.wake_source : HAL_PM_WAKE_NONE;

    if (!resume_pending &&
        (!retained_record_valid ||
         (s_resume_record.owner == IM_PM_LOCAL_OWNER))) {
        im_pm_resume_record_invalidate();
    } else {
        client = s_config.suspend_list;
        for (count = 0U; count < s_config.client_count; count++) {
            if ((s_suspended_mask & (1U << count)) != 0U) {
                s_suspend_stack[s_suspend_depth++] = client;
            }
            client = client->next;
        }
    }

    s_fault = IM_OK;
    s_state = resume_pending ? IM_PM_STATE_SLEEPING : IM_PM_STATE_READY;
    os_mutex_unlock(&s_pm_lock);
    return IM_OK;
}

error_code_t im_pm_deinit(void)
{
    error_code_t ret;

    os_mutex_lock(&s_pm_lock);
    if (s_state != IM_PM_STATE_READY) {
        os_mutex_unlock(&s_pm_lock);
        return IM_ERR_BUSY;
    }

    ret = hal_pm_deinit();
    if (ret == IM_OK) {
        s_mode = IM_PM_MODE_ACTIVE;
        s_fault = IM_OK;
        s_state = IM_PM_STATE_RESET;
    } else {
        s_fault = ret;
        s_state = IM_PM_STATE_FAULT;
    }
    os_mutex_unlock(&s_pm_lock);
    return ret;
}

error_code_t im_pm_request(im_pm_mode_t mode,
                           const hal_pm_request_config_t *request_config)
{
    error_code_t ret;
    error_code_t cleanup_ret;
    error_code_t resume_ret;
    const im_pm_client_t *client;
    uint32_t index = 0U;

    IM_PARAM_CHECK((mode > IM_PM_MODE_ACTIVE) &&
                   (mode < IM_PM_MODE_COUNT));
    IM_PARAM_CHECK((request_config == NULL) ||
                   (request_config->wake_source < HAL_PM_WAKE_COUNT));
    IM_PARAM_CHECK((request_config == NULL) ||
                   (request_config->wake_source != HAL_PM_WAKE_V1_TIMER) ||
                   (mode == IM_PM_MODE_IDLE));

    os_mutex_lock(&s_pm_lock);

    if (s_state != IM_PM_STATE_READY) {
        ret = IM_ERR_BUSY;
        goto out;
    }

    if (mode == IM_PM_MODE_POWER_OFF) {
        if (!s_capabilities.power_off_supported) {
            ret = IM_ERR_UNSUPPORTED;
            goto out;
        }
    } else if ((s_capabilities.supported_mode_mask & im_pm_mode_mask(mode)) == 0U) {
        ret = IM_ERR_UNSUPPORTED;
        goto out;
    }

    s_mode = mode;
    s_sequence++;
    s_fault = IM_OK;
    s_prepared_mask = 0U;
    s_suspended_mask = 0U;
    s_suspend_depth = 0U;
    if (request_config != NULL) {
        s_request_config = *request_config;
    } else {
        s_request_config.wake_source = HAL_PM_WAKE_NONE;
    }

    s_state = IM_PM_STATE_PREPARING;
    client = s_config.suspend_list;
    for (index = 0U; index < s_config.client_count; index++, client = client->next) {
        if ((client->supported_mode_mask & im_pm_mode_mask(mode)) == 0U) {
            continue;
        }
        ret = im_pm_call_prepare(client);
        if (ret != IM_OK) {
            s_fault = ret;
            im_pm_rollback_prepared();
            s_mode = IM_PM_MODE_ACTIVE;
            s_state = IM_PM_STATE_READY;
            goto out;
        }
        s_prepared_mask |= (1U << index);
    }

    s_state = IM_PM_STATE_SUSPENDING;
    client = s_config.suspend_list;
    for (index = 0U; index < s_config.client_count; index++, client = client->next) {
        if ((s_prepared_mask & (1U << index)) == 0U) {
            continue;
        }
        ret = im_pm_call_suspend(client);
        if (ret != IM_OK) {
            s_fault = ret;
            resume_ret = im_pm_resume_clients(ret);
            im_pm_rollback_prepared();
            s_mode = IM_PM_MODE_ACTIVE;
            if (resume_ret != IM_OK) {
                s_fault = resume_ret;
                s_state = IM_PM_STATE_FAULT;
                ret = resume_ret;
            } else {
                s_state = IM_PM_STATE_READY;
            }
            goto out;
        }
        s_suspend_stack[s_suspend_depth++] = client;
        s_suspended_mask |= (1U << index);
    }

    s_resume_record.magic = IM_PM_RESUME_MAGIC;
    s_resume_record.version = IM_PM_RESUME_VERSION;
    s_resume_record.mode = (uint32_t)mode;
    s_resume_record.sequence = s_sequence;
    s_resume_record.client_count = s_config.client_count;
    s_resume_record.suspended_mask = s_suspended_mask;
    s_resume_record.wake_source = (uint32_t)s_request_config.wake_source;
    s_resume_record.owner = IM_PM_LOCAL_OWNER;
    im_pm_resume_record_commit(IM_PM_RECORD_ARMED);

    s_state = IM_PM_STATE_ARMED;
    ret = im_pm_enter_mode(mode, &s_request_config);
    if (ret != IM_OK) {
        s_fault = ret;
        cleanup_ret = im_pm_exit_mode(mode, &s_request_config);
        if (cleanup_ret != IM_OK) {
            s_fault = cleanup_ret;
            s_state = IM_PM_STATE_FAULT;
            ret = cleanup_ret;
            goto out;
        }
        resume_ret = im_pm_resume_clients(ret);
        im_pm_rollback_prepared();
        im_pm_resume_record_invalidate();
        s_mode = IM_PM_MODE_ACTIVE;
        if (resume_ret != IM_OK) {
            s_fault = resume_ret;
            s_state = IM_PM_STATE_FAULT;
            ret = resume_ret;
        } else {
            s_state = IM_PM_STATE_READY;
        }
        goto out;
    }

    im_pm_resume_record_commit(IM_PM_RECORD_SLEEPING);
    s_state = IM_PM_STATE_ENTERING;
    s_state = IM_PM_STATE_SLEEPING;
    ret = IM_OK;

out:
    os_mutex_unlock(&s_pm_lock);
    return ret;
}

error_code_t im_pm_resume(void)
{
    error_code_t ret;
    uint32_t valid_client_mask;

    os_mutex_lock(&s_pm_lock);

    if (s_state != IM_PM_STATE_SLEEPING) {
        ret = IM_ERR_BUSY;
        goto out;
    }

    valid_client_mask = (s_config.client_count == 0U) ? 0U :
                        ((1U << s_config.client_count) - 1U);
    if (!im_pm_resume_record_is_valid() ||
        (s_resume_record.owner != IM_PM_LOCAL_OWNER) ||
        (s_resume_record.client_count != s_config.client_count) ||
        ((s_resume_record.suspended_mask & ~valid_client_mask) != 0U) ||
        (s_resume_record.mode != (uint32_t)s_mode) ||
        (s_resume_record.sequence != s_sequence)) {
        im_pm_resume_record_invalidate();
        s_fault = IM_ERR_IO;
        s_state = IM_PM_STATE_FAULT;
        ret = IM_ERR_IO;
        goto out;
    }

    s_state = IM_PM_STATE_WAKING;
    ret = im_pm_exit_mode(s_mode, &s_request_config);
    if (ret != IM_OK) {
        im_pm_resume_record_invalidate();
        s_fault = ret;
        s_state = IM_PM_STATE_FAULT;
        goto out;
    }

    im_pm_resume_record_commit(IM_PM_RECORD_RESUMING);
    s_state = IM_PM_STATE_RESUMING;
    ret = im_pm_resume_clients(IM_OK);
    im_pm_rollback_prepared();
    if (ret != IM_OK) {
        im_pm_resume_record_invalidate();
        s_fault = ret;
        s_state = IM_PM_STATE_FAULT;
        goto out;
    }

    im_pm_resume_record_invalidate();
    s_mode = IM_PM_MODE_ACTIVE;
    s_fault = IM_OK;
    s_state = IM_PM_STATE_READY;

out:
    os_mutex_unlock(&s_pm_lock);
    return ret;
}

error_code_t im_pm_get_status(im_pm_status_t *status_out)
{
    IM_PARAM_CHECK(status_out != NULL);

    os_mutex_lock(&s_pm_lock);
    status_out->state = s_state;
    status_out->mode = s_mode;
    status_out->fault = s_fault;
    os_mutex_unlock(&s_pm_lock);
    return IM_OK;
}

error_code_t im_pm_get_capabilities(im_pm_capabilities_t *capabilities_out)
{
    IM_PARAM_CHECK(capabilities_out != NULL);

    os_mutex_lock(&s_pm_lock);
    *capabilities_out = s_capabilities;
    os_mutex_unlock(&s_pm_lock);
    return IM_OK;
}
