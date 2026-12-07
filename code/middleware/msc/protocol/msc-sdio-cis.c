/*
 * Copyright (c) 2021, Ingenic Semiconductor
 *
 */
#include <common/im_utils.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <im_config.h>
#include "msc-sdio.h"
#include "msc-sdio-cis.h"

//#define MSC_DEBUG

#ifdef MSC_DEBUG
#define MSC_DBG(...)                    printf("[SDIO] Debug:"), printf(__VA_ARGS__)
#define MSC_WARN(...)                   printf("[SDIO] Warn:"), printf(__VA_ARGS__)
#define MSC_ERR(...)                    printf("[SDIO] Error:"), printf(__VA_ARGS__)
#else
#define MSC_DBG(...)
#define MSC_WARN(...)
#define MSC_ERR(...)                    printf("[SDIO] Error:"), printf(__VA_ARGS__)
#endif


static error_code_t cistpl_vers_1(struct msc_card *card,
            struct sdio_func *func, const unsigned char *buf, unsigned size)
{
    unsigned i, nr_strings;
    char **buffer, *string;

    /*
     * Find all null-terminated (including zero length) strings in
     * the TPLLV1_INFO field. Trailing garbage is ignored.
     */
    buf += 2;
    size -= 2;

    nr_strings = 0;
    for (i = 0; i < size; i++) {
        if (buf[i] == 0xff)
            break;
        if (buf[i] == 0)
            nr_strings++;
    }
    if (nr_strings == 0)
        return IM_OK;

    size = i;

    buffer = malloc(sizeof(char *) * nr_strings + size);
    if (buffer == NULL)
        return IM_ERR_NO_MEMORY;

    string = (char *)(buffer + nr_strings);

    for (i = 0; i < nr_strings; i++) {
        buffer[i] = string;
        strcpy(string, (const char *)buf);
        string += strlen((const char *)string) + 1;
        buf += strlen((const char *)buf) + 1;
    }

    if (func) {
        func->num_info = nr_strings;
        func->info = (const char **)buffer;
    } else {
        card->num_info = nr_strings;
        card->info = (const char **)buffer;
    }

    return IM_OK;
}

static error_code_t cistpl_manfid(struct msc_card *card, struct sdio_func *func,
            const unsigned char *buf, unsigned size)
{
    unsigned int vendor, device;

    (void)size;

    /* TPLMID_MANF */
    vendor = buf[0] | (buf[1] << 8);

    /* TPLMID_CARD */
    device = buf[2] | (buf[3] << 8);

    if (func) {
        func->vendor = vendor;
        func->device = device;
    } else {
        card->cis.vendor = vendor;
        card->cis.device = device;
    }

    return IM_OK;
}


static const unsigned char speed_val[16] =
    { 0, 10, 12, 13, 15, 20, 25, 30, 35, 40, 45, 50, 55, 60, 70, 80 };
static const unsigned int speed_unit[8] =
    { 10000, 100000, 1000000, 10000000, 0, 0, 0, 0 };


typedef error_code_t (tpl_parse_t)(struct msc_card *, struct sdio_func *,
                                   const unsigned char *, unsigned);

struct cis_tpl {
    unsigned char code;
    unsigned char min_size;
    tpl_parse_t *parse;
};

