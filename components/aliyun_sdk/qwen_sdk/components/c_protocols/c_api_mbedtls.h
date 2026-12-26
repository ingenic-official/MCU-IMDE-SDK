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

#ifndef _C_API_MBEDTLS_H_
#define _C_API_MBEDTLS_H_

#include "c_utils.h"

#ifdef JZ_FREERTOS
#include "mbedtls/config.h"
#include "mbedtls/ssl.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/net_sockets.h"
#include "mbedtls/entropy.h"
#else
//#include "mbedtls/mbedtls_config.h"
#include "mbedtls/ssl.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/net_sockets.h"
#include "mbedtls/entropy.h"
#endif

#define DEFAULT_SSL_PORT        "443"
#define DEFAULT_HTTP_PORT       "80"

typedef struct _mbedtls_client_info_t {
    mbedtls_ssl_context *ssl;
    mbedtls_ssl_config *conf;
    mbedtls_entropy_context *entropy;
    mbedtls_ctr_drbg_context *ctr_drbg;
    mbedtls_x509_crt *cacert;
    mbedtls_net_context *server_fd;
    char *ca_data;
} mbedtls_client_info_t;

int32_t mbedtls_init_client(mbedtls_client_info_t *client, char *host);
int32_t mbedtls_deinit_client(mbedtls_client_info_t *client);
int32_t mbedtls_connect(mbedtls_client_info_t *client, char *host, char *port);
int32_t mbedtls_disconnect(mbedtls_client_info_t *client);

uint32_t mbedtls_send_request(mbedtls_ssl_context *ssl, uint8_t *request, uint32_t len, int32_t *err);
uint32_t mbedtls_recv_response(mbedtls_ssl_context *ssl, uint8_t *response, uint32_t len, int32_t *err);


#endif
