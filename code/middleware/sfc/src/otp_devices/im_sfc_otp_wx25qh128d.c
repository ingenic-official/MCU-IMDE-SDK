#include "im_config.h"
#include "im_sfc_otp.h"

#if defined(CONFIG_MIDDLEWARE_SFC_NOR)

#include "im_sfc_nor.h"
#include "im_sfc_device.h"

#include "im_time.h"
#include "os/os.h"

#define WX25QH128D_JEDEC_ID             (0x204018U)
#define WX25QH128D_OTP_REGION_COUNT     (3U)
#define WX25QH128D_OTP_REGION_SIZE      (1024U)
#define WX25QH128D_OTP_REGION_SHIFT     (12U)
#define WX25QH128D_OTP_PAGE_SIZE        (256U)
#define WX25QH128D_CMD_WRITE_ENABLE     (0x06U)
#define WX25QH128D_CMD_WRITE_DISABLE    (0x04U)
#define WX25QH128D_CMD_WRITE_SR2        (0x31U)
#define WX25QH128D_CMD_SECURITY_READ    (0x48U)
#define WX25QH128D_CMD_SECURITY_PROGRAM (0x42U)
#define WX25QH128D_CMD_SECURITY_ERASE   (0x44U)
#define WX25QH128D_SR1_BUSY             (0x01U)
#define WX25QH128D_SR1_WEL              (0x02U)
#define WX25QH128D_SR2_SUS              (0x80U)
#define WX25QH128D_SR2_LB1              (0x08U)
#define WX25QH128D_SR2_WRITABLE         (0x7BU)

typedef struct {
    im_sfc_nor_t *nor;
    uint32_t start_ms;
    uint32_t timeout_ms;
    uint8_t status2;
    bool transaction_started;
    bool flash_ready;
    bool write_enabled;
} im_sfc_otp_wx25qh128d_session_t;

static bool im_sfc_otp_wx25qh128d_region_valid(uint32_t region)
{
    return (region >= 1U) && (region <= WX25QH128D_OTP_REGION_COUNT);
}

static bool im_sfc_otp_wx25qh128d_range_valid(uint32_t region, uint32_t offset, uint32_t length)
{
    return im_sfc_otp_wx25qh128d_region_valid(region) &&
           (offset < WX25QH128D_OTP_REGION_SIZE) && (length != 0U) &&
           (length <= WX25QH128D_OTP_REGION_SIZE - offset);
}

static uint32_t im_sfc_otp_wx25qh128d_address(uint32_t region, uint32_t offset)
{
    return (region << WX25QH128D_OTP_REGION_SHIFT) | offset;
}

static uint8_t im_sfc_otp_wx25qh128d_lock_mask(uint32_t region)
{
    return (uint8_t)(WX25QH128D_SR2_LB1 << (region - 1U));
}

static error_code_t im_sfc_otp_wx25qh128d_transfer(im_sfc_otp_wx25qh128d_session_t *session,
                                                   uint16_t command,
                                                   uint32_t address,
                                                   const uint8_t *tx_buffer,
                                                   uint8_t *rx_buffer,
                                                   uint32_t length)
{
    im_sfc_direct_transfer_t transfer = {0};
    hal_sfc_direct_phase_config_t *phase = &transfer.execution.phases[0];
    uint32_t elapsed_ms = sys_time_get_ms() - session->start_ms;

    if (elapsed_ms >= session->timeout_ms) {
        return IM_ERR_TIMEOUT;
    }

    transfer.execution.phase_count = 1U;
    transfer.execution.direction = (rx_buffer != NULL) ?
                                   HAL_SFC_DIRECTION_READ : HAL_SFC_DIRECTION_WRITE;
    transfer.execution.data_transfer.operation_mode = HAL_SFC_OPERATION_CPU;
    transfer.execution.data_transfer.transfer_length = length;
    transfer.buffers.tx_buffer = tx_buffer;
    transfer.buffers.rx_buffer = rx_buffer;
    phase->phase.command_enabled = true;
    phase->phase.command = command;
    phase->phase.data_enabled = (length != 0U);
    phase->phase.transfer_mode = HAL_SFC_TRANSFER_STANDARD_SPI;
    phase->device_address = address;

    if ((command == WX25QH128D_CMD_SECURITY_READ) ||
        (command == WX25QH128D_CMD_SECURITY_PROGRAM) ||
        (command == WX25QH128D_CMD_SECURITY_ERASE)) {
        phase->phase.address_width = IM_SFC_NOR_DEFAULT_ADDRESS_BYTES;
    }
    if (command == WX25QH128D_CMD_SECURITY_READ) {
        phase->phase.dummy_cycles = 8U;
    }
    if (command == WX25QH128D_CMD_WRITE_ENABLE) {
        session->write_enabled = true;
    }
    if ((command == WX25QH128D_CMD_SECURITY_PROGRAM) ||
        (command == WX25QH128D_CMD_SECURITY_ERASE) ||
        (command == WX25QH128D_CMD_WRITE_SR2)) {
        session->flash_ready = false;
    }

    session->transaction_started = true;
    return im_sfc_direct_transfer(&session->nor->sfc, &transfer, session->timeout_ms - elapsed_ms);
}

