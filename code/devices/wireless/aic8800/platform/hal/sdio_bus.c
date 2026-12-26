/*
 * The MSC device layer owns SDIO enumeration.  This bridge only stores the
 * registered AIC driver and invokes its probe callback when the WiFi adapter
 * explicitly supplies the already-enumerated MSC card.
 */
#include "sdio.h"

static struct sdio_driver_t *g_saved_sdio_drv;
static struct msc_card *g_saved_card;

int sdio_register_driver(struct sdio_driver_t *drv)
{
    g_saved_sdio_drv = drv;

    /* Auto-probe if the WiFi adapter already supplied a card. */
    if (g_saved_card != NULL && drv->probe != NULL) {
        return drv->probe(g_saved_card);
    }
    return 0;
}

void sdio_bus_card_add(struct mmc_card *card)
{
    g_saved_card = card;

    if (g_saved_sdio_drv != NULL && g_saved_sdio_drv->probe != NULL) {
        (void)g_saved_sdio_drv->probe(card);
    }
}

int sdio_bus_probe(struct mmc_card *card)
{
    if (card == NULL) {
        return -1;
    }

    g_saved_card = card;
    if (g_saved_sdio_drv != NULL && g_saved_sdio_drv->probe != NULL) {
        return g_saved_sdio_drv->probe(card);
    }
    return -1;
}

int sdio_bus_remove(struct mmc_card *card)
{
    int ret = -1;

    if (g_saved_sdio_drv != NULL && g_saved_sdio_drv->remove != NULL) {
        ret = g_saved_sdio_drv->remove(card);
    }
    if (g_saved_card == card) {
        g_saved_card = NULL;
    }
    return ret;
}

