#ifndef IM_URL_AUDIO_TRANSPORT_HTTP_H
#define IM_URL_AUDIO_TRANSPORT_HTTP_H

#include <stddef.h>
#include <stdint.h>

#include "c_ca_data.h"
#include "mbedtls/config.h"
#ifndef MBEDTLS_BIGNUM_C
#define MBEDTLS_BIGNUM_C
#endif
#include "mbedtls/net_sockets.h"
#include "mbedtls/ssl.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/x509_crt.h"

#include "url_audio_service.h"
#include "internal/url_audio_common.h"

typedef enum {
    URL_AUDIO_HTTP_SCHEME_HTTP = 0,
    URL_AUDIO_HTTP_SCHEME_HTTPS,
} url_audio_http_scheme_t;

typedef struct {
    url_audio_http_scheme_t scheme;
    char host[URL_AUDIO_HTTP_HOST_MAX_LEN];
    char port[URL_AUDIO_HTTP_PORT_MAX_LEN];
    char path[URL_AUDIO_HTTP_PATH_MAX_LEN];
} url_audio_http_url_info_t;

typedef struct {
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config conf;
    mbedtls_ctr_drbg_context ctr_drbg;
    mbedtls_entropy_context entropy;
    mbedtls_x509_crt cacert;
    mbedtls_net_context server_fd;
    uint8_t inited;
} url_audio_tls_client_t;

typedef struct {
    url_audio_http_url_info_t url;
    int socket_fd;
    int status_code;
    int content_length;
    int received_body;
    int last_transport_error;
    int chunk_bytes_left;
    uint8_t header_parsed;
    uint8_t chunked;
    uint8_t chunk_finished;
    uint8_t use_tls;
    const char *ca_data;
    url_audio_tls_client_t tls;
    uint8_t raw_buf[URL_AUDIO_HTTP_RAW_BUFFER_SIZE];
    size_t raw_pos;
    size_t raw_len;
} url_audio_http_client_t;

void url_audio_http_client_init(url_audio_http_client_t *client);
void url_audio_http_client_bind_default(url_audio_http_client_t *client,
                                        url_audio_http_client_if_t *client_if);
int url_audio_http_open(void *handle, const char *url);
int url_audio_http_read(void *handle, uint8_t *buf, size_t len);
int url_audio_http_close(void *handle);
int url_audio_http_get_content_length(void *handle);

#endif