static error_code_t im_sfc_otp_wx25qh128d_wait_ready(im_sfc_otp_wx25qh128d_session_t *session)
{
    uint8_t status;
    error_code_t ret;

    for (;;) {
        ret = im_sfc_otp_wx25qh128d_transfer(session, IM_SFC_NOR_CMD_READ_STATUS,
                                           0U, NULL, &status, 1U);
        if (ret != IM_OK) {
            return ret;
        }
        session->flash_ready = (status & WX25QH128D_SR1_BUSY) == 0U;
        if (session->flash_ready) {
            session->write_enabled = (status & WX25QH128D_SR1_WEL) != 0U;
            return IM_OK;
        }
        sys_time_delay_us(50U);
    }
}

static error_code_t im_sfc_otp_wx25qh128d_finish(im_sfc_otp_wx25qh128d_session_t *session,
                                                 error_code_t ret)
{
    im_sfc_nor_t *nor = session->nor;
    error_code_t cleanup_ret;

    if (session->flash_ready && session->write_enabled &&
        (im_sfc_get_state(&nor->sfc) == IM_SFC_STATE_READY)) {
        cleanup_ret = im_sfc_otp_wx25qh128d_transfer(session, WX25QH128D_CMD_WRITE_DISABLE,
                                                   0U, NULL, NULL, 0U);
        if (cleanup_ret == IM_OK) {
            cleanup_ret = im_sfc_otp_wx25qh128d_wait_ready(session);
        }
        if (ret == IM_OK) {
            ret = (cleanup_ret == IM_OK && session->write_enabled) ? IM_ERR_IO : cleanup_ret;
        }
    }

    if (session->transaction_started && (!session->flash_ready || session->write_enabled ||
        (im_sfc_get_state(&nor->sfc) != IM_SFC_STATE_READY))) {
        nor->state = IM_SFC_NOR_STATE_ERROR;
    } else {
        nor->state = IM_SFC_NOR_STATE_READY;
    }
    os_mutex_unlock(&nor->lock);
    return ret;
}

