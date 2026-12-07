/*
 * Copyright (c) 2023, Ingenic Semiconductor
 *
 */
#include <stdio.h>
#include <im_config.h>

#include "msc-host.h"
#include "msc-sdio.h"
#include "msc-sdio-io.h"

//#define MSC_DEBUG

#ifdef MSC_DEBUG
#define MSC_DBG(...)                    printf("[SDIO-IRQ] Debug:"), printf(__VA_ARGS__)
#define MSC_WARN(...)                   printf("[SDIO-IRQ] Warn:"), printf(__VA_ARGS__)
#define MSC_ERR(...)                    printf("[SDIO-IRQ] Error:"), printf(__VA_ARGS__)
#else
#define MSC_DBG(...)
#define MSC_WARN(...)
#define MSC_ERR(...)                    printf("[SDIO-IRQ] Error:"), printf(__VA_ARGS__)
#endif


static error_code_t process_sdio_pending_irqs(struct msc_host *host,
                                              uint32_t *handled_out)
{
    struct msc_card *card;
    uint32_t i;
    error_code_t status = IM_OK;
    unsigned char pending;
    struct sdio_func *func;

    /*
     * Optimization, if there is only 1 function interrupt registered
     * and we know an IRQ was signaled then call irq handler directly.
     * Otherwise do the full probe.
     */
    if (host == NULL || handled_out == NULL)
        return IM_ERR_INVALID_PARAM;
    card = host->card;
    if (card == NULL)
        return IM_ERR_NO_DEVICE;
    *handled_out = 0U;

    func = card->sdio_single_irq;
    if (func && host->sdio_irq_pending) {
        func->irq_handler(func);
        *handled_out = 1U;
        return IM_OK;
    }


    status = sdio_io_rw_direct(card, false, 0, SDIO_CCCR_INTx, 0,
                               &pending);
    if (status != IM_OK) {
        printf("error %d reading SDIO_CCCR_INTx\n", status);
        return status;
    }

    if (pending && msc_card_broken_irq_polling(card) &&
        !(host->capacity & MSC_CAP_SDIO_IRQ)) {
        unsigned char dummy;

        /* A fake interrupt could be created when we poll SDIO_CCCR_INTx
         * register with a Marvell SD8797 card. A dummy CMD52 read to
         * function 0 register 0xff can avoid this.
         */
        (void)sdio_io_rw_direct(card, false, 0, 0xff, 0, &dummy);
    }

    for (i = 1; i <= 7; i++) {
        if (pending & (1 << i)) {
            func = card->sdio_func[i - 1];
            if (!func) {
                printf("pending IRQ for non-existent function\n");
                status = IM_ERR_NOT_FOUND;
            } else if (func->irq_handler) {
                func->irq_handler(func);
                ++*handled_out;
            } else {
                printf("pending IRQ with no handler\n");
                status = IM_ERR_NOT_READY;
            }
        }
    }

    return status;
}

void sdio_run_irqs(struct msc_host *host)
{
    uint32_t handled;

    if (host == NULL)
        return;
    msc_sdio_claim_host(host);

    host->sdio_irq_pending = 1;
    (void)process_sdio_pending_irqs(host, &handled);

    msc_sdio_release_host(host);
}

static void sdio_irq_thread(void *_host)
{
    struct msc_host *host = _host;
    unsigned long period;
    error_code_t status;
    uint32_t handled;

    period = 100;

    MSC_DBG("IRQ thread started (poll period = %lu jiffies)\n",
          period);

    do {
        /*
         * We claim the host here on drivers behalf for a couple
         * reasons:
         *
         * 1) it is already needed to retrieve the CCCR_INTx;
         * 2) we want the driver(s) to clear the IRQ condition ASAP;
         * 3) we need to control the abort condition locally.
         *
         * Just like traditional hard IRQ handlers, we expect SDIO
         * IRQ handlers to be quick and to the point, so that the
         * holding of the host lock does not cover too much work
         * that doesn't require that lock to be held.
         */
        msc_sdio_claim_host(host);
        status = process_sdio_pending_irqs(host, &handled);
        host->sdio_irq_pending = 0;
        msc_sdio_release_host(host);

        if (status != IM_OK) {
            if (!os_thread_is_deleted(host->sdio_irq_thread))
                os_thread_waiter_wait_timeout(&host->waiter, 100);
        }

        if ((host->capacity & MSC_CAP_SDIO_IRQ) != 0U &&
            host->enable_sdio_irq != NULL) {
            host->enable_sdio_irq(host, 1);
        }

        if (!os_thread_is_deleted(host->sdio_irq_thread)) {
            os_thread_waiter_wait_timeout(&host->waiter, period);
        }

    } while (!os_thread_is_deleted(host->sdio_irq_thread));

    if ((host->capacity & MSC_CAP_SDIO_IRQ) != 0U &&
        host->enable_sdio_irq != NULL)
        host->enable_sdio_irq(host, 0);

    MSC_DBG("IRQ thread exiting\n");
}