static error_code_t cis_tpl_parse(struct msc_card *card, struct sdio_func *func,
            const char *tpl_descr,
            const struct cis_tpl *tpl, int tpl_count,
            unsigned char code,
            const unsigned char *buf, unsigned int size,
            bool *queue_out)
{
    int i;
    error_code_t status = IM_OK;

    if (queue_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *queue_out = false;

    /* look for a matching code in the table */
    for (i = 0; i < tpl_count; i++, tpl++) {
        if (tpl->code == code)
            break;
    }

    if (i < tpl_count) {
        if (size >= tpl->min_size) {
            if (tpl->parse != NULL)
                status = tpl->parse(card, func, buf, size);
            else
                *queue_out = true; /* known tuple, not parsed */
            if (status == IM_ERR_NOT_FOUND) {
                status = IM_OK;
                *queue_out = true;
            }

        } else {
            /* invalid tuple */
            status = IM_ERR_INVALID_PARAM;
        }

        if (status != IM_OK) {
            printf("%s: bad %s tuple 0x%02x (%u bytes)\n", card->host->name, tpl_descr, code, size);
        }
    } else {
        /* unknown tuple */
        *queue_out = true;
        printf("%s: queuing unknown %s tuple 0x%02x (%u bytes)\n",
               card->host->name, tpl_descr, code, size);
    }

    return status;
}

static error_code_t cistpl_funce_common(struct msc_card *card,
            struct sdio_func *func,
            const unsigned char *buf, unsigned size)
{
    (void)size;

    /* Only valid for the common CIS (function 0) */
    if (func)
        return IM_ERR_INVALID_PARAM;

    /* TPLFE_FN0_BLK_SIZE */
    card->cis.blksize = buf[1] | (buf[2] << 8);

    /* TPLFE_MAX_TRAN_SPEED */
    card->cis.max_dtr = speed_val[(buf[3] >> 3) & 15] * speed_unit[buf[3] & 7];

    return IM_OK;
}

static error_code_t cistpl_funce_func(struct msc_card *card,
            struct sdio_func *func,
            const unsigned char *buf, unsigned size)
{
    unsigned vsn;
    unsigned min_size;

    (void)card;

    /* Only valid for the individual function's CIS (1-7) */
    if (!func)
        return IM_ERR_INVALID_PARAM;

    /*
     * This tuple has a different length depending on the SDIO spec
     * version.
     */
    vsn = func->card->cccr.sdio_version;
    min_size = (vsn == SDIO_SDIO_REV_1_00) ? 28 : 42;

    if (size < min_size)
        return IM_ERR_INVALID_PARAM;

    /* TPLFE_MAX_BLK_SIZE */
    func->max_blksize = buf[12] | (buf[13] << 8);

    /* TPLFE_ENABLE_TIMEOUT_VAL, present in ver 1.1 and above */
    if (vsn > SDIO_SDIO_REV_1_00)
        func->enable_timeout = (buf[28] | (buf[29] << 8)) * 10;
    else
        func->enable_timeout = 1000; /* default: 1000 msec */

    return IM_OK;
}

/*
 * Known TPLFE_TYPEs table for CISTPL_FUNCE tuples.
 *
 * Note that, unlike PCMCIA, CISTPL_FUNCE tuples are not parsed depending
 * on the TPLFID_FUNCTION value of the previous CISTPL_FUNCID as on SDIO
 * TPLFID_FUNCTION is always hardcoded to 0x0C.
 */
static const struct cis_tpl cis_tpl_funce_list[] = {
    {   0x00,   4,      cistpl_funce_common             },
    {   0x01,   0,      cistpl_funce_func               },
    {   0x04,   1+1+6,  NULL /* CISTPL_FUNCE_LAN_NODE_ID */ },
};

static error_code_t cistpl_funce(struct msc_card *card, struct sdio_func *func,
            const unsigned char *buf, unsigned size)
{
    if (size < 1)
        return IM_ERR_INVALID_PARAM;

    bool queue;
    error_code_t status = cis_tpl_parse(card, func, "CISTPL_FUNCE",
        cis_tpl_funce_list, ARRAY_SIZE(cis_tpl_funce_list),
        buf[0], buf, size, &queue);
    return status != IM_OK ? status : (queue ? IM_ERR_NOT_FOUND : IM_OK);
}


/* Known TPL_CODEs table for CIS tuples */
static const struct cis_tpl cis_tpl_list[] = {
    {   0x15,   3,  cistpl_vers_1       },
    {   0x20,   4,  cistpl_manfid       },
    {   0x21,   2,  NULL /* cistpl_funcid */ },
    {   0x22,   0,  cistpl_funce        },
};

static error_code_t sdio_read_cis(struct msc_card *card,
                                  struct sdio_func *func)
{
    error_code_t status = IM_OK;
    struct sdio_func_tuple *this, **prev;
    unsigned i, ptr = 0;

    /*
     * Note that this works for the common CIS (function number 0) as
     * well as a function's CIS * since SDIO_CCCR_CIS and SDIO_FBR_CIS
     * have the same offset.
     */
    for (i = 0; i < 3; i++) {
        unsigned char x, fn;

        if (func)
            fn = func->num;
        else
            fn = 0;

        status = sdio_io_rw_direct(card, false, 0,
            SDIO_FBR_BASE(fn) + SDIO_FBR_CIS + i, 0, &x);
        if (status != IM_OK)
            return status;

        ptr |= x << (i * 8);
    }

    if (func)
        prev = &func->tuples;
    else
        prev = &card->tuples;

    assert(!*prev);

    do {
        unsigned char tpl_code, tpl_link;

        status = sdio_io_rw_direct(card, false, 0, ptr++, 0, &tpl_code);
        if (status != IM_OK)
            break;

        /* 0xFF means we're done */
        if (tpl_code == 0xFF)
            break;

        /* NULL entries have no link field or data */
        if (tpl_code == 0x00)
            continue;

        status = sdio_io_rw_direct(card, false, 0, ptr++, 0, &tpl_link);
        if (status != IM_OK)
            break;

        /* a size of 0xFF alsa means we're done */
        if (tpl_link == 0xFF)
            break;

        this = malloc(sizeof(*this) + tpl_link);
        if (!this)
            return IM_ERR_NO_MEMORY;

        for (i = 0; i < tpl_link; i++) {
            status = sdio_io_rw_direct(card, false, 0, ptr + i, 0,
                                       &this->data[i]);
            if (status != IM_OK)
                break;
        }
        if (status != IM_OK) {
            free(this);
            break;
        }

        /* Try to parse this CIS tuple */
        bool queue;
        status = cis_tpl_parse(card, func, "CIS",
                cis_tpl_list, ARRAY_SIZE(cis_tpl_list),
                tpl_code, this->data, tpl_link, &queue);
        if (status == IM_OK && queue) {
            /*
             * The tuple is unknown or known but not parsed.
             * Queue the tuple for the function driver.
             */
            this->next = NULL;
            this->code = tpl_code;
            this->size = tpl_link;
            *prev = this;
            prev = &this->next;

        } else {
            /*
             * We don't need the tuple anymore if it was
             * successfully parsed by the SDIO core or if it is
             * not going to be queued for a driver.
             */
            free(this);
        }

        if (status != IM_OK)
            break;

        ptr += tpl_link;
    } while (status == IM_OK);

    /*
     * Link in all unknown tuples found in the common CIS so that
     * drivers don't have to go digging in two places.
     */
    if (func)
        *prev = card->tuples;

    return status;
}


error_code_t sdio_read_common_cis(struct msc_card *card)
{
    return sdio_read_cis(card, NULL);
}

void sdio_free_common_cis(struct msc_card *card)
{
    struct sdio_func_tuple *tuple, *victim;

    tuple = card->tuples;

    while (tuple) {
        victim = tuple;
        tuple = tuple->next;
        free(victim);
    }

    card->tuples = NULL;
    free((void *)card->info);
    card->info = NULL;
    card->num_info = 0U;
}

error_code_t sdio_read_func_cis(struct sdio_func *func)
{
    error_code_t status;

    status = sdio_read_cis(func->card, func);
    if (status != IM_OK)
        return status;

    /*
     * Vendor/device id is optional for function CIS, so
     * copy it from the card structure as needed.
     */
    if (func->vendor == 0) {
        func->vendor = func->card->cis.vendor;
        func->device = func->card->cis.device;
    }

    return IM_OK;
}

void sdio_free_func_cis(struct sdio_func *func)
{
    struct sdio_func_tuple *tuple, *victim;

    tuple = func->tuples;

    while (tuple && tuple != func->card->tuples) {
        victim = tuple;
        tuple = tuple->next;
        free(victim);
    }

    func->tuples = NULL;
    free((void *)func->info);
    func->info = NULL;
    func->num_info = 0U;
}
