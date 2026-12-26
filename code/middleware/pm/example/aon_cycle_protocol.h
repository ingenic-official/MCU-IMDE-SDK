/**
 * @file aon_cycle_protocol.h
 * @brief Single-slot command protocol shared by the V0 and V1 cycle images.
 */
#ifndef AON_CYCLE_PROTOCOL_H
#define AON_CYCLE_PROTOCOL_H

#include <stdbool.h>
#include <stdint.h>

#include "hal_aon.h"
#include "im_log.h"
#include "im_time.h"

typedef enum {
    AON_CYCLE_CMD_NONE = 0,
    AON_CYCLE_CMD_V1_IDLE = 1,
    AON_CYCLE_CMD_V1_LIGHT = 2,
    AON_CYCLE_CMD_V1_LIGHT_PD = 3,
    AON_CYCLE_CMD_V0_IDLE = 4,
    AON_CYCLE_CMD_V0_LIGHT_PD = 5,
    AON_CYCLE_CMD_V0_LIGHT = 6,
    AON_CYCLE_CMD_V0_RETENTION = 7,
    AON_CYCLE_CMD_V0_HIBERNATE = 8,
    AON_CYCLE_CMD_V0_DEEP = 9,
    AON_CYCLE_CMD_BOOT_SYNC = 0x10,
} aon_cycle_command_t;

#define AON_CYCLE_CMD_FREE         0x46520000U /* 'FR' in bits 31:16 */
#define AON_CYCLE_CMD_VALUE_MASK   0x0000FFFFU
#define AON_CYCLE_CMD_HIGH_MASK    0xFFFF0000U
#define AON_CYCLE_CMD_ACCEPTED_BIT 0x00000100U

/** Sequenced CCU request echoed by V0 in TO_HOST. */
#define AON_CYCLE_CCU_REQUEST_MAGIC 0x43430000U /* 'CC' */
#define AON_CYCLE_CCU_REQUEST_MASK  0xFFFF0000U
#define AON_CYCLE_CCU_SEQUENCE_MASK 0x0000FFFFU

static inline bool aon_cycle_ccu_is_request(uint32_t value)
{
    return (value & AON_CYCLE_CCU_REQUEST_MASK) ==
           AON_CYCLE_CCU_REQUEST_MAGIC;
}

static inline uint32_t aon_cycle_ccu_make_request(uint32_t sequence)
{
    return AON_CYCLE_CCU_REQUEST_MAGIC |
           (sequence & AON_CYCLE_CCU_SEQUENCE_MASK);
}

static inline bool aon_cycle_command_is_free(uint32_t value)
{
    return (value & AON_CYCLE_CMD_HIGH_MASK) == AON_CYCLE_CMD_FREE;
}

static inline const char *aon_cycle_command_mode_name(uint32_t value)
{
    uint32_t command = value & AON_CYCLE_CMD_VALUE_MASK &
                       ~AON_CYCLE_CMD_ACCEPTED_BIT;

    if (!aon_cycle_command_is_free(value) &&
        ((value & AON_CYCLE_CMD_HIGH_MASK) != 0U)) {
        return "invalid";
    }

    switch (command) {
    case AON_CYCLE_CMD_NONE: return "none";
    case AON_CYCLE_CMD_V1_IDLE: return "v1-idle";
    case AON_CYCLE_CMD_V1_LIGHT: return "v1-light";
    case AON_CYCLE_CMD_V1_LIGHT_PD: return "v1-light-pd";
    case AON_CYCLE_CMD_V0_IDLE: return "v0-idle";
    case AON_CYCLE_CMD_V0_LIGHT_PD: return "v0-light-pd";
    case AON_CYCLE_CMD_V0_LIGHT: return "v0-light";
    case AON_CYCLE_CMD_V0_RETENTION: return "v0-retention";
    case AON_CYCLE_CMD_V0_HIBERNATE: return "v0-hibernate";
    case AON_CYCLE_CMD_V0_DEEP: return "v0-deep";
    case AON_CYCLE_CMD_BOOT_SYNC: return "boot-sync";
    default: return "invalid";
    }
}

static inline const char *aon_cycle_command_state_name(uint32_t value)
{
    uint32_t command = value & AON_CYCLE_CMD_VALUE_MASK &
                       ~AON_CYCLE_CMD_ACCEPTED_BIT;

    if (value == AON_CYCLE_CMD_NONE) {
        return "UNINIT";
    }
    if (aon_cycle_command_is_free(value)) {
        return "FREE";
    }
    if ((value & AON_CYCLE_CMD_HIGH_MASK) != 0U) {
        return "INVALID";
    }
    if (!((command >= AON_CYCLE_CMD_V1_IDLE &&
           command <= AON_CYCLE_CMD_V0_DEEP) ||
          (command == AON_CYCLE_CMD_BOOT_SYNC))) {
        return "INVALID";
    }
    return (value & AON_CYCLE_CMD_ACCEPTED_BIT) != 0U ?
           "ACCEPTED" : "PENDING";
}

static inline uint32_t aon_cycle_protocol_read_command(void)
{
    uint32_t value = AON_CYCLE_CMD_NONE;

    (void)hal_aon_get_software_control(AON_CYCLE_COMMAND_REG, &value);
    return value;
}

static inline void aon_cycle_protocol_log_state(const char *label)
{
    uint32_t command = aon_cycle_protocol_read_command();

    IM_LOGI("%s: swc%u=0x%08lx (%s %s), flag=0x%08lx",
            label,
            (unsigned int)AON_CYCLE_COMMAND_REG,
            (unsigned long)command,
            aon_cycle_command_state_name(command),
            aon_cycle_command_mode_name(command),
            (unsigned long)hal_aon_get_flag());
}

