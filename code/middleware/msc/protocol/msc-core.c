/*
 * Copyright (c) 2021, Ingenic Semiconductor
 *
 */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <common/im_utils.h>
#include <im_config.h>
#include <stdio.h>
#include <ffs.h>
#include "msc-core.h"
#include "msc_attachment.h"
#include "msc-sd.h"
#include "msc-sdio.h"

// #define DUPM_DEVICE_PARAMS_INFO
// #define MSC_DEBUG

#ifdef MSC_DEBUG
#define MSC_CORE_DBG(...)               printf("[MSC-CORE]"), printf(__VA_ARGS__)
#define MSC_CORE_WARN(...)              printf("[MSC-CORE]"), printf(__VA_ARGS__)
#define MSC_CORE_ERR(...)               printf("[MSC-CORE] Err:"), printf(__VA_ARGS__)
#else
#define MSC_CORE_DBG(...)
#define MSC_CORE_WARN(...)
#define MSC_CORE_ERR(...)               printf("[MSC-CORE] Err:"), printf(__VA_ARGS__)
#endif

static const unsigned retry_freqs[] = { 400000, 300000, 200000, 100000 };

#define MSC_CARD_LP_DEFAULT_CNT         8
#define MSC_CARD_LP_DEFAULT_TH_ENABLE   1
#define MSC_CARD_LP_DEFAULT_TH_VAL      0xFF
#if defined(CONFIG_CPM_ENABLE_STUB)
#define MSC_CARD_LP_ENABLE_SUPPORTED    0
#else
#define MSC_CARD_LP_ENABLE_SUPPORTED    1
#endif
#define MSC_DETECT_THREAD_STACK_SIZE     8192U

error_code_t msc_send_if_cond(struct msc_host *msc, uint32_t ocr);
error_code_t sdio_reset(struct msc_host *msc);

error_code_t msc_attach_sd(struct msc_host *msc);
error_code_t msc_attach_sdio(struct msc_host *msc);
error_code_t msc_attach_emmc(struct msc_host *msc);

bool msc_voltage_1v8_check(struct msc_host *msc)
{
    return msc != NULL && msc->supports_1v8 != NULL &&
        msc->supports_1v8(msc);
}
/*
 * MSC operations
 */
error_code_t msc_send_cmd_data(struct msc_host *msc, struct msc_cmd *cmd,
                               struct msc_data *data)
{
    error_code_t status = IM_OK;

    if (msc == NULL || cmd == NULL || msc->send_cmd_data == NULL)
        return IM_ERR_INVALID_PARAM;

    do {
        status = msc->send_cmd_data(msc, cmd, data);

        if (cmd->error != IM_OK && status == IM_OK)
            status = cmd->error;
        if (data != NULL && data->error != IM_OK && status == IM_OK)
            status = data->error;
        if (status != IM_OK && cmd->retries) {
            MSC_CORE_WARN("%s: send cmd failed (CMD%u): %d, retrying...\n",
                          msc->name, cmd->opcode, cmd->error);
        }
    } while (status != IM_OK && cmd->retries--);

    return status;
}

error_code_t msc_send_status(struct msc_card *card, uint32_t *card_status_out)
{
    struct msc_host *msc = card->host;
    struct msc_cmd cmd = {0};
    error_code_t command_status;

    cmd.opcode          = MSC_SEND_STATUS;
    cmd.arg             = card->rca << 16;
    cmd.resp_type       = MSC_RSP_R1 | MSC_CMD_AC;

    command_status = msc_send_cmd_data(msc, &cmd, NULL);
    if (command_status != IM_OK)
        return command_status;

    if (card_status_out != NULL)
        *card_status_out = cmd.resp[0];

    return IM_OK;
}

error_code_t msc_go_idle(struct msc_host *msc)
{
    struct msc_cmd cmd = {0};
    error_code_t status;

    cmd.opcode      = MSC_GO_IDLE_STATE;
    cmd.arg         = 0;
    cmd.resp_type   = MSC_RSP_NONE;

    status = msc_send_cmd_data(msc, &cmd, NULL);
    if (status != IM_OK)
        return status;

    return IM_OK;
}

error_code_t msc_execute_tuning(struct msc_card *card)
{
    error_code_t status;
    int opcode;

    if (!card->host->execute_tuning)
        return IM_OK;

    if (card->type == MSC_TYPE_EMMC)
        opcode = MSC_SEND_TUNING_BLOCK_HS200;
    else
        opcode = MSC_SEND_TUNING_BLOCK;

    status = card->host->execute_tuning(card->host, opcode);
    if (status != IM_OK)
        printf("%s tuning execution failed\n", card->host->name);

    return status;
}

