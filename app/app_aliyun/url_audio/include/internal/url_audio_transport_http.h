/**
 * @file url_audio_transport_http.h
 * @brief HTTP and HTTPS client interface for streaming audio.
 */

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

/** @brief Supported schemes for audio URLs. */
typedef enum {
    URL_AUDIO_HTTP_SCHEME_HTTP = 0,
    URL_AUDIO_HTTP_SCHEME_HTTPS,
} url_audio_http_scheme_t;

/** @brief Parsed URL scheme, host, port, and request path. */
typedef struct {
    url_audio_http_scheme_t scheme;
    char host[URL_AUDIO_HTTP_HOST_MAX_LEN];
    char port[URL_AUDIO_HTTP_PORT_MAX_LEN];
    char path[URL_AUDIO_HTTP_PATH_MAX_LEN];
} url_audio_http_url_info_t;

/** @brief TLS connection and certificate verification context. */
typedef struct {
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config conf;
    mbedtls_ctr_drbg_context ctr_drbg;
    mbedtls_entropy_context entropy;
    mbedtls_x509_crt cacert;
    mbedtls_net_context server_fd;
    uint8_t inited; /**< 1 when TLS resources are initialized; 0 otherwise. */
} url_audio_tls_client_t;

/** @brief Connection, response state, and buffered transport data. */
typedef struct {
    url_audio_http_url_info_t url;
    int socket_fd;
    int status_code;
    int content_length; /**< Response body length in bytes, or -1 if unknown. */
    int received_body;
    int last_transport_error;
    int chunk_bytes_left;
    uint8_t header_parsed; /**< 1 after response headers are parsed; 0 otherwise. */
    uint8_t chunked; /**< 1 for chunked transfer encoding; 0 otherwise. */
    uint8_t chunk_finished; /**< 1 after the terminating chunk; 0 otherwise. */
    uint8_t use_tls; /**< 1 for HTTPS; 0 for HTTP. */
    const char *ca_data;
    url_audio_tls_client_t tls;
    uint8_t raw_buf[URL_AUDIO_HTTP_RAW_BUFFER_SIZE];
    size_t raw_pos;
    size_t raw_len;
} url_audio_http_client_t;

/**
 * @brief Initialize a client with the default trust anchor.
 * @param[out] client Client context to initialize. NULL is ignored.
 */
void url_audio_http_client_init(url_audio_http_client_t *client);
/**
 * @brief Bind the default HTTP and HTTPS callbacks to a client context.
 * @param[in,out] client Initialized client context.
 * @param[out] client_if Callback interface to populate.
 */
void url_audio_http_client_bind_default(url_audio_http_client_t *client,
                                        url_audio_http_client_if_t *client_if);
/**
 * @brief Open an audio URL and parse its response headers.
 * @param[in,out] handle Initialized HTTP client context.
 * @param[in] url Null-terminated HTTP or HTTPS URL.
 * @return 0 on success; -1 on failure.
 */
int url_audio_http_open(void *handle, const char *url);
/**
 * @brief Read response body data, removing chunk framing when present.
 * @param[in,out] handle Open HTTP client context.
 * @param[out] buf Destination buffer.
 * @param[in] len Maximum number of bytes to read; must be nonzero.
 * @return The byte count, 0 at end of body, or a negative value on failure.
 */
int url_audio_http_read(void *handle, uint8_t *buf, size_t len);
/**
 * @brief Close the connection and reset the client for reuse.
 * @param[in,out] handle HTTP client context. NULL is ignored.
 * @return 0.
 */
int url_audio_http_close(void *handle);
/**
 * @brief Read the response content length.
 * @param[in] handle HTTP client context.
 * @return The content length in bytes, or -1 if unavailable.
 */
int url_audio_http_get_content_length(void *handle);

#endif
