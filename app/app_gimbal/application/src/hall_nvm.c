/**
 * @file       hall_nvm.c
 * @author     武汉MCU产品线团队
 * @brief      读写并校验 NOR 上的双霍尔参数记录。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#include "hall_nvm.h"

#include <stddef.h>
#include <string.h>

#include "drv_gimbal_adc.h"
#include "mc_para.h"
#include "im_sfc_nor.h"
#include "im_time.h"

#define HALL_NVM_MAGIC       0x4C4C4148U /*!< 小端字节序的 HALL 标记。 */
#define HALL_NVM_VERSION     2U          /*!< 包含方向和电角零位的记录版本。 */
#define HALL_NVM_SFC_HZ      10000000U   /*!< 标准 SPI 时钟，Hz。 */
#define HALL_NVM_TIMEOUT_MS  10U         /*!< 每条 SPI 命令的等待上限，ms。 */
#define HALL_NVM_SECTOR_SIZE 4096U       /*!< 为标定记录预留的擦除扇区大小。 */
#define HALL_NVM_ERASE_MS    1000U       /*!< 扇区擦除等待上限，ms。 */
#define HALL_NVM_PROGRAM_MS  100U        /*!< 页编程等待上限，ms。 */
#define NOR_CMD_WRITE_ENABLE 0x06U       /*!< 标准 SPI 写使能。 */
#define NOR_CMD_PAGE_PROGRAM 0x02U       /*!< 标准 SPI 页编程。 */
#define NOR_CMD_ERASE_4K     0x20U       /*!< 标准 SPI 三字节地址 4 KiB 擦除。 */
#define NOR_CMD_READ_SFDP    0x5AU       /*!< 读取 NOR 参数表。 */
#define NOR_STATUS_WIP       0x01U       /*!< 擦写进行中。 */
#define NOR_STATUS_WEL       0x02U       /*!< 写使能已置位。 */

typedef struct {
    uint32_t u32Magic;      /*!< 记录标记。 */
    uint16_t u16Version;    /*!< 记录版本。 */
    uint16_t u16Size;       /*!< 记录长度，包含 CRC。 */
    gimbal_hall_calibration_t sCal; /*!< 霍尔校正、方向和零位。 */
    uint16_t u16Crc;        /*!< 记录前 22 字节的 CRC-16/CCITT-FALSE。 */
} GimbalHallNvmRecord_t;

_Static_assert(sizeof(GimbalHallNvmRecord_t) == 24U &&
               offsetof(GimbalHallNvmRecord_t, u16Crc) == 22U,
               "Hall calibration record layout changed");

static im_sfc_t s_hallNvmSfc;

/**
 * @fn     GimbalHallNvm_Transfer
 * @brief  通过 CPU FIFO 执行一条标准 SPI 命令。
 * @param  u16Command NOR 命令。
 * @param  u8AddressBytes 地址长度，字节。
 * @param  u8DummyCycles 地址与数据之间的空时钟数。
 * @param  u32Address NOR 字节偏移。
 * @param  pRx 接收缓冲区，写命令时为空。
 * @param  pTx 发送缓冲区，读命令或无数据命令时为空。
 * @param  u32Length 数据长度，字节。
 * @retval IM_OK 成功，其余为 SFC 错误码。
 */
static error_code_t GimbalHallNvm_Transfer(uint16_t u16Command, uint8_t u8AddressBytes,
                                          uint8_t u8DummyCycles, uint32_t u32Address,
                                          uint8_t *pRx, const uint8_t *pTx, uint32_t u32Length)
{
    const im_sfc_direct_transfer_t sTransfer = {
        .execution = {
            .direction = pRx != NULL ? HAL_SFC_DIRECTION_READ : HAL_SFC_DIRECTION_WRITE,
            .phase_count = 1U,
            .phases = {{
                .phase = {
                    .command_enabled = true,
                    .command = u16Command,
                    .address_width = u8AddressBytes,
                    .dummy_cycles = u8DummyCycles,
                    .data_enabled = u32Length != 0U,
                    .transfer_mode = HAL_SFC_TRANSFER_STANDARD_SPI,
                },
                .device_address = u32Address,
            }},
            .data_transfer = {
                .operation_mode = HAL_SFC_OPERATION_CPU,
                .transfer_length = u32Length,
            },
        },
        .buffers.rx_buffer = pRx,
        .buffers.tx_buffer = pTx,
    };

    error_code_t ret = im_sfc_direct_transfer(&s_hallNvmSfc, &sTransfer, HALL_NVM_TIMEOUT_MS);
    return ret;
}

/**
 * @fn     GimbalHallNvm_Crc
 * @brief  计算标定记录正文的 CRC-16/CCITT-FALSE。
 * @param  pRecord 待校验的记录。
 * @retval 记录 CRC16。
 */