static inline error_code_t msc_set_ios(struct msc_host *msc)
{
    if (msc == NULL || msc->set_ios == NULL)
        return IM_ERR_NOT_READY;
    return msc->set_ios(msc);
}

static inline void msc_set_card_low_power_default(struct msc_host *msc)
{
    (void)hal_msc_card_low_power_configure(
        msc->drv, true, MSC_CARD_LP_DEFAULT_CNT,
        MSC_CARD_LP_DEFAULT_TH_ENABLE != 0,
        MSC_CARD_LP_DEFAULT_TH_VAL);
}

static inline void msc_set_card_low_power_enable(struct msc_host *msc, int enable)
{
    if (enable) {
#if MSC_CARD_LP_ENABLE_SUPPORTED
        if (!msc->card || (!msc_card_sd(msc->card) && !msc_card_emmc(msc->card)))
            return;

        msc_set_card_low_power_default(msc);
#endif
        return;
    }

    if (!enable)
        (void)hal_msc_card_low_power_configure(msc->drv, false, 0U,
                                               false, 0U);
}

error_code_t msc_set_bus_width(struct msc_host *msc, uint32_t width)
{
    if (msc == NULL)
        return IM_ERR_INVALID_PARAM;
    msc->bus_width = width;
    return msc_set_ios(msc);
}

error_code_t msc_set_clock(struct msc_host *msc, uint32_t clock)
{
    if (msc == NULL)
        return IM_ERR_INVALID_PARAM;
    if (clock > msc->f_max)
        clock = msc->f_max;

    if (clock < msc->f_min)
        clock = msc->f_min;

    msc->clock = clock;
    return msc_set_ios(msc);
}

error_code_t msc_set_timing(struct msc_host *msc, uint32_t timing)
{
    if (msc == NULL)
        return IM_ERR_INVALID_PARAM;
    msc->timing = timing;
    return msc_set_ios(msc);
}

error_code_t __msc_set_signal_voltage(struct msc_host *msc,
                                      int signal_voltage)
{
    bool signaling_1v8;
    error_code_t status;

    if (msc == NULL || msc->drv == NULL)
        return IM_ERR_INVALID_PARAM;
    /*
     * Signal Voltage Switching is only applicable for Host Controllers
     * v3.00 and above.
     */
    if (msc->version < MSC_HOST_SPEC_300) {
        MSC_CORE_WARN("%s: not support voltage_switch\n", msc->name);
        return IM_ERR_UNSUPPORTED;
    }

    switch (signal_voltage) {
    case MSC_SIGNAL_VOLTAGE_330:
        /* Set 1.8V Signal Enable in the Host Control2 register to 0 */
        status = hal_msc_1v8_signaling_set(msc->drv, false);
        if (status != IM_OK)
            return status;

        /* Some controller need to do more when switching */
        status = msc_voltage_switch(msc, false);
        if (status != IM_OK)
            return status;

        /* Wait for 5ms */
        os_msleep(5);

        /* 3.3V regulator output should be stable within 5 ms */
        status = hal_msc_1v8_signaling_get(msc->drv, &signaling_1v8);
        if (status != IM_OK)
            return status;
        if (!signaling_1v8)
            return IM_OK;

        MSC_CORE_WARN("%s: 3.3V regulator output did not became stable\n", msc->name);
        break;

    case MSC_SIGNAL_VOLTAGE_180:
        /*
         * Enable 1.8V Signal Enable in the Host Control2
         * register
         */
        status = hal_msc_1v8_signaling_set(msc->drv, true);
        if (status != IM_OK)
            return status;

        /* Some controller need to do more when switching */
        status = msc_voltage_switch(msc, true);
        if (status != IM_OK)
            return status;

        /* 1.8V regulator output should be stable within 5 ms */
        status = hal_msc_1v8_signaling_get(msc->drv, &signaling_1v8);
        if (status != IM_OK)
            return status;
        if (signaling_1v8)
            return IM_OK;

        MSC_CORE_WARN("%s: 1.8V regulator output did not became stable\n", msc->name);
        break;
    case MSC_SIGNAL_VOLTAGE_120:
    default:
        return IM_ERR_UNSUPPORTED;
    }

    return IM_ERR_NOT_READY;
}

