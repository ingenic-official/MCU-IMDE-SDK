/*
 * Copyright 2025 Alibaba Group Holding Ltd.

 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at

 *     http: *www.apache.org/licenses/LICENSE-2.0

 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "c_protocols.h"

#include "mbedtls/error.h"
#include "mbedtls/debug.h"

// static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;
extern uint8_t _log_level;

void my_debug(void *ctx, int level, const char *file, int line, const char *str) {
    (void)ctx;
    printf("[%d]Debug: %s:%04d: %s", level, file, line, str);
}

int32_t mbedtls_init_client(mbedtls_client_info_t *client, char *host)
{
    int32_t err;

    if (client == NULL) {
        UTIL_LOG_E("client null");
        return UTIL_ERR_INVALID_PARAM;
    }
    client->ssl = util_malloc(sizeof(mbedtls_ssl_context));
    client->conf = util_malloc(sizeof(mbedtls_ssl_config));
    client->entropy = util_malloc(sizeof(mbedtls_entropy_context));
    client->ctr_drbg = util_malloc(sizeof(mbedtls_ctr_drbg_context));
    client->cacert = util_malloc(sizeof(mbedtls_x509_crt));
    client->server_fd = util_malloc(sizeof(mbedtls_net_context));

    if (client->ssl == NULL || client->conf == NULL || client->entropy == NULL ||
        client->ctr_drbg == NULL || client->cacert == NULL || client->server_fd == NULL) {
        UTIL_LOG_E("client malloc failed");
        mbedtls_deinit_client(client);
        return UTIL_ERR_NO_MEMORY;
    }
    UTIL_LOG_D("init %p/%p", client, client->ssl);

// #ifdef CONFIG_MBEDTLS_SSL_PROTO_TLS1_3
//     psa_status_t status = psa_crypto_init();
//     if (status != PSA_SUCCESS) {
//         UTIL_LOG_E("Failed to initialize PSA crypto, returned %d", (int) status);
//         return UTIL_ERR_FAIL;
//     }
// #endif

    UTIL_LOG_D("Seeding the random number generator");
    mbedtls_ctr_drbg_init(client->ctr_drbg);   // 初始化伪随机数算法
    mbedtls_entropy_init(client->entropy);
    err = mbedtls_ctr_drbg_seed(client->ctr_drbg, mbedtls_entropy_func, client->entropy, NULL, 0);
    if (err) {
        UTIL_LOG_E("mbedtls_ctr_drbg_seed err -0x%04x", (uint32_t)-err);
        mbedtls_deinit_client(client);
        return UTIL_ERR_FAIL;
    }

    UTIL_LOG_D("Attaching the certificate bundle...");
    mbedtls_x509_crt_init(client->cacert);     // 初始化证书
    err = mbedtls_x509_crt_parse(client->cacert, (const uint8_t *)client->ca_data, strlen(client->ca_data) + 1);
    if(err < 0) {
        UTIL_LOG_E("mbedtls_x509_crt_parse err -0x%04x", (uint32_t)-err);
        mbedtls_deinit_client(client);
        return UTIL_ERR_FAIL;
    }
#if 0   // for debug
    mbedtls_x509_crt *current = client->cacert;
    while (current != NULL) {
        char subject[1024];
        mbedtls_x509_dn_gets(subject, sizeof(subject), &current->subject);
        // UTIL_LOG_I("Loaded certificate subject: %s", subject);
        current = current->next;
    }
    // uint32_t flags = 0;
    // int ret = mbedtls_x509_crt_verify(crt, client->cacert, NULL, NULL, &flags, NULL, NULL);
    // if (ret != 0) {
    //     UTIL_LOG_E("Certificate verification failed with flags: 0x%08X", flags);
    // } else {
    //     UTIL_LOG_E("Certificate verified successfully.");
    // }
#endif

    UTIL_LOG_D("Setting up the SSL/TLS structure...");
    mbedtls_ssl_config_init(client->conf);
    err = mbedtls_ssl_config_defaults(client->conf,
                                    MBEDTLS_SSL_IS_CLIENT,
                                    MBEDTLS_SSL_TRANSPORT_STREAM,
                                    MBEDTLS_SSL_PRESET_DEFAULT);
    if (err) {
        UTIL_LOG_E("mbedtls_ssl_config_defaults err %d", err);
        mbedtls_deinit_client(client);
        return UTIL_ERR_FAIL;
    }

    mbedtls_ssl_conf_authmode(client->conf, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(client->conf, client->cacert, NULL);
    mbedtls_ssl_conf_rng(client->conf, mbedtls_ctr_drbg_random, client->ctr_drbg);

    // for debug
    // mbedtls_ssl_conf_dbg(client->conf, my_debug, NULL);
    // mbedtls_debug_set_threshold(3); // 设置调试级别

    /* Hostname set here should match CN in server certificate */
    UTIL_LOG_D("Setting hostname for TLS session...");
    mbedtls_ssl_init(client->ssl);
    err = mbedtls_ssl_set_hostname(client->ssl, host);
    if(err) {
        UTIL_LOG_E("mbedtls_ssl_set_hostname err -0x%04x", (uint32_t)-err);
        mbedtls_deinit_client(client);
        return UTIL_ERR_INVALID_PARAM;
    }

    err = mbedtls_ssl_setup(client->ssl, client->conf);
    
    if (err) {
        UTIL_LOG_E("mbedtls_ssl_setup err -0x%04x", (uint32_t)-err);
        mbedtls_deinit_client(client);
        return UTIL_ERR_FAIL;
    }

    mbedtls_net_init(client->server_fd);

    return UTIL_SUCCESS;
}