static error_code_t sdio_card_irq_get(struct msc_card *card)
{
    struct msc_host *host = card->host;

    if (host->sdio_irqs != 0U) {
        ++host->sdio_irqs;
        return IM_OK;
    }

    if (!(host->capacity2 & MSC_CAP2_SDIO_IRQ_NOTHREAD)) {
        os_thread_waiter_init(&card->host->waiter);
        host->sdio_irq_thread = os_thread_create("irq", 4096, sdio_irq_thread, (void *)host);
        if (host->sdio_irq_thread == NULL) {
            os_thread_waiter_uninit(&host->waiter);
            return IM_ERR_NO_MEMORY;
        }

        /* SDIO interrupts are on the data path; keep them above the lwIP
         * tcpip thread (TCPIP_THREAD_PRIO 3) so a data-available IRQ is not
         * delayed by a tick. */
        os_thread_set_priority(host->sdio_irq_thread, OS_priority_high);
    } else if ((host->capacity & MSC_CAP_SDIO_IRQ) != 0U && host->enable_sdio_irq != NULL) {
        host->enable_sdio_irq(host, 1);
    }

    host->sdio_irqs = 1U;
    return IM_OK;
}

static error_code_t sdio_card_irq_put(struct msc_card *card)
{
    struct msc_host *host = card->host;

    if (host->sdio_irqs == 0U)
        return IM_ERR_NOT_READY;

    if (!--host->sdio_irqs) {
        if (!(host->capacity2 & MSC_CAP2_SDIO_IRQ_NOTHREAD)) {
            os_thread_delete(host->sdio_irq_thread);
            (void)os_thread_join(host->sdio_irq_thread, NULL);
            host->sdio_irq_thread = NULL;
            os_thread_waiter_uninit(&host->waiter);
        } else if ((host->capacity & MSC_CAP_SDIO_IRQ) != 0U &&
                   host->enable_sdio_irq != NULL) {
            host->enable_sdio_irq(host, 0);
        }
    }

    return IM_OK;
}

/* If there is only 1 function registered set sdio_single_irq */
static void sdio_single_irq_set(struct msc_card *card)
{
    struct sdio_func *func;
    uint32_t i;

    card->sdio_single_irq = NULL;
    if ((card->host->capacity & MSC_CAP_SDIO_IRQ) &&
        card->host->sdio_irqs == 1)
        for (i = 0; i < card->sdio_funcs; i++) {
               func = card->sdio_func[i];
               if (func && func->irq_handler) {
                   card->sdio_single_irq = func;
                   break;
               }
           }
}

/**
 * msc_sdio_claim_irq - claim the IRQ for a SDIO function
 * @func: SDIO function
 * @handler: IRQ handler callback
 *
 * Claim and activate the IRQ for the given SDIO function. The provided
 * handler will be called when that IRQ is asserted.  The host is always
 * claimed already when the handler is called so the handler must not
 * call msc_sdio_claim_host() nor msc_sdio_release_host().
 */
error_code_t msc_sdio_claim_irq(struct sdio_func *func,
                                sdio_irq_handler_t *handler)
{
    error_code_t status;
    unsigned char reg;

    if (func == NULL || func->card == NULL || handler == NULL)
        return IM_ERR_INVALID_PARAM;

    MSC_DBG("SDIO: Enabling IRQ...\n");

    if (func->irq_handler) {
        MSC_DBG("SDIO: IRQ already in use.\n");
        return IM_ERR_BUSY;
    }

    status = sdio_io_rw_direct(func->card, false, 0, SDIO_CCCR_IENx, 0,
                               &reg);
    if (status != IM_OK)
        return status;
    unsigned char original_reg = reg;

    reg |= 1 << func->num;

    reg |= 1; /* Master interrupt enable */

    status = sdio_io_rw_direct(func->card, true, 0, SDIO_CCCR_IENx, reg,
                               NULL);
    if (status != IM_OK)
        return status;

    func->irq_handler = handler;
    status = sdio_card_irq_get(func->card);
    if (status != IM_OK) {
        func->irq_handler = NULL;
        (void)sdio_io_rw_direct(func->card, true, 0, SDIO_CCCR_IENx,
                                original_reg, NULL);
    }
    sdio_single_irq_set(func->card);

    return status;
}

/**
 * msc_sdio_release_irq - release the IRQ for a SDIO function
 * @func: SDIO function
 *
 * Disable and release the IRQ for the given SDIO function.
 */
error_code_t msc_sdio_release_irq(struct sdio_func *func)
{
    error_code_t first = IM_OK;
    error_code_t status;
    unsigned char reg;

    if (func == NULL || func->card == NULL)
        return IM_ERR_INVALID_PARAM;

    MSC_DBG("SDIO: Disabling IRQ...\n");

    if (func->irq_handler) {
        func->irq_handler = NULL;
        first = sdio_card_irq_put(func->card);
        sdio_single_irq_set(func->card);
    }

    status = sdio_io_rw_direct(func->card, false, 0, SDIO_CCCR_IENx, 0, &reg);
    if (status != IM_OK)
        return first != IM_OK ? first : status;

    reg &= ~(1 << func->num);

    /* Disable master interrupt with the last function interrupt */
    if (!(reg & 0xFE))
        reg = 0;

    status = sdio_io_rw_direct(func->card, true, 0, SDIO_CCCR_IENx, reg, NULL);
    if (status != IM_OK && first == IM_OK)
        first = status;

    return first;
}