error_code_t msc_set_signal_voltage(struct msc_host *msc, int signal_voltage,
                                    uint32_t ocr)
{
    uint32_t present_state;
    error_code_t status;
    if (!msc_voltage_1v8_check(msc)) {
        printf("[MSC%d] not support set signal voltage!!!\n", msc->index);
        return IM_ERR_UNSUPPORTED;
    }

    struct msc_cmd cmd = {0};
    error_code_t command_status;

    assert(msc);

    /*
     * Send CMD11 only if the request is to switch the card to
     * 1.8V signalling.
     */
    if (signal_voltage == MSC_SIGNAL_VOLTAGE_330)
        return __msc_set_signal_voltage(msc, signal_voltage);

    cmd.opcode = SD_SWITCH_VOLTAGE;
    cmd.arg = 0;
    cmd.resp_type = MSC_RSP_R1 | MSC_CMD_AC;

    command_status = msc_send_cmd_data(msc, &cmd, NULL);
    if (command_status != IM_OK)
        return command_status;

    if ((cmd.resp[0] & R1_ERROR))
        return IM_ERR_IO;

    /*
     * The card should drive cmd and dat[0:3] low immediately
     * after the response of cmd11, but wait 1 ms to be sure
     */
    os_msleep(1);
    status = hal_msc_present_state_get(msc->drv, &present_state);
    if (status != IM_OK)
        goto power_cycle;
    if ((present_state & 0xF00000U) != 0U) {
        status = IM_ERR_NOT_READY;
        goto power_cycle;
    }
    /*
     * During a signal voltage level switch, the clock must be gated
     * for 5 ms according to the SD spec
     */
    status = hal_msc_card_clock_set(msc->drv, false);
    if (status != IM_OK)
        goto power_cycle;

    status = __msc_set_signal_voltage(msc, signal_voltage);
    if (status != IM_OK) {
        /*
         * Voltages may not have been switched, but we've already
         * sent CMD11, so a power cycle is required anyway
         */
        goto power_cycle;
    }

    /* Keep clock gated for at least 10 ms, though spec only says 5 ms */
    os_msleep(10);
    status = hal_msc_card_clock_set(msc->drv, true);
    if (status != IM_OK)
        goto power_cycle;

    /* Wait for at least 1 ms according to spec */
    os_msleep(1);

    /*
     * Failure to switch is indicated by the card holding
     * dat[0:3] low
     */
    status = hal_msc_present_state_get(msc->drv, &present_state);
    if (status == IM_OK && ((present_state & 0xF00000U) == 0U))
        status = IM_ERR_NOT_READY;

power_cycle:
    if (status != IM_OK) {
        MSC_CORE_DBG("%s: Signal voltage switch failed, "
            "power cycling card\n", msc->name);
        (void)msc_power_cycle(msc, ocr);
    }

    return status;
}

/*
 * Mask off any voltages we don't support and select
 * the lowest voltage
 */