int32_t mbedtls_deinit_client(mbedtls_client_info_t *client)
{
    if (client == NULL) {
        UTIL_LOG_E("client null");
        return UTIL_ERR_INVALID_PARAM;
    }

    if (client->ssl) {
        UTIL_LOG_D("Closing the connection... %p/%p", client, client->ssl);
        mbedtls_ssl_close_notify(client->ssl);
        mbedtls_ssl_free(client->ssl);
        util_free(client->ssl);
        client->ssl = NULL;
    }
    if (client->conf) {
        mbedtls_ssl_config_free(client->conf);
        util_free(client->conf);
        client->conf = NULL;
    }
    if (client->entropy) {
        mbedtls_entropy_free(client->entropy);
        util_free(client->entropy);
        client->entropy = NULL;
    }
    if (client->ctr_drbg) {
        mbedtls_ctr_drbg_free(client->ctr_drbg);
        util_free(client->ctr_drbg);
        client->ctr_drbg = NULL;
    }
    if (client->cacert) {
        mbedtls_x509_crt_free(client->cacert);
        util_free(client->cacert);
        client->cacert = NULL;
    }
    if (client->server_fd) {
        mbedtls_net_free(client->server_fd);
        util_free(client->server_fd);
        client->server_fd = NULL;
    }

    return UTIL_SUCCESS;
}

