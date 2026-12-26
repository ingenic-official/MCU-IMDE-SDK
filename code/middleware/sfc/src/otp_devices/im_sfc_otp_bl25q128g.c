#include "im_config.h"
#include "im_sfc_otp.h"

#if defined(CONFIG_MIDDLEWARE_SFC_NOR)

#include "im_sfc_nor.h"
#include "im_sfc_device.h"

#include "im_time.h"
#include "os/os.h"

#define BL25Q128G_JEDEC_ID            (0xA14218U)
/* BL25Q128G V03, tables 17/18: A23:A16=0, A15:A12=region,
 * A11:A10=0, A9:A0=byte offset; the region encoding is region << 12. */
#define BL25Q128G_OTP_REGION_COUNT    (3U)
#define BL25Q128G_OTP_REGION_SIZE     (1024U)
#define BL25Q128G_OTP_PAGE_SIZE       (256U)
#define BL25Q128G_CMD_WRITE_ENABLE    (0x06U)
#define BL25Q128G_CMD_WRITE_DISABLE   (0x04U)
#define BL25Q128G_CMD_WRITE_STATUS1   (0x31U)
#define BL25Q128G_CMD_SECURITY_READ   (0x48U)
#define BL25Q128G_CMD_SECURITY_PROGRAM (0x42U)
#define BL25Q128G_CMD_SECURITY_ERASE  (0x44U)
#define BL25Q128G_STATUS_WIP          (0x01U)
#define BL25Q128G_STATUS_WEL          (0x02U)
#define BL25Q128G_STATUS1_SUSPEND     (0x84U)
#define BL25Q128G_STATUS1_WRITABLE    (0x7BU)

typedef struct {
    im_sfc_nor_t *nor;
    uint32_t start_ms;
    uint32_t timeout_ms;
    uint8_t status1;
    bool transaction_started;
    bool flash_ready;
    bool write_enabled;
} im_sfc_otp_bl25q128g_session_t;

static error_code_t im_sfc_otp_bl25q128g_device_get(uint32_t device_id,
                                                    uint32_t timeout_ms,
                                                    im_sfc_nor_t **nor_out)
{
    im_sfc_nor_t *nor;

    if (timeout_ms > INT32_MAX) {
        return IM_ERR_INVALID_PARAM;
    }
    if (os_in_handler_mode() != 0) {
        return IM_ERR_INVALID_STATE;
    }
    nor = im_sfc_device_nor_get(device_id);
    if ((nor == NULL) || (nor->state == IM_SFC_NOR_STATE_UNINITIALIZED)) {
        return IM_ERR_NOT_READY;
    }
    *nor_out = nor;
    return IM_OK;
}

static bool im_sfc_otp_bl25q128g_range_is_valid(uint32_t region,
                                                uint32_t offset,
                                                uint32_t length)
{
    return (region >= 1U) &&
           (region <= BL25Q128G_OTP_REGION_COUNT) &&
           (offset < BL25Q128G_OTP_REGION_SIZE) &&
           (length != 0U) &&
           (length <= BL25Q128G_OTP_REGION_SIZE - offset);
}

static error_code_t im_sfc_otp_bl25q128g_transfer(im_sfc_otp_bl25q128g_session_t *session,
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

    if ((command == BL25Q128G_CMD_SECURITY_READ) ||
        (command == BL25Q128G_CMD_SECURITY_PROGRAM) ||
        (command == BL25Q128G_CMD_SECURITY_ERASE)) {
        phase->phase.address_width = 3U;
    }
    if (command == BL25Q128G_CMD_SECURITY_READ) {
        phase->phase.dummy_cycles = 8U;
    }
    if (command == BL25Q128G_CMD_WRITE_ENABLE) {
        session->write_enabled = true;
    }
    if ((command == BL25Q128G_CMD_SECURITY_PROGRAM) ||
        (command == BL25Q128G_CMD_SECURITY_ERASE) ||
        (command == BL25Q128G_CMD_WRITE_STATUS1)) {
        session->flash_ready = false;
    }

    session->transaction_started = true;
    return im_sfc_direct_transfer(&session->nor->sfc, &transfer,
                                   session->timeout_ms - elapsed_ms);
}