error_code_t msc_select_voltage(struct msc_host *msc, uint32_t ocr,
                                uint32_t *selected_ocr_out)
{
    int bit;

    if (msc == NULL || selected_ocr_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *selected_ocr_out = 0U;

    MSC_CORE_DBG("msc_select_voltage == 0x%x   ocr=0x%x\n", msc->voltages, ocr);

    ocr = msc->voltages & ocr;

    bit = __ffs(ocr);
    MSC_CORE_DBG(" new ocr=0x%x   bit=0x%x\n", ocr, bit);

    if (bit) {
        /*
         * 允许电压范围有波动
         */
        ocr &= 3 << bit;

    } else {
        MSC_CORE_WARN("host does not support card's voltages!\n");
        return IM_ERR_UNSUPPORTED;
    }

    *selected_ocr_out = ocr;
    return IM_OK;
}

/******************************************************************************
 *
 *****************************************************************************/
static error_code_t msc_power_on(struct msc_host *msc, uint32_t ocr)
{
    if (msc->power_mode == MSC_POWER_ON)
        return IM_OK;

    msc->bus_width  = MSC_BUS_WIDTH_1;
    msc->power_mode = MSC_POWER_ON;
    msc->min_voltage = fls(ocr) - 1;

    error_code_t status = msc_set_ios(msc);
    if (status != IM_OK)
        return status;
    msc_set_card_low_power_enable(msc, 0);
    return IM_OK;
}

error_code_t msc_power_off(struct msc_host *msc)
{
    msc_set_card_low_power_enable(msc, 0);
    msc->clock = 0;
    msc->bus_width  = MSC_BUS_WIDTH_1;
    msc->power_mode = MSC_POWER_OFF;

    return msc_set_ios(msc);
}

error_code_t msc_power_cycle(struct msc_host *msc, uint32_t ocr)
{
    error_code_t status = msc_power_off(msc);
    if (status != IM_OK)
        return status;
    /* Wait at least 1 ms according to SD spec */
    os_msleep(1);
    return msc_power_on(msc, ocr);
}

static error_code_t msc_rescan_try_freq(struct msc_host *msc, uint32_t freq)
{
    error_code_t status;
    bool is_sd = msc->expected_device_type == MSC_ATTACHMENT_SD;

    msc_set_card_low_power_enable(msc, 0);

    /*
     * 发送命令 执行重新初始化序列
     */
    msc->clock = freq;
    if (is_sd) {
        msc->bus_width = MSC_BUS_WIDTH_1;
        msc->timing = MSC_TIMING_LEGACY;
    }

    MSC_CORE_DBG("%s: %s: trying to init card at %u Hz\n",
            msc->name, __FUNCTION__, msc->clock);

    /* SD reinsert can leave the host powered; apply init IOS before CMD0. */
    if (is_sd && msc->power_mode == MSC_POWER_ON)
        status = msc_set_ios(msc);
    else
        status = msc_power_on(msc, msc->voltages);
    if (status != IM_OK)
        goto not_found;

    if (msc->expected_device_type == MSC_ATTACHMENT_SDIO) {
        status = sdio_reset(msc);
        if (status != IM_OK) {
            printf("MSC%d: SDIO reset failed ret=%d, continue with CMD5\n",
                   msc->index, (int)status);
        }
    }

    status = msc_go_idle(msc);
    if (status != IM_OK)
        goto not_found;

    if (msc->expected_device_type == MSC_ATTACHMENT_SDIO) {
        status = msc_attach_sdio(msc);
        if (status != IM_OK)
            goto not_found;
#if MSC_CARD_LP_ENABLE_SUPPORTED
        msc_set_card_low_power_enable(msc, 1);
#else
        printf("[%s:%d] msc_attach_sdio-->skip_LP (cpm stub)\n",
               __FUNCTION__, __LINE__);
#endif
        return IM_OK;
    }
    if (msc->expected_device_type == MSC_ATTACHMENT_SD) {
        (void)msc_send_if_cond(msc, msc->voltages);
        status = msc_attach_sd(msc);
        if (status != IM_OK)
            goto not_found;
#if MSC_CARD_LP_ENABLE_SUPPORTED
        printf("[%s:%d] msc_attach_sd-->enable_LP\n", __FUNCTION__, __LINE__);
        msc_set_card_low_power_enable(msc, 1);
#else
        printf("[%s:%d] msc_attach_sd-->skip_LP (cpm stub)\n",
               __FUNCTION__, __LINE__);
#endif
        return IM_OK;
    }
    if (msc->expected_device_type == MSC_ATTACHMENT_EMMC) {
        printf("[%s:%d] msc_rescan_try_freq-->msc_attach_emmc\n", __FUNCTION__, __LINE__);
        status = msc_attach_emmc(msc);
        if (status != IM_OK)
            goto not_found;
#if MSC_CARD_LP_ENABLE_SUPPORTED
        msc_set_card_low_power_enable(msc, 1);
#else
        printf("[%s:%d] msc_attach_emmc-->skip_LP (cpm stub)\n",
               __FUNCTION__, __LINE__);
#endif
        return IM_OK;
    }
    status = IM_ERR_UNSUPPORTED;

not_found:
    {
        error_code_t power_status = msc_power_off(msc);
        return status != IM_OK ? status : power_status;
    }
}

static error_code_t msc_rescan(struct msc_host *msc)
{
    size_t i;
    error_code_t status = IM_ERR_NO_DEVICE;

    for (i = 0; i < ARRAY_SIZE(retry_freqs); i++) {
        uint32_t frequency = retry_freqs[i] > msc->f_min ?
                             retry_freqs[i] : msc->f_min;
        status = msc_rescan_try_freq(msc, frequency);
        if (status == IM_OK) {
            break;
        }
    }

    if (i >= ARRAY_SIZE(retry_freqs)) {
        printf("%s: msc not find devices\n", msc->name);
        return status;
    }

    return IM_OK;
}

static void msc_detect_change_thread(void *data)
{
    struct msc_host *msc = (struct msc_host *)data;
    os_thread_cond_signal(&msc->dete_change_finish);

    while (1) {
        os_mutex_lock(&msc->mutex);
        os_thread_cond_wait(&msc->dete_change_cond, &msc->mutex);
        if (msc->detect_stop) {
            os_mutex_unlock(&msc->mutex);
            break;
        }

        bool present = false;
        msc->detect_status = msc->get_card_status == NULL ?
            IM_ERR_NOT_READY : msc->get_card_status(msc, &present);
        printf("[%s:%d] status:%d\n", __FUNCTION__, __LINE__, present);
        if (msc->detect_status != IM_OK)
            goto detect_complete;
        if (present) {
            /*
             * insert
             */
            if (msc->card == NULL)
                msc->detect_status = msc_rescan(msc);
            /* end of insert */

        } else {

            /*
             * remove
             */
            if (msc->card) {
                msc->detect_status = msc_power_off(msc);
                if (msc_card_sdio(msc->card)) {
                    error_code_t detach_status = msc_detach_sdio(msc);
                    if (msc->detect_status == IM_OK)
                        msc->detect_status = detach_status;
                }
                else {
                    free(msc->card->ops);
                    free(msc->card);
                    msc->card = NULL;
                }
            }
            /* end of remove */

        } /* end of if ... else ... */

detect_complete:
        os_thread_cond_signal(&msc->dete_change_finish);

        os_mutex_unlock(&msc->mutex);

    } /* end of while(1) */
}


error_code_t msc_core_init(struct msc_host *msc)
{
    /* Vendor SDIO IRQ handling can claim the host again on the same task. */
    os_mutex_init_recursive(&msc->mutex);
    msc->claimed = 0U;
    msc->claim_thread = NULL;
    msc->claim_depth = 0U;
    os_thread_cond_init(&msc->dete_change_cond);
    os_thread_cond_init(&msc->dete_change_finish);
    msc->detect_stop = false;
    msc->detect_status = IM_OK;

    msc->detect_thread = os_thread_create("msc-dete-change",
                                       MSC_DETECT_THREAD_STACK_SIZE,
                                       msc_detect_change_thread, msc);
    if (msc->detect_thread == NULL) {
        os_thread_cond_uninit(&msc->dete_change_cond);
        os_thread_cond_uninit(&msc->dete_change_finish);
        os_mutex_uninit(&msc->mutex);
        return IM_ERR_NO_MEMORY;
    }

    /* wait the thread is running */
    os_mutex_lock(&msc->mutex);
    os_thread_cond_wait(&msc->dete_change_finish, &msc->mutex);
    os_mutex_unlock(&msc->mutex);

    return IM_OK;
}

void msc_core_deinit(struct msc_host *msc)
{
    if (msc == NULL)
        return;
    os_mutex_lock(&msc->mutex);
    msc->detect_stop = true;
    os_thread_cond_signal(&msc->dete_change_cond);
    os_mutex_unlock(&msc->mutex);
    if (msc->detect_thread != NULL) {
        (void)os_thread_join(msc->detect_thread, NULL);
        msc->detect_thread = NULL;
    }
    if (msc->card != NULL) {
        (void)msc_power_off(msc);
        if (msc_card_sdio(msc->card))
            (void)msc_detach_sdio(msc);
        else {
            free(msc->card->ops);
            free(msc->card);
            msc->card = NULL;
        }
    }
    os_thread_cond_uninit(&msc->dete_change_cond);
    os_thread_cond_uninit(&msc->dete_change_finish);
    os_mutex_uninit(&msc->mutex);
}

error_code_t msc_detect_change(struct msc_host *msc)
{
    int wait_status;

    if (msc == NULL || msc->detect_thread == NULL)
        return IM_ERR_NOT_READY;
    os_mutex_lock(&msc->mutex);

    msc->detect_status = IM_ERR_BUSY;
    os_thread_cond_signal(&msc->dete_change_cond);

    /* 等待msc扫描完成:msc->card值有效 */
    wait_status = os_thread_cond_wait_timeout(&msc->dete_change_finish,
                                           &msc->mutex, 10 * 1000);

    os_mutex_unlock(&msc->mutex);
    return wait_status == 0 ? msc->detect_status : IM_ERR_TIMEOUT;
}
