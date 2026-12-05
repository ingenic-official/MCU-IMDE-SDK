#include "im_gpio_i2c.h"

#include "hal_gpio.h"
#include "irqflags.h"
#include "im_time.h"

#define GPIO_I2C_DEFAULT_BITRATE_HZ          100000U
#define GPIO_I2C_DEFAULT_STRETCH_TIMEOUT_US  1000U
#define GPIO_I2C_RECOVERY_CLOCK_COUNT        9U
#define GPIO_I2C_INIT_MARGIN_US              1000U

typedef struct {
    uint64_t start_us;
    uint64_t timeout_us;
} gpio_i2c_deadline_t;

static bool gpio_i2c_same_pin(const im_gpio_i2c_t *bus)
{
    return (bus->scl_gpiox == bus->sda_gpiox) && (bus->scl_pin_mask == bus->sda_pin_mask);
}

static bool gpio_i2c_config_is_valid(const im_gpio_i2c_t *bus)
{
    return (bus != NULL) && hal_gpio_is_pin_valid(bus->scl_gpiox, bus->scl_pin_mask) &&
           hal_gpio_is_pin_valid(bus->sda_gpiox, bus->sda_pin_mask) &&
           !gpio_i2c_same_pin(bus) && (bus->bitrate_hz != 0U) &&
           (bus->bitrate_hz <= IM_GPIO_I2C_MAX_BITRATE_HZ) &&
           (bus->clock_stretch_timeout_us != 0U);
}

static error_code_t gpio_i2c_pins_are_requested(const im_gpio_i2c_t *bus)
{
    bool is_requested;
    error_code_t ret;

    ret = hal_gpio_is_pin_requested(bus->scl_gpiox,
                                    bus->scl_pin_mask,
                                    &is_requested);
    if (ret != IM_OK) {
        return ret;
    }
    if (!is_requested) {
        return IM_ERR_NOT_READY;
    }

    ret = hal_gpio_is_pin_requested(bus->sda_gpiox,
                                    bus->sda_pin_mask,
                                    &is_requested);
    if (ret != IM_OK) {
        return ret;
    }
    return is_requested ? IM_OK : IM_ERR_NOT_READY;
}

static bool gpio_i2c_message_is_valid(const im_gpio_i2c_msg_t *msg)
{
    if (msg == NULL) {
        return false;
    }

    if (msg->direction == IM_GPIO_I2C_DIRECTION_WRITE) {
        return (msg->data_len == 0U) || (msg->write_data != NULL);
    }
    if (msg->direction == IM_GPIO_I2C_DIRECTION_READ) {
        return (msg->data_len == 0U) || (msg->read_data != NULL);
    }

    return false;
}

static gpio_i2c_deadline_t gpio_i2c_make_deadline_us(uint64_t timeout_us)
{
    gpio_i2c_deadline_t deadline;

    deadline.start_us = sys_time_get_us();
    deadline.timeout_us = timeout_us;
    return deadline;
}

static bool gpio_i2c_deadline_expired(const gpio_i2c_deadline_t *deadline)
{
    return (sys_time_get_us() - deadline->start_us) >= deadline->timeout_us;
}

static error_code_t gpio_i2c_delay(const im_gpio_i2c_t *bus, const gpio_i2c_deadline_t *deadline)
{
    if (gpio_i2c_deadline_expired(deadline)) {
        return IM_ERR_TIMEOUT;
    }

    sys_time_delay_us(bus->half_period_us);
    return gpio_i2c_deadline_expired(deadline) ? IM_ERR_TIMEOUT : IM_OK;
}

static inline void gpio_i2c_release_line(gpio_regs_t *gpiox, uint32_t pin_mask)
{
    (void)hal_gpio_set_direction_input(gpiox, pin_mask);
}

static inline void gpio_i2c_drive_line_low(gpio_regs_t *gpiox, uint32_t pin_mask)
{
    (void)hal_gpio_set_direction_output(gpiox, pin_mask);
    (void)hal_gpio_write_pin(gpiox, pin_mask, HAL_GPIO_PIN_RESET);
}