static uint16_t GimbalHallNvm_Crc(const GimbalHallNvmRecord_t *pRecord)
{
    const uint8_t *pBytes = (const uint8_t *)pRecord;
    uint16_t u16Crc = 0xFFFFU;

    for (size_t i = 0U; i < offsetof(GimbalHallNvmRecord_t, u16Crc); ++i) {
        u16Crc ^= (uint16_t)pBytes[i] << 8U;
        for (unsigned int bit = 0U; bit < 8U; ++bit) {
            uint32_t u32Polynomial = (u16Crc & 0x8000U) != 0U ? 0x1021U : 0U;
            u16Crc = (uint16_t)(((uint32_t)u16Crc << 1U) ^ u32Polynomial);
        }
    }
    return u16Crc;
}

/**
 * @fn     GimbalHallNvm_CalValid
 * @brief  检查标定值是否落在 ADC 和方向的有效范围。
 * @param  pCal 完整标定参数。
 * @retval true 参数有效。
 * @retval false 参数超出范围。
 */
static bool GimbalHallNvm_CalValid(const gimbal_hall_calibration_t *pCal)
{
    return pCal->sHall.u16Center1 <= GIMBAL_ADC_MAX_COUNT &&
           pCal->sHall.u16Center2 <= GIMBAL_ADC_MAX_COUNT &&
           pCal->sHall.s16X1Gain > 0 && pCal->sHall.s16Y2Gain > 0 &&
           (pCal->s16Direction == 1 || pCal->s16Direction == -1);
}

/**
 * @fn     GimbalHallNvm_Open
 * @brief  启动 SFC 并确认完整参数扇区位于 NOR 容量内。
 * @param  pu32JedecId 接收 JEDEC ID。
 * @retval IM_OK 可访问参数扇区，其余为 SFC 或容量错误码。
 */
static error_code_t GimbalHallNvm_Open(uint32_t *pu32JedecId)
{
    im_sfc_config_t sConfig;
    uint8_t au8Id[3];
    error_code_t ret;

    /* 1. 以轮询模式启动控制器。 */
    *pu32JedecId = 0U;
    ret = im_sfc_config_default(&sConfig);
    if (ret != IM_OK) {
        return ret;
    }
    sConfig.clock.default_rate_hz = HALL_NVM_SFC_HZ;
    sConfig.use_irq = false;
    ret = im_sfc_init(&s_hallNvmSfc, &sConfig);
    if (ret != IM_OK) {
        return ret;
    }

    /* 2. 检查 JEDEC 容量码和扇区地址，失败时释放控制器。 */
    ret = GimbalHallNvm_Transfer(IM_SFC_NOR_CMD_READ_ID, 0U, 0U, 0U, au8Id, NULL, sizeof(au8Id));
    if (ret == IM_OK) {
        *pu32JedecId = ((uint32_t)au8Id[0] << 16U) | ((uint32_t)au8Id[1] << 8U) | au8Id[2];
        if (au8Id[0] == 0U || au8Id[0] == 0xFFU) {
            ret = IM_ERR_NO_DEVICE;
        } else if (au8Id[2] < 0x10U || au8Id[2] > 0x18U) {
            ret = IM_ERR_UNSUPPORTED;
        } else if (HALL_NVM_FLASH_OFFSET % HALL_NVM_SECTOR_SIZE != 0U ||
                   HALL_NVM_FLASH_OFFSET > (1UL << au8Id[2]) - HALL_NVM_SECTOR_SIZE) {
            ret = IM_ERR_NO_SPACE;
        }
    }
    if (ret != IM_OK) {
        (void)im_sfc_deinit(&s_hallNvmSfc);
    }
    return ret;
}

/**
 * @fn     GimbalHallNvm_ReadRecord
 * @brief  读取参数扇区开头的一条记录。
 * @param  pRecord 接收缓冲区。
 * @retval IM_OK 成功，其余为 SFC 错误码。
 */
static error_code_t GimbalHallNvm_ReadRecord(GimbalHallNvmRecord_t *pRecord)
{
    error_code_t ret = GimbalHallNvm_Transfer(IM_SFC_NOR_CMD_READ_DEFAULT, IM_SFC_NOR_DEFAULT_ADDRESS_BYTES,
                                             0U, HALL_NVM_FLASH_OFFSET, (uint8_t *)pRecord, NULL, sizeof(*pRecord));
    return ret;
}

/**
 * @fn     GimbalHallNvm_ReadError
 * @brief  区分底层通信失败与上层记录为空或无效。
 * @param  eError SFC 错误码。
 * @retval 通信错误码，保留给记录判断的错误值转换为 IM_ERR_IO。
 */
static error_code_t GimbalHallNvm_ReadError(error_code_t eError)
{
    return eError == IM_ERR_NOT_FOUND || eError == IM_ERR_BAD_FILE ? IM_ERR_IO : eError;
}