static inline void aon_cycle_protocol_poll_delay(void)
{
    volatile uint32_t loops = 1000U;

    while (loops-- != 0U) {
        __asm__ volatile ("nop");
    }
}

static inline bool aon_cycle_protocol_wait_value(uint32_t expected,
                                                 const char *label)
{
    uint64_t next_alive_us = sys_time_get_us() +
                             ((uint64_t)AON_CYCLE_ALIVE_LOG_MS * 1000ULL);

    for (;;) {
        uint64_t now_us;

        if (aon_cycle_protocol_read_command() == expected) {
            return true;
        }
        now_us = sys_time_get_us();
        if (now_us >= next_alive_us) {
            aon_cycle_protocol_log_state(label);
            next_alive_us = now_us +
                            ((uint64_t)AON_CYCLE_ALIVE_LOG_MS * 1000ULL);
        }
        aon_cycle_protocol_poll_delay();
    }
}

static inline bool aon_cycle_protocol_wait_free(const char *label)
{
    uint64_t next_alive_us = sys_time_get_us() +
                             ((uint64_t)AON_CYCLE_ALIVE_LOG_MS * 1000ULL);

    for (;;) {
        uint64_t now_us;

        if (aon_cycle_command_is_free(aon_cycle_protocol_read_command())) {
            return true;
        }
        now_us = sys_time_get_us();
        if (now_us >= next_alive_us) {
            aon_cycle_protocol_log_state(label);
            next_alive_us = now_us +
                            ((uint64_t)AON_CYCLE_ALIVE_LOG_MS * 1000ULL);
        }
        aon_cycle_protocol_poll_delay();
    }
}

static inline bool aon_cycle_protocol_wait_accepted(
    aon_cycle_command_t command,
    const char *label)
{
    return aon_cycle_protocol_wait_value(
        (uint32_t)command | AON_CYCLE_CMD_ACCEPTED_BIT,
        label);
}

static inline bool aon_cycle_protocol_publish(aon_cycle_command_t command,
                                              const char *label)
{
    if (!aon_cycle_protocol_wait_free(label)) {
        return false;
    }
    (void)hal_aon_set_software_control(AON_CYCLE_COMMAND_REG,
                                       (uint32_t)command);
    __asm__ volatile ("fence iorw, iorw" ::: "memory");
    return aon_cycle_protocol_wait_accepted(command, label);
}

static inline bool aon_cycle_protocol_accept(aon_cycle_command_t command,
                                             const char *label)
{
    const uint32_t accepted = (uint32_t)command |
                              AON_CYCLE_CMD_ACCEPTED_BIT;

    if (!aon_cycle_protocol_wait_value((uint32_t)command, label)) {
        return false;
    }
    (void)hal_aon_set_software_control(AON_CYCLE_COMMAND_REG, accepted);
    __asm__ volatile ("fence iorw, iorw" ::: "memory");
    return true;
}

static inline void aon_cycle_protocol_release(void)
{
    uint32_t value = aon_cycle_protocol_read_command();

    (void)hal_aon_set_software_control(AON_CYCLE_COMMAND_REG,
                                       AON_CYCLE_CMD_FREE |
                                       (value & AON_CYCLE_CMD_VALUE_MASK));
    __asm__ volatile ("fence iorw, iorw" ::: "memory");
}

static inline void aon_cycle_protocol_initialize(void)
{
    (void)hal_aon_set_software_control(AON_CYCLE_COMMAND_REG,
                                       AON_CYCLE_CMD_FREE);
    __asm__ volatile ("fence iorw, iorw" ::: "memory");
}

static inline bool aon_cycle_protocol_wait_software(uint32_t reg,
                                                     uint32_t expected,
                                                     uint32_t expected_mode,
                                                     const char *label)
{
    uint64_t next_alive_us = sys_time_get_us() +
                             ((uint64_t)AON_CYCLE_ALIVE_LOG_MS * 1000ULL);

    for (;;) {
        uint32_t value = 0U;
        uint32_t flag = hal_aon_get_flag();
        uint64_t now_us;
        bool value_ok;

        value_ok = (hal_aon_get_software_control(reg, &value) == IM_OK) &&
                   (value == expected);
        if (value_ok && hal_aon_flag_is_mode(flag, expected_mode)) {
            return true;
        }
        now_us = sys_time_get_us();
        if (now_us >= next_alive_us) {
            aon_cycle_protocol_log_state(label);
            next_alive_us = now_us +
                            ((uint64_t)AON_CYCLE_ALIVE_LOG_MS * 1000ULL);
        }
        aon_cycle_protocol_poll_delay();
    }
}

static inline bool aon_cycle_protocol_wait_local_wfi(
    const volatile bool *condition,
    uint32_t expected_mode,
    const char *label)
{
    uint64_t next_alive_us = sys_time_get_us() +
                             ((uint64_t)AON_CYCLE_ALIVE_LOG_MS * 1000ULL);

    for (;;) {
        uint32_t flag = hal_aon_get_flag();
        uint64_t now_us;

        if (*condition && hal_aon_flag_is_mode(flag, expected_mode)) {
            return true;
        }
        now_us = sys_time_get_us();
        if (now_us >= next_alive_us) {
            aon_cycle_protocol_log_state(label);
            next_alive_us = now_us +
                            ((uint64_t)AON_CYCLE_ALIVE_LOG_MS * 1000ULL);
        }
        __asm__ volatile ("wfi" ::: "memory");
    }
}

#endif /* AON_CYCLE_PROTOCOL_H */