static inline bool gpio_i2c_read_line(const gpio_regs_t *gpiox, uint32_t pin_mask)
{
    hal_gpio_pin_state_t pin_state = HAL_GPIO_PIN_RESET;

    (void)hal_gpio_read_pin(gpiox, pin_mask, &pin_state);
    return pin_state == HAL_GPIO_PIN_SET;
}

static inline void gpio_i2c_release_scl(const im_gpio_i2c_t *bus)
{
    gpio_i2c_release_line(bus->scl_gpiox, bus->scl_pin_mask);
}

static inline void gpio_i2c_drive_scl_low(const im_gpio_i2c_t *bus)
{
    gpio_i2c_drive_line_low(bus->scl_gpiox, bus->scl_pin_mask);
}

static inline bool gpio_i2c_read_scl(const im_gpio_i2c_t *bus)
{
    return gpio_i2c_read_line(bus->scl_gpiox, bus->scl_pin_mask);
}

static inline void gpio_i2c_release_sda(const im_gpio_i2c_t *bus)
{
    gpio_i2c_release_line(bus->sda_gpiox, bus->sda_pin_mask);
}

static inline void gpio_i2c_drive_sda_low(const im_gpio_i2c_t *bus)
{
    gpio_i2c_drive_line_low(bus->sda_gpiox, bus->sda_pin_mask);
}

static inline bool gpio_i2c_read_sda(const im_gpio_i2c_t *bus)
{
    return gpio_i2c_read_line(bus->sda_gpiox, bus->sda_pin_mask);
}

static void gpio_i2c_release_bus(const im_gpio_i2c_t *bus)
{
    gpio_i2c_release_sda(bus);
    gpio_i2c_release_scl(bus);
}

static error_code_t gpio_i2c_wait_scl_high(const im_gpio_i2c_t *bus,
                                           const gpio_i2c_deadline_t *deadline)
{
    uint64_t stretch_start_us;
    uint64_t now_us;

    stretch_start_us = sys_time_get_us();
    while (!gpio_i2c_read_scl(bus)) {
        now_us = sys_time_get_us();
        if (((now_us - deadline->start_us) >= deadline->timeout_us) ||
            ((now_us - stretch_start_us) >= (uint64_t)bus->clock_stretch_timeout_us)) {
            return IM_ERR_TIMEOUT;
        }
    }

    return IM_OK;
}

static error_code_t gpio_i2c_try_lock(im_gpio_i2c_t *bus)
{
    irq_flags_t flags;

    local_irq_save(flags);
    if (!bus->is_initialized) {
        local_irq_restore(flags);
        return IM_ERR_NOT_READY;
    }
    if (bus->is_busy) {
        local_irq_restore(flags);
        return IM_ERR_BUSY;
    }

    bus->is_busy = true;
    local_irq_restore(flags);
    return IM_OK;
}

static void gpio_i2c_unlock(im_gpio_i2c_t *bus)
{
    irq_flags_t flags;

    local_irq_save(flags);
    bus->is_busy = false;
    local_irq_restore(flags);
}

static error_code_t gpio_i2c_start(const im_gpio_i2c_t *bus, bool repeated,
                                   const gpio_i2c_deadline_t *deadline)
{
    error_code_t ret;

    gpio_i2c_release_sda(bus);
    if (repeated) {
        ret = gpio_i2c_delay(bus, deadline);
        if (ret != IM_OK) {
            return ret;
        }
    }

    gpio_i2c_release_scl(bus);
    ret = gpio_i2c_wait_scl_high(bus, deadline);
    if (ret != IM_OK) {
        return ret;
    }

    ret = gpio_i2c_delay(bus, deadline);
    if (ret != IM_OK) {
        return ret;
    }
    if (!gpio_i2c_read_sda(bus)) {
        return IM_ERR_BUSY;
    }

    gpio_i2c_drive_sda_low(bus);
    ret = gpio_i2c_delay(bus, deadline);
    if (ret != IM_OK) {
        return ret;
    }

    gpio_i2c_drive_scl_low(bus);
    return IM_OK;
}

