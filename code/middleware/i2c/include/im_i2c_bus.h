/**
 * @file im_i2c_bus.h
 * @brief I2C backend registration API for BSP and driver layers.
 */
#ifndef IM_I2C_BUS_H
#define IM_I2C_BUS_H

#include <stdbool.h>

#include "im_i2c_dev.h"
#include "lib/im_list.h"
#include "os/mutex.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief I2C backend bus object. */
typedef struct im_i2c_bus im_i2c_bus_t;

typedef error_code_t (*im_i2c_bus_init_fn)(void *context);
typedef error_code_t (*im_i2c_bus_deinit_fn)(void *context);
typedef error_code_t (*im_i2c_bus_transfer_fn)(void *context,
                                               uint8_t address,
                                               const im_i2c_msg_t *msgs,
                                               size_t msg_count,
                                               uint32_t timeout_ms);
typedef error_code_t (*im_i2c_bus_probe_fn)(void *context,
                                            uint8_t address,
                                            uint32_t timeout_ms);

/** @brief Operations supplied by one hardware or GPIO I2C backend. */
typedef struct {
    im_i2c_bus_init_fn init;
    im_i2c_bus_deinit_fn deinit;
    im_i2c_bus_transfer_fn transfer;
    im_i2c_bus_probe_fn probe;
} im_i2c_bus_ops_t;

/** @brief Backend bus registration state. */
struct im_i2c_bus {
    uint8_t bus_id;
    const char *name;
    const im_i2c_bus_ops_t *ops;
    void *context;
    bool is_registered;
    struct mutex lock;
    struct list_head devices;
    struct list_head link;
};

/**
 * @brief Register and initialize one I2C backend bus.
 * @param bus Caller-owned backend bus object.
 * @param bus_id Unique bus identifier.
 * @param name Persistent descriptive bus name.
 * @param ops Backend operations. Every callback must be provided.
 * @param context Backend context retained for the lifetime of the bus.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_i2c_bus_register(im_i2c_bus_t *bus,
                                 uint8_t bus_id,
                                 const char *name,
                                 const im_i2c_bus_ops_t *ops,
                                 void *context);

/**
 * @brief Deinitialize and remove one registered I2C backend bus.
 * @param bus Registered backend bus.
 * @return IM_OK on success, IM_ERR_BUSY while registered devices still use the
 *         bus, otherwise an error code.
 */
error_code_t im_i2c_bus_unregister(im_i2c_bus_t *bus);

#ifdef __cplusplus
}
#endif

#endif /* IM_I2C_BUS_H */