static error_code_t im_sfc_otp_wx25qh128d_begin(im_sfc_otp_wx25qh128d_session_t *session,
                                                uint32_t device_id,
                                                uint32_t region,
                                                uint32_t timeout_ms)
{
    im_sfc_nor_t *nor;
    im_sfc_nor_state_t nor_state;
    im_sfc_state_t sfc_state;
    error_code_t ret;

    if (!im_sfc_otp_wx25qh128d_region_valid(region) || (timeout_ms > INT32_MAX)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (os_in_handler_mode() != 0) {
        return IM_ERR_INVALID_STATE;
    }
    nor = im_sfc_device_nor_get(device_id);
    if ((im_sfc_nor_get_state(nor) == IM_SFC_NOR_STATE_UNINITIALIZED) || !sys_time_is_initialized()) {
        return IM_ERR_NOT_READY;
    }

    *session = (im_sfc_otp_wx25qh128d_session_t){
        .nor = nor,
        .start_ms = sys_time_get_ms(),
        .timeout_ms = (timeout_ms == 0U) ? IM_SFC_DEFAULT_TIMEOUT_MS : timeout_ms,
    };
    if (os_mutex_lock_timeout(&nor->lock, session->timeout_ms) != 0) {
        return IM_ERR_TIMEOUT;
    }

    nor_state = im_sfc_nor_get_state(nor);
    sfc_state = im_sfc_get_state(&nor->sfc);
    if ((nor_state == IM_SFC_NOR_STATE_UNINITIALIZED) || (sfc_state == IM_SFC_STATE_UNINITIALIZED)) {
        ret = IM_ERR_NOT_READY;
        goto unlock;
    }
    if ((nor_state == IM_SFC_NOR_STATE_ERROR) || (sfc_state == IM_SFC_STATE_ERROR)) {
        nor->state = IM_SFC_NOR_STATE_ERROR;
        ret = IM_ERR_INVALID_STATE;
        goto unlock;
    }
    if ((nor_state != IM_SFC_NOR_STATE_READY) || (sfc_state != IM_SFC_STATE_READY)) {
        ret = IM_ERR_BUSY;
        goto unlock;
    }

    nor->state = IM_SFC_NOR_STATE_BUSY;
    ret = im_sfc_otp_wx25qh128d_wait_ready(session);
    if (ret == IM_OK) {
        ret = im_sfc_otp_wx25qh128d_transfer(session, IM_SFC_NOR_CMD_READ_STATUS_1,
                                           0U, NULL, &session->status2, 1U);
    }
    if (ret != IM_OK) {
        return im_sfc_otp_wx25qh128d_finish(session, ret);
    }
    if ((session->status2 & WX25QH128D_SR2_SUS) == 0U) {
        return IM_OK;
    }

    nor->state = IM_SFC_NOR_STATE_READY;
    ret = IM_ERR_BUSY;

unlock:
    os_mutex_unlock(&nor->lock);
    return ret;
}

static error_code_t im_sfc_otp_wx25qh128d_update(im_sfc_otp_wx25qh128d_session_t *session,
                                                 uint16_t command,
                                                 uint32_t address,
                                                 const uint8_t *buffer,
                                                 uint32_t length)
{
    error_code_t ret;

    ret = im_sfc_otp_wx25qh128d_transfer(session, WX25QH128D_CMD_WRITE_ENABLE,
                                       0U, NULL, NULL, 0U);
    if (ret == IM_OK) {
        ret = im_sfc_otp_wx25qh128d_wait_ready(session);
    }
    if (ret != IM_OK) {
        return ret;
    }
    if (!session->write_enabled) {
        return IM_ERR_PERMISSION_DENIED;
    }

    ret = im_sfc_otp_wx25qh128d_transfer(session, command, address, buffer, NULL, length);
    if (ret == IM_OK) {
        ret = im_sfc_otp_wx25qh128d_wait_ready(session);
    }
    return (ret == IM_OK && session->write_enabled) ? IM_ERR_IO : ret;
}

static error_code_t im_sfc_otp_wx25qh128d_read(uint32_t device_id,
                                               uint32_t region,
                                               uint32_t offset,
                                               uint32_t length,
                                               uint8_t *buffer,
                                               uint32_t timeout_ms)
{
    im_sfc_otp_wx25qh128d_session_t session;
    error_code_t ret;

    if ((buffer == NULL) || !im_sfc_otp_wx25qh128d_range_valid(region, offset, length)) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = im_sfc_otp_wx25qh128d_begin(&session, device_id, region, timeout_ms);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_sfc_otp_wx25qh128d_transfer(&session, WX25QH128D_CMD_SECURITY_READ,
                                       im_sfc_otp_wx25qh128d_address(region, offset), NULL, buffer, length);
    return im_sfc_otp_wx25qh128d_finish(&session, ret);
}

static error_code_t im_sfc_otp_wx25qh128d_program(uint32_t device_id,
                                                  uint32_t region,
                                                  uint32_t offset,
                                                  uint32_t length,
                                                  const uint8_t *buffer,
                                                  uint32_t timeout_ms)
{
    im_sfc_otp_wx25qh128d_session_t session;
    uint32_t completed = 0U;
    error_code_t ret;

    if ((buffer == NULL) || !im_sfc_otp_wx25qh128d_range_valid(region, offset, length)) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = im_sfc_otp_wx25qh128d_begin(&session, device_id, region, timeout_ms);
    if (ret != IM_OK) {
        return ret;
    }
    if ((session.status2 & im_sfc_otp_wx25qh128d_lock_mask(region)) != 0U) {
        return im_sfc_otp_wx25qh128d_finish(&session, IM_ERR_READ_ONLY);
    }

    while (completed < length) {
        uint32_t current_offset = offset + completed;
        uint32_t chunk = WX25QH128D_OTP_PAGE_SIZE - (current_offset % WX25QH128D_OTP_PAGE_SIZE);

        if (chunk > length - completed) {
            chunk = length - completed;
        }
        ret = im_sfc_otp_wx25qh128d_update(&session, WX25QH128D_CMD_SECURITY_PROGRAM,
                                         im_sfc_otp_wx25qh128d_address(region, current_offset),
                                         &buffer[completed], chunk);
        if (ret != IM_OK) {
            break;
        }
        completed += chunk;
    }
    return im_sfc_otp_wx25qh128d_finish(&session, ret);
}

static error_code_t im_sfc_otp_wx25qh128d_erase(uint32_t device_id, uint32_t region, uint32_t timeout_ms)
{
    im_sfc_otp_wx25qh128d_session_t session;
    uint8_t buffer[WX25QH128D_OTP_PAGE_SIZE];
    error_code_t ret;

    ret = im_sfc_otp_wx25qh128d_begin(&session, device_id, region, timeout_ms);
    if (ret != IM_OK) {
        return ret;
    }
    if ((session.status2 & im_sfc_otp_wx25qh128d_lock_mask(region)) != 0U) {
        return im_sfc_otp_wx25qh128d_finish(&session, IM_ERR_READ_ONLY);
    }

    ret = im_sfc_otp_wx25qh128d_update(&session, WX25QH128D_CMD_SECURITY_ERASE,
                                     im_sfc_otp_wx25qh128d_address(region, 0U), NULL, 0U);
    for (uint32_t offset = 0U; (ret == IM_OK) && (offset < WX25QH128D_OTP_REGION_SIZE);
         offset += sizeof(buffer)) {
        ret = im_sfc_otp_wx25qh128d_transfer(&session, WX25QH128D_CMD_SECURITY_READ,
                                           im_sfc_otp_wx25qh128d_address(region, offset),
                                           NULL, buffer, sizeof(buffer));
        if (ret == IM_OK) {
            for (uint32_t index = 0U; index < sizeof(buffer); index++) {
                if (buffer[index] != 0xFFU) {
                    ret = IM_ERR_IO;
                    break;
                }
            }
        }
    }
    return im_sfc_otp_wx25qh128d_finish(&session, ret);
}

static error_code_t im_sfc_otp_wx25qh128d_is_locked(uint32_t device_id,
                                                    uint32_t region,
                                                    bool *locked_out,
                                                    uint32_t timeout_ms)
{
    im_sfc_otp_wx25qh128d_session_t session;
    error_code_t ret;

    if (locked_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = im_sfc_otp_wx25qh128d_begin(&session, device_id, region, timeout_ms);
    if (ret != IM_OK) {
        return ret;
    }
    *locked_out = (session.status2 & im_sfc_otp_wx25qh128d_lock_mask(region)) != 0U;
    return im_sfc_otp_wx25qh128d_finish(&session, IM_OK);
}

static error_code_t im_sfc_otp_wx25qh128d_lock(uint32_t device_id, uint32_t region, uint32_t timeout_ms)
{
    im_sfc_otp_wx25qh128d_session_t session;
    uint8_t lock_mask;
    uint8_t expected;
    uint8_t actual;
    error_code_t ret;

    ret = im_sfc_otp_wx25qh128d_begin(&session, device_id, region, timeout_ms);
    if (ret != IM_OK) {
        return ret;
    }
    lock_mask = im_sfc_otp_wx25qh128d_lock_mask(region);
    if ((session.status2 & lock_mask) != 0U) {
        return im_sfc_otp_wx25qh128d_finish(&session, IM_OK);
    }

    expected = (uint8_t)((session.status2 & WX25QH128D_SR2_WRITABLE) | lock_mask);
    ret = im_sfc_otp_wx25qh128d_update(&session, WX25QH128D_CMD_WRITE_SR2, 0U, &expected, 1U);
    if (ret == IM_OK) {
        ret = im_sfc_otp_wx25qh128d_transfer(&session, IM_SFC_NOR_CMD_READ_STATUS_1,
                                           0U, NULL, &actual, 1U);
        if ((ret == IM_OK) && ((actual & WX25QH128D_SR2_WRITABLE) != expected)) {
            ret = IM_ERR_IO;
        }
    }
    return im_sfc_otp_wx25qh128d_finish(&session, ret);
}

IM_SFC_OTP_REGISTER(im_sfc_otp_wx25qh128d, WX25QH128D_JEDEC_ID,
    .read = im_sfc_otp_wx25qh128d_read,
    .program = im_sfc_otp_wx25qh128d_program,
    .erase = im_sfc_otp_wx25qh128d_erase,
    .is_locked = im_sfc_otp_wx25qh128d_is_locked,
    .lock = im_sfc_otp_wx25qh128d_lock,
);

#else

IM_SFC_OTP_REGISTER(im_sfc_otp_wx25qh128d, 0U);

#endif