static error_code_t gpio_i2c_stop(const im_gpio_i2c_t *bus, const gpio_i2c_deadline_t *deadline)
{
    error_code_t ret;

    gpio_i2c_drive_sda_low(bus);
    ret = gpio_i2c_delay(bus, deadline);
    if (ret != IM_OK) {
        return ret;
    }

    gpio_i2c_release_scl(bus);
    ret = gpio_i2c_wait_scl_high(bus, deadline);
    if (ret != IM_OK) {
        return ret;
    }

    ret = gpio_i2c_delay(bus, deadline);
    if (ret != IM_OK) {
        return ret;
    }
    gpio_i2c_release_sda(bus);
    ret = gpio_i2c_delay(bus, deadline);
    if (ret != IM_OK) {
        return ret;
    }

    return gpio_i2c_read_sda(bus) ? IM_OK : IM_ERR_BUSY;
}

static error_code_t gpio_i2c_write_bit(const im_gpio_i2c_t *bus, bool bit,
                                       bool check_arbitration,
                                       const gpio_i2c_deadline_t *deadline)
{
    error_code_t ret;

    if (bit) {
        gpio_i2c_release_sda(bus);
    } else {
        gpio_i2c_drive_sda_low(bus);
    }

    ret = gpio_i2c_delay(bus, deadline);
    if (ret != IM_OK) {
        return ret;
    }

    gpio_i2c_release_scl(bus);
    ret = gpio_i2c_wait_scl_high(bus, deadline);
    if (ret != IM_OK) {
        return ret;
    }

    ret = gpio_i2c_delay(bus, deadline);
    if (ret != IM_OK) {
        return ret;
    }

    if (bit && check_arbitration && !gpio_i2c_read_sda(bus)) {
        gpio_i2c_release_bus(bus);
        return IM_ERR_BUSY;
    }

    gpio_i2c_drive_scl_low(bus);
    return IM_OK;
}

static error_code_t gpio_i2c_read_bit(const im_gpio_i2c_t *bus, bool *bit_out,
                                      const gpio_i2c_deadline_t *deadline)
{
    error_code_t ret;

    gpio_i2c_release_sda(bus);
    ret = gpio_i2c_delay(bus, deadline);
    if (ret != IM_OK) {
        return ret;
    }

    gpio_i2c_release_scl(bus);
    ret = gpio_i2c_wait_scl_high(bus, deadline);
    if (ret != IM_OK) {
        return ret;
    }

    ret = gpio_i2c_delay(bus, deadline);
    if (ret != IM_OK) {
        return ret;
    }

    *bit_out = gpio_i2c_read_sda(bus);
    gpio_i2c_drive_scl_low(bus);
    return IM_OK;
}

static error_code_t gpio_i2c_write_byte(const im_gpio_i2c_t *bus, uint8_t data,
                                        const gpio_i2c_deadline_t *deadline)
{
    uint8_t mask;
    bool nack;
    error_code_t ret;

    for (mask = 0x80U; mask != 0U; mask >>= 1U) {
        ret = gpio_i2c_write_bit(bus, (data & mask) != 0U, true, deadline);
        if (ret != IM_OK) {
            return ret;
        }
    }

    ret = gpio_i2c_read_bit(bus, &nack, deadline);
    if (ret != IM_OK) {
        return ret;
    }

    return nack ? IM_ERR_NOT_FOUND : IM_OK;
}

static error_code_t gpio_i2c_read_byte(const im_gpio_i2c_t *bus, uint8_t *data_out, bool ack,
                                       const gpio_i2c_deadline_t *deadline)
{
    uint8_t data;
    uint32_t bit_index;
    bool bit;
    error_code_t ret;

    data = 0U;
    for (bit_index = 0U; bit_index < 8U; bit_index++) {
        ret = gpio_i2c_read_bit(bus, &bit, deadline);
        if (ret != IM_OK) {
            return ret;
        }
        data = (uint8_t)((data << 1U) | (bit ? 1U : 0U));
    }

    ret = gpio_i2c_write_bit(bus, !ack, false, deadline);
    if (ret != IM_OK) {
        return ret;
    }

    *data_out = data;
    return IM_OK;
}

