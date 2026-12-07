/**
 * @file im_pm.h
 * @brief Cross-SoC power-management middleware public API.
 */
#ifndef IM_PM_H
#define IM_PM_H

#include <stdbool.h>
#include <stdint.h>

#include "hal_pm.h"
#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    /** Normal run state; not a requestable low-power target. */
    IM_PM_MODE_ACTIVE = 0,
    /** Stop only the V1 CPU clock; any V1-routable interrupt may wake it. */
    IM_PM_MODE_IDLE = 1,
    /** Stop HP clocks while retaining power; LP/AON remains clocked. */
    IM_PM_MODE_LIGHT_NOR = 2,
    /** Power down CPU_V1/TNPU and stop HP clocks; V1 is the sole owner. */
    IM_PM_MODE_LIGHT_PD = 3,
    /** Power down HP while retaining PSRAM data and the V1 resume context. */
    IM_PM_MODE_RETENTION = 4,
    /** Power down HP without preserving the V1 execution context. */
    IM_PM_MODE_DEEP_SLEEP = 5,
    /** DEEP_SLEEP plus LP clock gating, leaving the AON state machine. */
    IM_PM_MODE_HIBERNATE = 6,
    /** Board/PMIC power-off target; not implemented by G32S10 PM HAL. */
    IM_PM_MODE_POWER_OFF = 7,
    /** Number of mode values; not a valid mode. */
    IM_PM_MODE_COUNT = 0xFF,
} im_pm_mode_t;

/** Convert a valid im_pm_mode_t value to its capability/client bit. */
#define IM_PM_MODE_MASK(mode) (1UL << (uint32_t)(mode))

/** PM transaction state exposed for status and diagnostics. */
typedef enum {
    /** Middleware has not been initialized. */
    IM_PM_STATE_RESET = 0,
    /** Middleware accepts a new request. */
    IM_PM_STATE_READY,
    /** Device prepare callbacks are running. */
    IM_PM_STATE_PREPARING,
    /** Device suspend callbacks are running. */
    IM_PM_STATE_SUSPENDING,
    /** Retained transaction record is committed before HAL entry. */
    IM_PM_STATE_ARMED,
    /** HAL entry completed and the sleep transaction is being published. */
    IM_PM_STATE_ENTERING,
    /** Hardware is asleep or is waiting for the platform wake path. */
    IM_PM_STATE_SLEEPING,
    /** HAL exit sequencing is running. */
    IM_PM_STATE_WAKING,
    /** Device resume callbacks are running. */
    IM_PM_STATE_RESUMING,
    /** A non-recoverable transaction error was detected. */
    IM_PM_STATE_FAULT,
} im_pm_state_t;

/** Capabilities reported by the PM middleware. */
typedef struct {
    /** OR-ed IM_PM_MODE_MASK() values supported by the current core. */
    uint32_t supported_mode_mask;
    /** true only when a board/PMIC power-off implementation is available. */
    bool power_off_supported;
} im_pm_capabilities_t;

/** Current PM state and last transaction error. */
typedef struct {
    /** Current transaction state. */
    im_pm_state_t state;
    /** Current target mode, or IM_PM_MODE_ACTIVE while idle. */
    im_pm_mode_t mode;
    /** Last transaction error, or IM_OK when no fault is active. */
    error_code_t fault;
} im_pm_status_t;

/**
 * @brief PM callbacks implemented by a device client.
 *
 * Clients are prepared and suspended in list order. Successfully suspended
 * clients are resumed in reverse order. prepare and suspend are mandatory;
 * resume_early, resume, and complete are optional.
 */
typedef struct {
    /** Check readiness and stop accepting new work without losing state. */
    error_code_t (*prepare)(void *context, im_pm_mode_t mode);
    /** Quiesce hardware and save client state. */
    error_code_t (*suspend)(void *context, im_pm_mode_t mode);
    /** Restore dependencies required before the normal resume callback. */
    error_code_t (*resume_early)(void *context, im_pm_mode_t mode);
    /** Restore normal client operation. */
    error_code_t (*resume)(void *context, im_pm_mode_t mode);
    /** Finish prepare bookkeeping after success or rollback. */
    void (*complete)(void *context, im_pm_mode_t mode, error_code_t status);
} im_pm_device_ops_t;