static error_code_t im_sfc_otp_bl25q128g_wait_ready(im_sfc_otp_bl25q128g_session_t *session)
{
    uint8_t status;
    error_code_t ret;

    for (;;) {
        ret = im_sfc_otp_bl25q128g_transfer(session, IM_SFC_NOR_CMD_READ_STATUS,
                                    0U, NULL, &status, 1U);
        if (ret != IM_OK) {
            return ret;
        }
        session->flash_ready = ((status & BL25Q128G_STATUS_WIP) == 0U);
        if (session->flash_ready) {
            session->write_enabled = ((status & BL25Q128G_STATUS_WEL) != 0U);
            return IM_OK;
        }
        sys_time_delay_us(50U);
    }
}

static error_code_t im_sfc_otp_bl25q128g_finish(im_sfc_otp_bl25q128g_session_t *session,
                                                error_code_t ret)
{
    im_sfc_nor_t *nor = session->nor;
    error_code_t cleanup_ret;

    if (session->flash_ready && session->write_enabled &&
        (im_sfc_get_state(&nor->sfc) == IM_SFC_STATE_READY)) {
        cleanup_ret = im_sfc_otp_bl25q128g_transfer(session, BL25Q128G_CMD_WRITE_DISABLE,
                                            0U, NULL, NULL, 0U);
        if (cleanup_ret == IM_OK) {
            cleanup_ret = im_sfc_otp_bl25q128g_wait_ready(session);
            if ((cleanup_ret == IM_OK) && session->write_enabled) {
                cleanup_ret = IM_ERR_IO;
            }
        }
        if (ret == IM_OK) {
            ret = cleanup_ret;
        }
    }

    if (!session->transaction_started) {
        nor->state = IM_SFC_NOR_STATE_READY;
    } else if (!session->flash_ready || session->write_enabled ||
        (im_sfc_get_state(&nor->sfc) != IM_SFC_STATE_READY)) {
        nor->state = IM_SFC_NOR_STATE_ERROR;
    } else {
        nor->state = IM_SFC_NOR_STATE_READY;
    }
    os_mutex_unlock(&nor->lock);
    return ret;
}

static error_code_t im_sfc_otp_bl25q128g_begin(im_sfc_otp_bl25q128g_session_t *session,
                                               uint32_t device_id,
                                               uint32_t region,
                                               uint32_t timeout_ms)
{
    im_sfc_nor_t *nor;
    im_sfc_state_t sfc_state;
    error_code_t ret;

    if ((region < 1U) || (region > BL25Q128G_OTP_REGION_COUNT)) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = im_sfc_otp_bl25q128g_device_get(device_id, timeout_ms, &nor);
    if (ret != IM_OK) {
        return ret;
    }
    if (!sys_time_is_initialized()) {
        return IM_ERR_NOT_READY;
    }

    *session = (im_sfc_otp_bl25q128g_session_t){0};
    session->nor = nor;
    session->start_ms = sys_time_get_ms();
    session->timeout_ms = (timeout_ms == 0U) ? IM_SFC_DEFAULT_TIMEOUT_MS : timeout_ms;
    if (os_mutex_lock_timeout(&nor->lock, session->timeout_ms) != 0) {
        return IM_ERR_TIMEOUT;
    }

    if (nor->state == IM_SFC_NOR_STATE_UNINITIALIZED) {
        ret = IM_ERR_NOT_READY;
        goto fail;
    }
    if (nor->state == IM_SFC_NOR_STATE_ERROR) {
        ret = IM_ERR_INVALID_STATE;
        goto fail;
    }
    if (nor->state != IM_SFC_NOR_STATE_READY) {
        ret = IM_ERR_BUSY;
        goto fail;
    }
    sfc_state = im_sfc_get_state(&nor->sfc);
    if (sfc_state != IM_SFC_STATE_READY) {
        if (sfc_state == IM_SFC_STATE_ERROR) {
            nor->state = IM_SFC_NOR_STATE_ERROR;
            ret = IM_ERR_INVALID_STATE;
        } else if (sfc_state == IM_SFC_STATE_UNINITIALIZED) {
            ret = IM_ERR_NOT_READY;
        } else {
            ret = IM_ERR_BUSY;
        }
        goto fail;
    }
    nor->state = IM_SFC_NOR_STATE_BUSY;
    ret = im_sfc_otp_bl25q128g_wait_ready(session);
    if (ret == IM_OK) {
        ret = im_sfc_otp_bl25q128g_transfer(session, IM_SFC_NOR_CMD_READ_STATUS_1,
                                    0U, NULL, &session->status1, 1U);
        if ((ret == IM_OK) && ((session->status1 & BL25Q128G_STATUS1_SUSPEND) != 0U)) {
            ret = IM_ERR_BUSY;
        }
    }
    if (ret != IM_OK) {
        return im_sfc_otp_bl25q128g_finish(session, ret);
    }
    return IM_OK;

fail:
    os_mutex_unlock(&nor->lock);
    return ret;
}