static error_code_t gpio_i2c_transfer_message(const im_gpio_i2c_t *bus, uint8_t address,
                                              const im_gpio_i2c_msg_t *msg, bool repeated,
                                              const gpio_i2c_deadline_t *deadline)
{
    size_t index;
    uint8_t address_byte;
    error_code_t ret;

    ret = gpio_i2c_start(bus, repeated, deadline);
    if (ret != IM_OK) {
        return ret;
    }

    address_byte = (uint8_t)(address << 1U);
    if (msg->direction == IM_GPIO_I2C_DIRECTION_READ) {
        address_byte |= 1U;
    }

    ret = gpio_i2c_write_byte(bus, address_byte, deadline);
    if (ret != IM_OK) {
        return ret;
    }

    if (msg->direction == IM_GPIO_I2C_DIRECTION_WRITE) {
        for (index = 0U; index < msg->data_len; index++) {
            ret = gpio_i2c_write_byte(bus, msg->write_data[index], deadline);
            if (ret != IM_OK) {
                return ret;
            }
        }
    } else {
        for (index = 0U; index < msg->data_len; index++) {
            ret = gpio_i2c_read_byte(bus, &msg->read_data[index],
                                     (index + 1U) < msg->data_len, deadline);
            if (ret != IM_OK) {
                return ret;
            }
        }
    }

    return IM_OK;
}

static error_code_t gpio_i2c_recover_locked(const im_gpio_i2c_t *bus,
                                            const gpio_i2c_deadline_t *deadline)
{
    uint32_t clock_index;
    error_code_t ret;

    gpio_i2c_release_sda(bus);
    for (clock_index = 0U;
         (clock_index < GPIO_I2C_RECOVERY_CLOCK_COUNT) && !gpio_i2c_read_sda(bus);
         clock_index++) {
        gpio_i2c_drive_scl_low(bus);
        ret = gpio_i2c_delay(bus, deadline);
        if (ret != IM_OK) {
            gpio_i2c_release_bus(bus);
            return ret;
        }

        gpio_i2c_release_scl(bus);
        ret = gpio_i2c_wait_scl_high(bus, deadline);
        if (ret != IM_OK) {
            gpio_i2c_release_bus(bus);
            return ret;
        }

        ret = gpio_i2c_delay(bus, deadline);
        if (ret != IM_OK) {
            gpio_i2c_release_bus(bus);
            return ret;
        }
    }

    ret = gpio_i2c_stop(bus, deadline);
    if (ret != IM_OK) {
        gpio_i2c_release_bus(bus);
        return ret;
    }

    return (gpio_i2c_read_scl(bus) && gpio_i2c_read_sda(bus)) ? IM_OK : IM_ERR_BUSY;
}

void im_gpio_i2c_struct_init(im_gpio_i2c_t *bus)
{
    if (bus == NULL) {
        return;
    }

    bus->scl_gpiox = NULL;
    bus->scl_pin_mask = 0U;
    bus->sda_gpiox = NULL;
    bus->sda_pin_mask = 0U;
    bus->bitrate_hz = GPIO_I2C_DEFAULT_BITRATE_HZ;
    bus->clock_stretch_timeout_us = GPIO_I2C_DEFAULT_STRETCH_TIMEOUT_US;
    bus->half_period_us = 0U;
    bus->is_initialized = false;
    bus->is_busy = false;
}

