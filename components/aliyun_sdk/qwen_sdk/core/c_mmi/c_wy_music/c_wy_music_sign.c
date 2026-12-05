/*
 * Copyright 2025 Alibaba Group Holding Ltd.

 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at

 *     http://www.apache.org/licenses/LICENSE-2.0

 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/rsa.h"
#include "mbedtls/sha256.h"
#include "mbedtls/base64.h"

#include "c_utils.h"
#include "c_wy_music.h"

static uint8_t _log_level = UTIL_LOG_LV_INFO;

typedef struct _wy_music_sign_info_t {
    rsa_keys_t keys;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context ctr_drbg;
    mbedtls_rsa_context ctx;
    uint8_t inited;

    char device_info[256];
} wy_music_sign_info_t;

static wy_music_sign_info_t *_sign_info = NULL;

int32_t c_wy_music_load_keys(uint8_t *keys)
{
    int32_t ret = 0;

    if (_sign_info && _sign_info->inited) {
        UTIL_LOG_D("inited already, free first");
        mbedtls_ctr_drbg_free(&_sign_info->ctr_drbg);
        mbedtls_entropy_free(&_sign_info->entropy);
        mbedtls_rsa_free(&_sign_info->ctx);
        _sign_info->inited = 0;
    }

    if (_sign_info == NULL) {
        _sign_info = util_malloc(sizeof(wy_music_sign_info_t));
        if (_sign_info == NULL) {
            UTIL_LOG_E("malloc failed");
            return UTIL_ERR_NO_MEMORY;
        }
    }

    // load _sign_info->keys
    memcpy(&_sign_info->keys, keys, sizeof(rsa_keys_t));

    // UTIL_LOG_H("key_m", _sign_info->keys.key_m, 256);
    // UTIL_LOG_H("key_e", _sign_info->keys.key_e, 3);
    // UTIL_LOG_H("key_pe", _sign_info->keys.key_pe, 256);
    // UTIL_LOG_H("key_p1", _sign_info->keys.key_p1, 128);
    // UTIL_LOG_H("key_p2", _sign_info->keys.key_p2, 128);
    // UTIL_LOG_H("key_e1", _sign_info->keys.key_e1, 128);
    // UTIL_LOG_H("key_e2", _sign_info->keys.key_e2, 128);
    // UTIL_LOG_H("key_c", _sign_info->keys.key_c, 128);

    /* 1. init structure */
    mbedtls_entropy_init(&_sign_info->entropy);
    mbedtls_ctr_drbg_init(&_sign_info->ctr_drbg);
    mbedtls_rsa_init(&_sign_info->ctx);

    /* 2. update seed with we own interface ported */
    UTIL_LOG_D("Seeding the random number generator...");
    ret = mbedtls_ctr_drbg_seed(&_sign_info->ctr_drbg, mbedtls_entropy_func, &_sign_info->entropy,
                               NULL, 0);
    if(ret != 0) {
        UTIL_LOG_E("mbedtls_ctr_drbg_seed failed %d(-0x%04x)", ret, -ret);
        goto exit;
    }

    /* 3. generate an RSA keypair */
    UTIL_LOG_D( "Generate RSA keypair..." );
    ret = mbedtls_mpi_read_binary(&_sign_info->ctx.private_N, (unsigned char *)_sign_info->keys.key_m, sizeof(_sign_info->keys.key_m)) ||
        mbedtls_mpi_read_binary(&_sign_info->ctx.private_E, (unsigned char *)_sign_info->keys.key_e, sizeof(_sign_info->keys.key_e)) ||
        mbedtls_mpi_read_binary(&_sign_info->ctx.private_D, (unsigned char *)_sign_info->keys.key_pe, sizeof(_sign_info->keys.key_pe)) ||
        mbedtls_mpi_read_binary(&_sign_info->ctx.private_P, (unsigned char *)_sign_info->keys.key_p1, sizeof(_sign_info->keys.key_p1)) ||
        mbedtls_mpi_read_binary(&_sign_info->ctx.private_Q, (unsigned char *)_sign_info->keys.key_p2, sizeof(_sign_info->keys.key_p2)) ||
        mbedtls_mpi_read_binary(&_sign_info->ctx.private_DP, (unsigned char *)_sign_info->keys.key_e1, sizeof(_sign_info->keys.key_e1)) ||
        mbedtls_mpi_read_binary(&_sign_info->ctx.private_DQ, (unsigned char *)_sign_info->keys.key_e2, sizeof(_sign_info->keys.key_e2)) ||
        mbedtls_mpi_read_binary(&_sign_info->ctx.private_QP, (unsigned char *)_sign_info->keys.key_c, sizeof(_sign_info->keys.key_c));
    if(ret != 0) {
        UTIL_LOG_E("read_binary failed");
        goto exit;
    }
    ret = mbedtls_rsa_import(&_sign_info->ctx, &_sign_info->ctx.private_N, &_sign_info->ctx.private_P, &_sign_info->ctx.private_Q, &_sign_info->ctx.private_D, &_sign_info->ctx.private_E);
    if(ret != 0) {
        UTIL_LOG_E("import failed");
        goto exit;
    }
    ret = mbedtls_rsa_complete(&_sign_info->ctx);
    if(ret != 0) {
        UTIL_LOG_W("no wy_music keys");
        goto exit;
    }

    _sign_info->inited = 1;
    return UTIL_SUCCESS;

