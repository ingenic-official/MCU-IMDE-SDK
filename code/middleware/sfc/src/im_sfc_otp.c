#include "im_sfc_otp.h"

#include "im_sfc_device.h"

extern const im_sfc_otp_registration_t im_sfc_otp_registrations[];

static error_code_t im_sfc_otp_driver_find(uint32_t device_id,
                                          const im_sfc_otp_driver_t **driver_out)
{
    uint32_t chip_id;
#if defined(CONFIG_MIDDLEWARE_SFC_NOR)
    im_sfc_nor_t *nor = im_sfc_device_nor_get(device_id);

    if (nor == NULL) {
        return IM_ERR_NOT_READY;
    }
    chip_id = nor->chip_id;
#elif defined(CONFIG_MIDDLEWARE_SFC_NAND)
    im_sfc_nand_t *nand = im_sfc_device_nand_get(device_id);

    if (nand == NULL) {
        return IM_ERR_NOT_READY;
    }
    chip_id = nand->chip_id;
#else
    return IM_ERR_UNSUPPORTED;
#endif
    for (uint32_t index = 0U; im_sfc_otp_registrations[index] != NULL; index++) {
        const im_sfc_otp_driver_t *current = im_sfc_otp_registrations[index]();

        if ((current != NULL) && (current->chip_id == chip_id)) {
            *driver_out = current;
            return IM_OK;
        }
    }
    return IM_ERR_UNSUPPORTED;
}

error_code_t im_sfc_otp_read(uint32_t device_id, uint32_t region, uint32_t offset,
                             uint32_t length, uint8_t *buffer, uint32_t timeout_ms)
{
    const im_sfc_otp_driver_t *driver;
    error_code_t ret = im_sfc_otp_driver_find(device_id, &driver);

    if (ret != IM_OK) {
        return ret;
    }
    return driver->read != NULL ?
        driver->read(device_id, region, offset, length, buffer, timeout_ms) :
        IM_ERR_UNSUPPORTED;
}

error_code_t im_sfc_otp_program(uint32_t device_id, uint32_t region, uint32_t offset,
                                uint32_t length, const uint8_t *buffer,
                                uint32_t timeout_ms)
{
    const im_sfc_otp_driver_t *driver;
    error_code_t ret = im_sfc_otp_driver_find(device_id, &driver);

    if (ret != IM_OK) {
        return ret;
    }
    return driver->program != NULL ?
        driver->program(device_id, region, offset, length, buffer, timeout_ms) :
        IM_ERR_UNSUPPORTED;
}

error_code_t im_sfc_otp_erase(uint32_t device_id, uint32_t region, uint32_t timeout_ms)
{
    const im_sfc_otp_driver_t *driver;
    error_code_t ret = im_sfc_otp_driver_find(device_id, &driver);

    if (ret != IM_OK) {
        return ret;
    }
    return driver->erase != NULL ? driver->erase(device_id, region, timeout_ms) :
                                   IM_ERR_UNSUPPORTED;
}

error_code_t im_sfc_otp_is_locked(uint32_t device_id, uint32_t region,
                                  bool *locked_out, uint32_t timeout_ms)
{
    const im_sfc_otp_driver_t *driver;
    error_code_t ret = im_sfc_otp_driver_find(device_id, &driver);

    if (ret != IM_OK) {
        return ret;
    }
    return driver->is_locked != NULL ?
        driver->is_locked(device_id, region, locked_out, timeout_ms) : IM_ERR_UNSUPPORTED;
}

error_code_t im_sfc_otp_lock(uint32_t device_id, uint32_t region, uint32_t timeout_ms)
{
    const im_sfc_otp_driver_t *driver;
    error_code_t ret = im_sfc_otp_driver_find(device_id, &driver);

    if (ret != IM_OK) {
        return ret;
    }
    return driver->lock != NULL ? driver->lock(device_id, region, timeout_ms) :
                                  IM_ERR_UNSUPPORTED;
}