error_code_t im_gpio_i2c_init(im_gpio_i2c_t *bus)
{
    gpio_i2c_deadline_t deadline;
    uint64_t recovery_timeout_us;
    error_code_t ret;

    if (!gpio_i2c_config_is_valid(bus)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (bus->is_initialized) {
        return IM_ERR_BUSY;
    }
    if (!sys_time_is_initialized()) {
        return IM_ERR_NOT_READY;
    }

    ret = gpio_i2c_pins_are_requested(bus);
    if (ret != IM_OK) {
        return ret;
    }

    bus->half_period_us = 0U;
    bus->is_busy = false;
    bus->half_period_us = (500000U + bus->bitrate_hz - 1U) / bus->bitrate_hz;

    gpio_i2c_release_bus(bus);
    recovery_timeout_us = (uint64_t)bus->clock_stretch_timeout_us +
                          ((uint64_t)bus->half_period_us * 64ULL) + GPIO_I2C_INIT_MARGIN_US;
    deadline = gpio_i2c_make_deadline_us(recovery_timeout_us);

    ret = gpio_i2c_wait_scl_high(bus, &deadline);
    if ((ret == IM_OK) && !gpio_i2c_read_sda(bus)) {
        ret = gpio_i2c_recover_locked(bus, &deadline);
    }
    if (ret != IM_OK) {
        bus->half_period_us = 0U;
        return ret;
    }

    bus->is_initialized = true;
    return IM_OK;
}

error_code_t im_gpio_i2c_deinit(im_gpio_i2c_t *bus)
{
    error_code_t ret;

    if (bus == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = gpio_i2c_try_lock(bus);
    if (ret != IM_OK) {
        return ret;
    }

    gpio_i2c_release_bus(bus);
    bus->is_initialized = false;
    bus->half_period_us = 0U;
    gpio_i2c_unlock(bus);
    return IM_OK;
}

error_code_t im_gpio_i2c_master_transfer(im_gpio_i2c_t *bus, uint8_t address,
                                         const im_gpio_i2c_msg_t *msgs, size_t msg_count,
                                         uint32_t timeout_ms)
{
    gpio_i2c_deadline_t deadline;
    size_t index;
    error_code_t stop_ret;
    error_code_t ret;

    if ((bus == NULL) || (address > IM_GPIO_I2C_ADDRESS_MAX) || (msgs == NULL) ||
        (msg_count == 0U) || (timeout_ms == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }
    for (index = 0U; index < msg_count; index++) {
        if (!gpio_i2c_message_is_valid(&msgs[index])) {
            return IM_ERR_INVALID_PARAM;
        }
    }

    ret = gpio_i2c_try_lock(bus);
    if (ret != IM_OK) {
        return ret;
    }

    deadline = gpio_i2c_make_deadline_us((uint64_t)timeout_ms * 1000ULL);
    for (index = 0U; index < msg_count; index++) {
        ret = gpio_i2c_transfer_message(bus, address, &msgs[index], index != 0U, &deadline);
        if (ret != IM_OK) {
            break;
        }
    }

    if ((ret == IM_OK) || (ret == IM_ERR_NOT_FOUND)) {
        stop_ret = gpio_i2c_stop(bus, &deadline);
        if (stop_ret != IM_OK) {
            gpio_i2c_release_bus(bus);
        }
        if (ret == IM_OK) {
            ret = stop_ret;
        }
    } else {
        gpio_i2c_release_bus(bus);
    }

    gpio_i2c_unlock(bus);
    return ret;
}

error_code_t im_gpio_i2c_master_probe(im_gpio_i2c_t *bus, uint8_t address,
                                      uint32_t timeout_ms)
{
    uint8_t probe_data;
    const im_gpio_i2c_msg_t msg = {
        .direction = IM_GPIO_I2C_DIRECTION_READ,
        .write_data = NULL,
        .read_data = &probe_data,
        .data_len = 1U,
    };

    return im_gpio_i2c_master_transfer(bus, address, &msg, 1U, timeout_ms);
}

error_code_t im_gpio_i2c_recover(im_gpio_i2c_t *bus, uint32_t timeout_ms)
{
    gpio_i2c_deadline_t deadline;
    error_code_t ret;

    if ((bus == NULL) || (timeout_ms == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = gpio_i2c_try_lock(bus);
    if (ret != IM_OK) {
        return ret;
    }

    deadline = gpio_i2c_make_deadline_us((uint64_t)timeout_ms * 1000ULL);
    ret = gpio_i2c_recover_locked(bus, &deadline);
    gpio_i2c_unlock(bus);
    return ret;
}