int32_t mbedtls_connect(mbedtls_client_info_t *client, char *host, char *port)
{
    int flags;
    int32_t err;

    UTIL_LOG_D("Connecting to %s:%s...", host, port);
    err = mbedtls_net_connect(client->server_fd, host, port, MBEDTLS_NET_PROTO_TCP);
    if (err) {
        UTIL_LOG_E("mbedtls_net_connect err -0x%04x", (uint32_t)-err);
        // mbedtls_deinit_client(client);
        return UTIL_ERR_FAIL;
    }

    UTIL_LOG_D("Connected.");
    mbedtls_ssl_set_bio(client->ssl, client->server_fd, mbedtls_net_send, mbedtls_net_recv, NULL);

    UTIL_LOG_D("Performing the SSL/TLS handshake...");
    while ((err = mbedtls_ssl_handshake(client->ssl)) != 0) {
        if (err != MBEDTLS_ERR_SSL_WANT_READ && err != MBEDTLS_ERR_SSL_WANT_WRITE) {
            UTIL_LOG_E("mbedtls_ssl_handshake returned -0x%04x", (uint32_t)-err);
            // mbedtls_deinit_client(client);
            return UTIL_ERR_FAIL;
        }
    }

    UTIL_LOG_D("Verifying peer X.509 certificate...");
    if ((flags = mbedtls_ssl_get_verify_result(client->ssl)) != 0) {
        /* In real life, we probably want to close connection if ret != 0 */
        UTIL_LOG_W("Failed to verify peer certificate!");
        char response[512];
        memset(response, 0, sizeof(response));
        mbedtls_x509_crt_verify_info(response, sizeof(response), "  ! ", flags);
        UTIL_LOG_W("verification info: %s", response);
        // mbedtls_deinit_client(client);
        return UTIL_ERR_FAIL;
    } else {
        UTIL_LOG_D("Certificate verified.");
    }
    UTIL_LOG_D("Cipher suite is %s", mbedtls_ssl_get_ciphersuite(client->ssl));

    return UTIL_SUCCESS;
}

int32_t mbedtls_disconnect(mbedtls_client_info_t *client)
{
    // 关闭套接字
    mbedtls_ssl_close_notify(client->ssl);

    UTIL_LOG_D("done");
    return UTIL_SUCCESS;
}

uint32_t mbedtls_send_request(mbedtls_ssl_context *ssl, uint8_t *request, uint32_t len, int32_t *err)
{
    size_t written_bytes = 0;

    do {
        *err = mbedtls_ssl_write(ssl, (const unsigned char *)request + written_bytes,
                                len - written_bytes);
        if (*err >= 0) {
            // UTIL_LOG_D("%d bytes written", *err);
            written_bytes += *err;
            *err = 0;
        } else if (*err != MBEDTLS_ERR_SSL_WANT_WRITE && *err != MBEDTLS_ERR_SSL_WANT_READ) {
            UTIL_LOG_E("mbedtls_ssl_write returned -0x%04x", (uint32_t)-*err);
            return 0;
        }
    } while (written_bytes < len);

    return written_bytes;
}

uint32_t mbedtls_recv_response(mbedtls_ssl_context *ssl, uint8_t *response, uint32_t len, int32_t *err)
{
    // uint8_t recv_count = 0;
    do {
        *err = mbedtls_ssl_read(ssl, (unsigned char *)response, len);

#if CONFIG_MBEDTLS_SSL_PROTO_TLS1_3 && CONFIG_MBEDTLS_CLIENT_SSL_SESSION_TICKETS
        if (ret == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) {
            UTIL_LOG_D("got session ticket in TLS 1.3 connection, retry read");
            continue;
        }
#endif // CONFIG_MBEDTLS_SSL_PROTO_TLS1_3 && CONFIG_MBEDTLS_CLIENT_SSL_SESSION_TICKETS

        if (*err <= 0) {
            if (*err == MBEDTLS_ERR_SSL_WANT_READ || *err == MBEDTLS_ERR_SSL_WANT_WRITE) {
                UTIL_LOG_I("more");
                continue;
            } else if (*err == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) {
                UTIL_LOG_E("MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY");
                return 0;
            } else if (*err < 0) {
                UTIL_LOG_E("mbedtls_ssl_read err -0x%04x", (uint32_t)-*err);
                return 0;
            } else if (*err == 0) {
                UTIL_LOG_I("connection closed");
                return 0;
            }
        } else {
            uint32_t recv_size = *err;
            *err = 0;
            // UTIL_LOG_I("recv[%d]", recv_size);
            // response[recv_size+1] = '\0';
            // UTIL_LOG_D("recv[%d][%s]", recv_size, response);
            return recv_size;
        }
    } while(1);
}