static bool im_sfc_otp_bl25q128g_locked(const im_sfc_otp_bl25q128g_session_t *session,
                                        uint32_t region)
{
    return (session->status1 & (1U << (region + 2U))) != 0U;
}

static error_code_t im_sfc_otp_bl25q128g_write_enable(im_sfc_otp_bl25q128g_session_t *session)
{
    uint8_t status;
    error_code_t ret;

    ret = im_sfc_otp_bl25q128g_transfer(session, BL25Q128G_CMD_WRITE_ENABLE,
                                0U, NULL, NULL, 0U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_sfc_otp_bl25q128g_transfer(session, IM_SFC_NOR_CMD_READ_STATUS,
                                0U, NULL, &status, 1U);
    if (ret != IM_OK) {
        return ret;
    }
    session->flash_ready = ((status & BL25Q128G_STATUS_WIP) == 0U);
    session->write_enabled = ((status & BL25Q128G_STATUS_WEL) != 0U);
    if (!session->flash_ready) {
        return IM_ERR_BUSY;
    }
    return session->write_enabled ? IM_OK : IM_ERR_PERMISSION_DENIED;
}

static error_code_t im_sfc_otp_bl25q128g_update(im_sfc_otp_bl25q128g_session_t *session,
                                                uint16_t command,
                                                uint32_t address,
                                                const uint8_t *buffer,
                                                uint32_t length)
{
    error_code_t ret;

    ret = im_sfc_otp_bl25q128g_write_enable(session);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_sfc_otp_bl25q128g_transfer(session, command, address, buffer, NULL, length);
    if (ret == IM_OK) {
        ret = im_sfc_otp_bl25q128g_wait_ready(session);
    }
    return ((ret == IM_OK) && session->write_enabled) ? IM_ERR_IO : ret;
}

static error_code_t im_sfc_otp_bl25q128g_read(uint32_t device_id,
                                              uint32_t region,
                                              uint32_t offset,
                                              uint32_t length,
                                              uint8_t *buffer,
                                              uint32_t timeout_ms)
{
    im_sfc_otp_bl25q128g_session_t session;
    error_code_t ret;

    if ((buffer == NULL) || !im_sfc_otp_bl25q128g_range_is_valid(region, offset, length)) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = im_sfc_otp_bl25q128g_begin(&session, device_id, region, timeout_ms);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_sfc_otp_bl25q128g_transfer(&session, BL25Q128G_CMD_SECURITY_READ,
                                (region << 12U) | offset, NULL, buffer, length);
    return im_sfc_otp_bl25q128g_finish(&session, ret);
}

static error_code_t im_sfc_otp_bl25q128g_program(uint32_t device_id,
                                                 uint32_t region,
                                                 uint32_t offset,
                                                 uint32_t length,
                                                 const uint8_t *buffer,
                                                 uint32_t timeout_ms)
{
    im_sfc_otp_bl25q128g_session_t session;
    uint32_t completed = 0U;
    uint32_t chunk;
    error_code_t ret;

    if ((buffer == NULL) || !im_sfc_otp_bl25q128g_range_is_valid(region, offset, length)) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = im_sfc_otp_bl25q128g_begin(&session, device_id, region, timeout_ms);
    if (ret != IM_OK) {
        return ret;
    }
    if (im_sfc_otp_bl25q128g_locked(&session, region)) {
        ret = IM_ERR_READ_ONLY;
        goto out;
    }
    while (completed < length) {
        chunk = BL25Q128G_OTP_PAGE_SIZE -
                ((offset + completed) % BL25Q128G_OTP_PAGE_SIZE);
        if (chunk > length - completed) {
            chunk = length - completed;
        }
        ret = im_sfc_otp_bl25q128g_update(&session, BL25Q128G_CMD_SECURITY_PROGRAM,
                                         (region << 12U) | (offset + completed),
                                         &buffer[completed], chunk);
        if (ret != IM_OK) {
            goto out;
        }
        completed += chunk;
    }

out:
    return im_sfc_otp_bl25q128g_finish(&session, ret);
}

static error_code_t im_sfc_otp_bl25q128g_erase(uint32_t device_id,
                                               uint32_t region,
                                               uint32_t timeout_ms)
{
    im_sfc_otp_bl25q128g_session_t session;
    uint8_t buffer[BL25Q128G_OTP_PAGE_SIZE];
    uint32_t offset;
    uint32_t index;
    error_code_t ret;

    ret = im_sfc_otp_bl25q128g_begin(&session, device_id, region, timeout_ms);
    if (ret != IM_OK) {
        return ret;
    }
    if (im_sfc_otp_bl25q128g_locked(&session, region)) {
        ret = IM_ERR_READ_ONLY;
        goto out;
    }
    ret = im_sfc_otp_bl25q128g_update(&session, BL25Q128G_CMD_SECURITY_ERASE,
                                     region << 12U, NULL, 0U);
    if (ret != IM_OK) {
        goto out;
    }
    for (offset = 0U; offset < BL25Q128G_OTP_REGION_SIZE;
         offset += sizeof(buffer)) {
        ret = im_sfc_otp_bl25q128g_transfer(&session, BL25Q128G_CMD_SECURITY_READ,
                                    (region << 12U) | offset, NULL, buffer, sizeof(buffer));
        if (ret != IM_OK) {
            goto out;
        }
        for (index = 0U; index < sizeof(buffer); index++) {
            if (buffer[index] != 0xFFU) {
                ret = IM_ERR_IO;
                goto out;
            }
        }
    }

out:
    return im_sfc_otp_bl25q128g_finish(&session, ret);
}

static error_code_t im_sfc_otp_bl25q128g_is_locked(uint32_t device_id,
                                                   uint32_t region,
                                                   bool *locked_out,
                                                   uint32_t timeout_ms)
{
    im_sfc_otp_bl25q128g_session_t session;
    error_code_t ret;

    if (locked_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = im_sfc_otp_bl25q128g_begin(&session, device_id, region, timeout_ms);
    if (ret != IM_OK) {
        return ret;
    }
    *locked_out = im_sfc_otp_bl25q128g_locked(&session, region);
    return im_sfc_otp_bl25q128g_finish(&session, IM_OK);
}

static error_code_t im_sfc_otp_bl25q128g_lock(uint32_t device_id,
                                              uint32_t region,
                                              uint32_t timeout_ms)
{
    im_sfc_otp_bl25q128g_session_t session;
    uint8_t expected;
    uint8_t actual;
    error_code_t ret;

    ret = im_sfc_otp_bl25q128g_begin(&session, device_id, region, timeout_ms);
    if (ret != IM_OK) {
        return ret;
    }
    if (im_sfc_otp_bl25q128g_locked(&session, region)) {
        goto out;
    }
    expected = (uint8_t)((session.status1 & BL25Q128G_STATUS1_WRITABLE) |
                         (1U << (region + 2U)));
    ret = im_sfc_otp_bl25q128g_update(&session, BL25Q128G_CMD_WRITE_STATUS1,
                                     0U, &expected, 1U);
    if (ret != IM_OK) {
        goto out;
    }
    ret = im_sfc_otp_bl25q128g_transfer(&session, IM_SFC_NOR_CMD_READ_STATUS_1,
                                0U, NULL, &actual, 1U);
    if ((ret == IM_OK) && ((actual & BL25Q128G_STATUS1_WRITABLE) != expected)) {
        ret = IM_ERR_IO;
    }

out:
    return im_sfc_otp_bl25q128g_finish(&session, ret);
}

IM_SFC_OTP_REGISTER(im_sfc_otp_bl25q128g, BL25Q128G_JEDEC_ID,
    .read = im_sfc_otp_bl25q128g_read,
    .program = im_sfc_otp_bl25q128g_program,
    .erase = im_sfc_otp_bl25q128g_erase,
    .is_locked = im_sfc_otp_bl25q128g_is_locked,
    .lock = im_sfc_otp_bl25q128g_lock,
);

#else

IM_SFC_OTP_REGISTER(im_sfc_otp_bl25q128g, 0U);

#endif