exit:
    /* 6. release structure */
    mbedtls_ctr_drbg_free(&_sign_info->ctr_drbg);
    mbedtls_entropy_free(&_sign_info->entropy);
    mbedtls_rsa_free(&_sign_info->ctx);
    _sign_info->inited = 0;

    return UTIL_ERR_INIT_FAIL;
}

// int32_t wy_music_rsa_deinit(void)
// {
//     if (_sign_info) {
//         if (_sign_info->inited) {
//             mbedtls_ctr_drbg_free(&_sign_info->ctr_drbg);
//             mbedtls_entropy_free(&_sign_info->entropy);
//             mbedtls_rsa_free(&_sign_info->ctx);
//         }
//         util_free(_sign_info);
//     }

//     return UTIL_SUCCESS;
// }

static uint16_t _get_sign_str(char *sign_str, uint32_t sign_str_len, char *token, char *bizcontent, uint64_t timestamp)
{
    uint16_t offset = 0;
    uint8_t *app_id;

    if (token) {
        offset = snprintf(sign_str, sign_str_len, "accessToken=%s&", token);
    }

    app_id = c_wy_music_app_id();
    if (app_id) {
        offset += snprintf(sign_str + offset, sign_str_len - offset, "appId=%s&", hex_str(app_id, WY_MUSIC_APP_ID_SIZE));
    }

    if (bizcontent) {
        offset += snprintf(sign_str + offset, sign_str_len - offset, "bizContent=%s&", bizcontent);
    }

    offset += snprintf(sign_str + offset, sign_str_len - offset, "device=%s", c_wy_music_device_info());
    offset += snprintf(sign_str + offset, sign_str_len - offset, "&signType=RSA_SHA256");
    offset += snprintf(sign_str + offset, sign_str_len - offset, "&timestamp=%" PRId64, timestamp);

    return offset;
}

static int32_t _sha256_with_rsa(char *sign_str, uint16_t sign_str_len, uint8_t sign[WY_MUSIC_SIGN_SIZE])
{
    int32_t err;
    uint8_t sha256[32];

    if (_sign_info == NULL || _sign_info->inited == 0) {
        UTIL_LOG_E("rsa no inited");
        return -UTIL_ERR_INIT_FAIL;
    }

    err = mbedtls_sha256((const unsigned char *)sign_str, sign_str_len, sha256, 0);
    if (err) {
        UTIL_LOG_E("sha256 err %d", err);
        return -UTIL_ERR_FAIL;
    }
    // UTIL_LOG_H("sha256", sha256, 32);

    UTIL_LOG_D("start sign");
    err = mbedtls_rsa_pkcs1_sign(&_sign_info->ctx, mbedtls_ctr_drbg_random, &_sign_info->ctr_drbg, MBEDTLS_MD_SHA256, 32, (uint8_t *)sha256, sign);
    if(err) {
        UTIL_LOG_E("rsa sign failed %d(-0x%04x)", err, -err);
        return -UTIL_ERR_FAIL;
    }
    UTIL_LOG_D("sign ok");

    /* show sign result */
    UTIL_LOG_H("sign", sign, WY_MUSIC_SIGN_SIZE);

    return UTIL_SUCCESS;
}

char *wy_music_sign_rsa(char *token, char *biz_str, int64_t timestamp)
{
    static char _sign_base64[(WY_MUSIC_SIGN_SIZE / 3 + 1) * 4 + 1] = { 0 };
    uint8_t *sign;
    char *sign_str;
    uint16_t str_len = 600;
    size_t base64_len;
    int32_t err;

    sign = util_malloc(WY_MUSIC_SIGN_SIZE);
    if (sign == NULL) {
        UTIL_LOG_E("malloc sign failed");
        return NULL;
    }
    sign_str = util_malloc(str_len);
    if (sign_str == NULL) {
        UTIL_LOG_E("malloc sign_str failed");
        util_free(sign);
        return NULL;
    }
    memset(sign_str, 0, str_len);

    str_len = _get_sign_str(sign_str, str_len, token, biz_str, timestamp);
    UTIL_LOG_D("sign_str[%d] %s", str_len, sign_str);

    _sha256_with_rsa(sign_str, str_len, sign);
    util_free(sign_str);

    err = mbedtls_base64_encode((uint8_t *)_sign_base64, sizeof(_sign_base64), &base64_len, sign, WY_MUSIC_SIGN_SIZE);
    if (err) {
        UTIL_LOG_E("mbedtls_base64_encode failed, -0x%04x", -err);
        util_free(sign);
        return NULL;
    }
    UTIL_LOG_D("base64_len[" PRI_SIZET "]", base64_len);
    util_free(sign);

    return _sign_base64;
}