/**
 * @fn     im_gimbal_hall_nvm_load
 * @brief  读取并校验完整霍尔标定参数。
 * @param  cal_out 校验通过后接收标定参数。
 * @param  jedec_id_out 接收 JEDEC ID，未读到时为 0。
 * @retval IM_OK 已加载，IM_ERR_NOT_FOUND 记录为空，其余为格式或读取错误码。
 */
error_code_t im_gimbal_hall_nvm_load(gimbal_hall_calibration_t *cal_out, uint32_t *jedec_id_out)
{
    GimbalHallNvmRecord_t sRecord;
    error_code_t ret;
    error_code_t eClose;

    /* 1. 读取参数记录并释放控制器。 */
    if (cal_out == NULL || jedec_id_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = GimbalHallNvm_Open(jedec_id_out);
    if (ret != IM_OK) {
        ret = GimbalHallNvm_ReadError(ret);
        return ret;
    }
    ret = GimbalHallNvm_ReadRecord(&sRecord);
    eClose = im_sfc_deinit(&s_hallNvmSfc);
    if (ret != IM_OK || eClose != IM_OK) {
        ret = GimbalHallNvm_ReadError(ret != IM_OK ? ret : eClose);
        return ret;
    }

    /* 2. 仅在记录整体有效时更新参数。 */
    if (sRecord.u32Magic == UINT32_MAX) {
        return IM_ERR_NOT_FOUND;
    }
    if (sRecord.u32Magic != HALL_NVM_MAGIC || sRecord.u16Version != HALL_NVM_VERSION ||
        sRecord.u16Size != sizeof(sRecord) || sRecord.u16Crc != GimbalHallNvm_Crc(&sRecord) ||
        !GimbalHallNvm_CalValid(&sRecord.sCal)) {
        return IM_ERR_BAD_FILE;
    }
    *cal_out = sRecord.sCal;
    return IM_OK;
}

/**
 * @fn     GimbalHallNvm_WaitReady
 * @brief  等待 NOR 擦写结束。
 * @param  u32TimeoutMs 等待上限，ms。
 * @retval IM_OK 芯片空闲，其余为超时或 SFC 错误码。
 */
static error_code_t GimbalHallNvm_WaitReady(uint32_t u32TimeoutMs)
{
    uint32_t u32StartMs = sys_time_get_ms();
    uint8_t u8Status;
    error_code_t ret;

    do {
        ret = GimbalHallNvm_Transfer(IM_SFC_NOR_CMD_READ_STATUS, 0U, 0U, 0U, &u8Status, NULL, 1U);
        if (ret != IM_OK || (u8Status & NOR_STATUS_WIP) == 0U) {
            return ret;
        }
        sys_time_delay_us(100U);
    } while (sys_time_get_ms() - u32StartMs < u32TimeoutMs);

    return IM_ERR_TIMEOUT;
}

/**
 * @fn     GimbalHallNvm_WriteCommand
 * @brief  确认写使能后，在参数扇区执行擦除或编程命令。
 * @param  u8Command NOR 擦除或编程命令。
 * @param  pData 编程内容，擦除时为空。
 * @param  u32Length 编程长度，擦除时为零。
 * @param  u32TimeoutMs 擦写等待上限，ms。
 * @retval IM_OK 擦写完成，其余为写保护、超时或 SFC 错误码。
 */
static error_code_t GimbalHallNvm_WriteCommand(uint8_t u8Command, const uint8_t *pData,
                                              uint32_t u32Length, uint32_t u32TimeoutMs)
{
    uint8_t u8Status;
    error_code_t ret = GimbalHallNvm_WaitReady(u32TimeoutMs);

    if (ret == IM_OK) {
        ret = GimbalHallNvm_Transfer(NOR_CMD_WRITE_ENABLE, 0U, 0U, 0U, NULL, NULL, 0U);
    }
    if (ret == IM_OK) {
        ret = GimbalHallNvm_Transfer(IM_SFC_NOR_CMD_READ_STATUS, 0U, 0U, 0U, &u8Status, NULL, 1U);
    }
    if (ret != IM_OK) {
        return ret;
    }
    if ((u8Status & NOR_STATUS_WEL) == 0U) {
        return IM_ERR_READ_ONLY;
    }
    ret = GimbalHallNvm_Transfer(u8Command, IM_SFC_NOR_DEFAULT_ADDRESS_BYTES, 0U,
                                 HALL_NVM_FLASH_OFFSET, NULL, pData, u32Length);
    if (ret == IM_OK) {
        ret = GimbalHallNvm_WaitReady(u32TimeoutMs);
    }
    return ret;
}

/**
 * @fn     GimbalHallNvm_EraseSector
 * @brief  仅在 SFDP 确认支持 4 KiB 扇区时擦除参数区。
 * @retval IM_OK 已擦除，其余为能力检查或 SFC 错误码。
 */
static error_code_t GimbalHallNvm_EraseSector(void)
{
    uint8_t au8Header[16];
    uint8_t au8Table[36];
    uint32_t u32TableAddress;
    error_code_t ret;

    /* 1. 从 JEDEC 基本参数表读取擦除类型。 */
    ret = GimbalHallNvm_Transfer(NOR_CMD_READ_SFDP, 3U, 8U, 0U, au8Header, NULL, sizeof(au8Header));
    if (ret != IM_OK) {
        return ret;
    }
    if (memcmp(au8Header, "SFDP", 4U) != 0 || au8Header[5] != 1U ||
        au8Header[8] != 0U || au8Header[10] != 1U || au8Header[11] < 9U || au8Header[15] != 0xFFU) {
        return IM_ERR_UNSUPPORTED;
    }
    u32TableAddress = au8Header[12] | ((uint32_t)au8Header[13] << 8U) | ((uint32_t)au8Header[14] << 16U);
    ret = GimbalHallNvm_Transfer(NOR_CMD_READ_SFDP, 3U, 8U, u32TableAddress, au8Table, NULL, sizeof(au8Table));
    if (ret != IM_OK) {
        return ret;
    }

    /* 2. 只选择明确声明的 4 KiB 指令，不扩大擦除范围。 */
    for (unsigned int i = 28U; i < sizeof(au8Table); i += 2U) {
        if (au8Table[i] == 12U && au8Table[i + 1U] == NOR_CMD_ERASE_4K) {
            ret = GimbalHallNvm_WriteCommand(NOR_CMD_ERASE_4K, NULL, 0U, HALL_NVM_ERASE_MS);
            return ret;
        }
    }
    return IM_ERR_UNSUPPORTED;
}

/**
 * @fn     GimbalHallNvm_RecordBlank
 * @brief  判断记录空间是否已擦除。
 * @param  pRecord 从 NOR 读取的记录。
 * @retval true 全部字节均为擦除态。
 * @retval false 仍有已编程数据。
 */
static bool GimbalHallNvm_RecordBlank(const GimbalHallNvmRecord_t *pRecord)
{
    const uint8_t *pBytes = (const uint8_t *)pRecord;

    for (size_t i = 0U; i < sizeof(*pRecord); ++i) {
        if (pBytes[i] != 0xFFU) {
            return false;
        }
    }
    return true;
}

/**
 * @fn     im_gimbal_hall_nvm_save
 * @brief  保存完整标定参数，并回读对比整条记录。
 * @param  cal 已验证的标定参数。
 * @retval IM_OK 保存并回读确认，其余为参数、擦写或校验错误码。
 */
error_code_t im_gimbal_hall_nvm_save(const gimbal_hall_calibration_t *cal)
{
    GimbalHallNvmRecord_t sRecord = {
        .u32Magic = HALL_NVM_MAGIC,
        .u16Version = HALL_NVM_VERSION,
        .u16Size = sizeof(GimbalHallNvmRecord_t),
    };
    GimbalHallNvmRecord_t sReadback;
    uint32_t u32JedecId;
    error_code_t ret;
    error_code_t eClose;

    /* 1. 检查参数，确认现有记录和目标扇区。 */
    if (cal == NULL || !GimbalHallNvm_CalValid(cal)) {
        return IM_ERR_INVALID_PARAM;
    }
    sRecord.sCal = *cal;
    sRecord.u16Crc = GimbalHallNvm_Crc(&sRecord);
    ret = GimbalHallNvm_Open(&u32JedecId);
    if (ret != IM_OK) {
        return ret;
    }
    ret = GimbalHallNvm_ReadRecord(&sReadback);

    /* 2. 首次写入使用空白区，更新旧记录时才擦除。 */
    if (ret == IM_OK && memcmp(&sReadback, &sRecord, sizeof(sRecord)) != 0) {
        if (!GimbalHallNvm_RecordBlank(&sReadback)) {
            ret = GimbalHallNvm_EraseSector();
        }
        if (ret == IM_OK) {
            ret = GimbalHallNvm_WriteCommand(NOR_CMD_PAGE_PROGRAM, (const uint8_t *)&sRecord,
                                              sizeof(sRecord), HALL_NVM_PROGRAM_MS);
        }
        if (ret == IM_OK) {
            ret = GimbalHallNvm_ReadRecord(&sReadback);
        }
        if (ret == IM_OK && memcmp(&sReadback, &sRecord, sizeof(sRecord)) != 0) {
            ret = IM_ERR_IO;
        }
    }
    eClose = im_sfc_deinit(&s_hallNvmSfc);
    return ret == IM_OK ? eClose : ret;
}