/** Statically allocated node in the ordered PM client list. */
typedef struct im_pm_client {
    /** Non-null diagnostic name. */
    const char *name;
    /** Non-null callback table. */
    const im_pm_device_ops_t *ops;
    /** Opaque pointer passed to every callback. */
    void *context;
    /** Modes handled by this client, expressed with IM_PM_MODE_MASK(). */
    uint32_t supported_mode_mask;
    /** Next client in consumer-to-provider suspend order. */
    const struct im_pm_client *next;
} im_pm_client_t;

/** Initialization configuration for im_pm_init(). */
typedef struct {
    /** Head of a static client list, or NULL when client_count is zero. */
    const im_pm_client_t *suspend_list;
    /** Exact list length; the G32S10 implementation accepts at most 16. */
    uint32_t client_count;
    /** Resume only a transaction explicitly identified by the wake path. */
    bool resume_from_retained_record;
} im_pm_config_t;

/**
 * @brief Fill a PM configuration with default values.
 * @param config Configuration object to initialize.
 */
void im_pm_config_default(im_pm_config_t *config);

/**
 * @brief Initialize PM middleware and validate its static client list.
 * @param config Initialization configuration that remains logically valid
 *               until im_pm_deinit(); list nodes and callback tables must
 *               remain allocated for that lifetime.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for an invalid list,
 *         IM_ERR_BUSY during another transaction, IM_ERR_IO for an invalid
 *         explicitly requested retained transaction, or a HAL error.
 */
error_code_t im_pm_init(const im_pm_config_t *config);

/**
 * @brief Deinitialize PM middleware while it is READY.
 * @return IM_OK on success, IM_ERR_BUSY outside READY, or a HAL error.
 */
error_code_t im_pm_deinit(void);

/**
 * @brief Prepare clients and program a supported low-power mode.
 * @param mode Low-power target; ACTIVE and COUNT are invalid requests.
 * @param request_config Optional wake-source metadata. The caller owns actual
 *                       wake-source configuration and pending-bit cleanup.
 * @return IM_OK when the transaction reaches SLEEPING, IM_ERR_INVALID_PARAM
 *         for invalid arguments, IM_ERR_BUSY unless state is READY,
 *         IM_ERR_UNSUPPORTED for a mode unavailable on the current core, or
 *         an error from a client/HAL callback.
 * @note A V1 timer wake hint is valid only for IDLE. LIGHT-PD requires a V1
 *       CPU-context save; V1 may own the transaction or V0 may own the AON
 *       hardware sequence after receiving the V1 save acknowledgement.
 */
error_code_t im_pm_request(im_pm_mode_t mode,
                           const hal_pm_request_config_t *request_config);

/**
 * @brief Finish the current sleeping transaction after hardware wake-up.
 * @return IM_OK on success, IM_ERR_BUSY when no transaction is sleeping,
 *         IM_ERR_IO when retained metadata is invalid, or a HAL/client error.
 * @note Call this exactly once from the mode-specific wake/resume path.
 */
error_code_t im_pm_resume(void);

/**
 * @brief Read a consistent snapshot of PM transaction status.
 * @param status_out Destination for the status snapshot.
 * @return IM_OK on success or IM_ERR_INVALID_PARAM for a null output pointer.
 */
error_code_t im_pm_get_status(im_pm_status_t *status_out);

/**
 * @brief Read the capability snapshot captured during initialization.
 * @param capabilities_out Destination for the capability snapshot.
 * @return IM_OK on success or IM_ERR_INVALID_PARAM for a null output pointer.
 */
error_code_t im_pm_get_capabilities(im_pm_capabilities_t *capabilities_out);

#ifdef __cplusplus
}
#endif

#endif /* IM_PM_H */
