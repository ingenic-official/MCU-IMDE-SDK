/**
 * @file url_audio_transport_http.c
 * @brief Stream audio response bodies over HTTP and HTTPS.
 */

#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "lwip/sockets.h"
#include "lwip/netdb.h"
#include "lwip/inet.h"
#include "mbedtls/error.h"

#include "internal/url_audio_transport_http.h"
#include "internal/url_audio_ca_r46.h"

static void url_audio_http_client_reset(url_audio_http_client_t *client)
{
    const char *ca_data;

    if (client == NULL) {
        return;
    }

    ca_data = client->ca_data;
    memset(client, 0, sizeof(*client));
    client->socket_fd = -1;
    client->content_length = -1;
    client->ca_data = ca_data;
}

void url_audio_http_client_init(url_audio_http_client_t *client)
{
    if (client == NULL) {
        return;
    }

    memset(client, 0, sizeof(*client));
    client->socket_fd = -1;
    client->content_length = -1;
    client->ca_data = url_audio_ca_r46;
}

void url_audio_http_client_bind_default(url_audio_http_client_t *client,
                                        url_audio_http_client_if_t *client_if)
{
    if (client == NULL || client_if == NULL) {
        return;
    }

    memset(client_if, 0, sizeof(*client_if));
    client_if->handle = client;
    client_if->open_fn = url_audio_http_open;
    client_if->read_fn = url_audio_http_read;
    client_if->close_fn = url_audio_http_close;
    client_if->get_content_length_fn = url_audio_http_get_content_length;
}

static void url_audio_tls_client_reset(url_audio_tls_client_t *tls)
{
    if (tls == NULL) {
        return;
    }

    memset(tls, 0, sizeof(*tls));
    tls->server_fd.fd = -1;
}

static void url_audio_tls_client_close(url_audio_tls_client_t *tls)
{
    if (tls == NULL || !tls->inited) {
        return;
    }

    mbedtls_ssl_close_notify(&tls->ssl);
    mbedtls_net_free(&tls->server_fd);
    mbedtls_x509_crt_free(&tls->cacert);
    mbedtls_ssl_free(&tls->ssl);
    mbedtls_ssl_config_free(&tls->conf);
    mbedtls_ctr_drbg_free(&tls->ctr_drbg);
    mbedtls_entropy_free(&tls->entropy);

    url_audio_tls_client_reset(tls);
}

static int url_audio_tls_client_init(url_audio_tls_client_t *tls,
                                     const char *host,
                                     const char *ca_data)
{
    static const char *tls_personal = "url_audio_transport";
    int ret;

    if (tls == NULL || host == NULL || ca_data == NULL) {
        return -1;
    }

    url_audio_tls_client_reset(tls);

    mbedtls_net_init(&tls->server_fd);
    mbedtls_ssl_init(&tls->ssl);
    mbedtls_ssl_config_init(&tls->conf);
    mbedtls_ctr_drbg_init(&tls->ctr_drbg);
    mbedtls_entropy_init(&tls->entropy);
    mbedtls_x509_crt_init(&tls->cacert);

    ret = mbedtls_ctr_drbg_seed(&tls->ctr_drbg,
                                mbedtls_entropy_func,
                                &tls->entropy,
                                (const unsigned char *)tls_personal,
                                strlen(tls_personal));
    if (ret != 0) {
        URL_AUDIO_LOG_E("mbedtls_ctr_drbg_seed failed: -0x%04x", (uint32_t)-ret);
        url_audio_tls_client_close(tls);
        return -1;
    }

    ret = mbedtls_x509_crt_parse(&tls->cacert,
                                 (const unsigned char *)ca_data,
                                 strlen(ca_data) + 1);
    if (ret < 0) {
        URL_AUDIO_LOG_E("mbedtls_x509_crt_parse failed: -0x%04x", (uint32_t)-ret);
        url_audio_tls_client_close(tls);
        return -1;
    }

    ret = mbedtls_ssl_config_defaults(&tls->conf,
                                      MBEDTLS_SSL_IS_CLIENT,
                                      MBEDTLS_SSL_TRANSPORT_STREAM,
                                      MBEDTLS_SSL_PRESET_DEFAULT);
    if (ret != 0) {
        URL_AUDIO_LOG_E("mbedtls_ssl_config_defaults failed: -0x%04x", (uint32_t)-ret);
        url_audio_tls_client_close(tls);
        return -1;
    }

    mbedtls_ssl_conf_authmode(&tls->conf, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&tls->conf, &tls->cacert, NULL);
    mbedtls_ssl_conf_rng(&tls->conf, mbedtls_ctr_drbg_random, &tls->ctr_drbg);

    ret = mbedtls_ssl_setup(&tls->ssl, &tls->conf);
    if (ret != 0) {
        URL_AUDIO_LOG_E("mbedtls_ssl_setup failed: -0x%04x", (uint32_t)-ret);
        url_audio_tls_client_close(tls);
        return -1;
    }

    ret = mbedtls_ssl_set_hostname(&tls->ssl, host);
    if (ret != 0) {
        URL_AUDIO_LOG_E("mbedtls_ssl_set_hostname failed: -0x%04x", (uint32_t)-ret);
        url_audio_tls_client_close(tls);
        return -1;
    }

    tls->inited = 1;
    return 0;
}

static int url_audio_tls_client_connect(url_audio_tls_client_t *tls,
                                        const char *host,
                                        const char *port)
{
    int ret;
    int verify_flags;
    struct timeval tv;

    if (tls == NULL || !tls->inited || host == NULL || port == NULL) {
        return -1;
    }

    ret = mbedtls_net_connect(&tls->server_fd, host, port, MBEDTLS_NET_PROTO_TCP);
    if (ret != 0) {
        URL_AUDIO_LOG_E("mbedtls_net_connect failed: -0x%04x", (uint32_t)-ret);
        return -1;
    }

    tv.tv_sec = URL_AUDIO_HTTP_READ_TIMEOUT_MS / 1000;
    tv.tv_usec = (URL_AUDIO_HTTP_READ_TIMEOUT_MS % 1000) * 1000;
    setsockopt(tls->server_fd.fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    tv.tv_sec = URL_AUDIO_HTTP_WRITE_TIMEOUT_MS / 1000;
    tv.tv_usec = (URL_AUDIO_HTTP_WRITE_TIMEOUT_MS % 1000) * 1000;
    setsockopt(tls->server_fd.fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    mbedtls_ssl_set_bio(&tls->ssl, &tls->server_fd, mbedtls_net_send, mbedtls_net_recv, NULL);

    do {
        ret = mbedtls_ssl_handshake(&tls->ssl);
    } while (ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE);

    if (ret != 0) {
        URL_AUDIO_LOG_E("mbedtls_ssl_handshake failed: -0x%04x", (uint32_t)-ret);
        return -1;
    }

    verify_flags = mbedtls_ssl_get_verify_result(&tls->ssl);
    if (verify_flags != 0) {
        char info[256];
        memset(info, 0, sizeof(info));
        mbedtls_x509_crt_verify_info(info, sizeof(info), "  ! ", verify_flags);
        URL_AUDIO_LOG_E("TLS certificate verify failed: %s", info);
        return -1;
    }

    return 0;
}

static int url_audio_tls_client_send_all(url_audio_tls_client_t *tls,
                                         const uint8_t *data,
                                         size_t len)
{
    size_t written = 0;

    if (tls == NULL || !tls->inited || data == NULL) {
        return -1;
    }

    while (written < len) {
        int ret = mbedtls_ssl_write(&tls->ssl, data + written, len - written);
        if (ret > 0) {
            written += (size_t)ret;
            continue;
        }
        if (ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE) {
            continue;
        }
        URL_AUDIO_LOG_E("mbedtls_ssl_write failed: -0x%04x", (uint32_t)-ret);
        return -1;
    }

    return 0;
}

static int url_audio_tls_client_recv_some(url_audio_tls_client_t *tls,
                                          uint8_t *buf,
                                          size_t len)
{
    int ret;

    if (tls == NULL || !tls->inited || buf == NULL || len == 0) {
        return -1;
    }

    do {
        ret = mbedtls_ssl_read(&tls->ssl, buf, len);
        if (ret > 0) {
            return ret;
        }
        if (ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE) {
            continue;
        }
        if (ret == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY || ret == 0) {
            return 0;
        }
        URL_AUDIO_LOG_E("mbedtls_ssl_read failed: -0x%04x", (uint32_t)-ret);
        return -1;
    } while (1);
}

static int url_audio_http_strncasecmp_local(const char *a, const char *b, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++) {
        unsigned char ca = (unsigned char)a[i];
        unsigned char cb = (unsigned char)b[i];
        int da = tolower(ca);
        int db = tolower(cb);

        if (da != db) {
            return da - db;
        }
        if (ca == '\0' || cb == '\0') {
            break;
        }
    }

    return 0;
}

static char *url_audio_http_skip_spaces(char *s)
{
    while (s && (*s == ' ' || *s == '\t')) {
        s++;
    }
    return s;
}

static void url_audio_http_rstrip(char *s)
{
    int len;

    if (s == NULL) {
        return;
    }

    len = (int)strlen(s);
    while (len > 0 &&
           (s[len - 1] == '\r' || s[len - 1] == '\n' ||
            s[len - 1] == ' ' || s[len - 1] == '\t')) {
        s[len - 1] = '\0';
        len--;
    }
}

static int url_audio_http_is_blank_line(const char *line)
{
    if (line == NULL) {
        return 1;
    }

    return (line[0] == '\0' ||
            (line[0] == '\r' && line[1] == '\0') ||
            (line[0] == '\n' && line[1] == '\0'));
}

static int url_audio_http_transport_send_all(url_audio_http_client_t *client,
                                             const uint8_t *data,
                                             size_t len)
{
    size_t sent = 0;

    if (client == NULL || data == NULL) {
        return -1;
    }

    if (client->use_tls) {
        return url_audio_tls_client_send_all(&client->tls, data, len);
    }

    while (sent < len) {
        int ret = send(client->socket_fd, data + sent, len - sent, 0);
        if (ret <= 0) {
            URL_AUDIO_LOG_E("send request failed: %d", ret);
            return -1;
        }
        sent += (size_t)ret;
    }

    return 0;
}

static int url_audio_http_transport_recv_some(url_audio_http_client_t *client,
                                              uint8_t *buf,
                                              size_t len)
{
    int ret;

    if (client == NULL || buf == NULL || len == 0) {
        return -1;
    }

    if (client->use_tls) {
        ret = url_audio_tls_client_recv_some(&client->tls, buf, len);
    } else {
        ret = recv(client->socket_fd, buf, len, 0);
        if (ret < 0) {
            URL_AUDIO_LOG_E("recv failed: %d", ret);
        }
    }

    client->last_transport_error = ret;
    return ret;
}

static void url_audio_http_raw_buffer_compact(url_audio_http_client_t *client)
{
    if (client->raw_pos == 0) {
        return;
    }

    if (client->raw_pos >= client->raw_len) {
        client->raw_pos = 0;
        client->raw_len = 0;
        return;
    }

    memmove(client->raw_buf,
            client->raw_buf + client->raw_pos,
            client->raw_len - client->raw_pos);
    client->raw_len -= client->raw_pos;
    client->raw_pos = 0;
}

static int url_audio_http_fill_raw_buffer(url_audio_http_client_t *client, size_t min_bytes)
{
    if (client == NULL) {
        return -1;
    }

    while ((client->raw_len - client->raw_pos) < min_bytes) {
        int ret;
        size_t free_size;

        url_audio_http_raw_buffer_compact(client);
        free_size = sizeof(client->raw_buf) - client->raw_len;
        if (free_size == 0) {
            return -1;
        }

        ret = url_audio_http_transport_recv_some(client,
                                                 client->raw_buf + client->raw_len,
                                                 free_size);
        if (ret <= 0) {
            return ret;
        }

        client->raw_len += (size_t)ret;
    }

    return (int)(client->raw_len - client->raw_pos);
}

static int url_audio_http_raw_getc(url_audio_http_client_t *client)
{
    int ret;

    if (client->raw_pos >= client->raw_len) {
        ret = url_audio_http_fill_raw_buffer(client, 1);
        if (ret <= 0) {
            return -1;
        }
    }

    return client->raw_buf[client->raw_pos++];
}

static int url_audio_http_read_line(url_audio_http_client_t *client,
                                    char *line,
                                    size_t line_size)
{
    size_t out = 0;

    if (client == NULL || line == NULL || line_size == 0) {
        return -1;
    }

    while (1) {
        int ch = url_audio_http_raw_getc(client);
        if (ch < 0) {
            return -1;
        }

        if (out + 1 < line_size) {
            line[out++] = (char)ch;
        } else {
            return -1;
        }

        if (ch == '\n') {
            line[out] = '\0';
            return (int)out;
        }
    }
}

static int url_audio_http_read_raw(url_audio_http_client_t *client,
                                   uint8_t *dst,
                                   size_t len)
{
    size_t total = 0;

    if (client == NULL || dst == NULL) {
        return -1;
    }

    while (total < len) {
        size_t available;
        int ret;

        if (client->raw_pos >= client->raw_len) {
            ret = url_audio_http_fill_raw_buffer(client, 1);
            if (ret <= 0) {
                break;
            }
        }

        available = client->raw_len - client->raw_pos;
        if (available > (len - total)) {
            available = len - total;
        }

        memcpy(dst + total, client->raw_buf + client->raw_pos, available);
        client->raw_pos += available;
        total += available;
    }

    return (int)total;
}

static int url_audio_http_parse_url(const char *url, url_audio_http_url_info_t *info)
{
    const char *scheme_end;
    const char *authority;
    const char *path_start;
    const char *host_end;
    size_t host_len;
    size_t path_len;

    if (url == NULL || info == NULL) {
        return -1;
    }

    memset(info, 0, sizeof(*info));

    scheme_end = strstr(url, "://");
    if (scheme_end == NULL) {
        return -1;
    }

    if ((size_t)(scheme_end - url) == 4 && strncmp(url, "http", 4) == 0) {
        info->scheme = URL_AUDIO_HTTP_SCHEME_HTTP;
        strncpy(info->port, "80", sizeof(info->port) - 1);
    } else if ((size_t)(scheme_end - url) == 5 && strncmp(url, "https", 5) == 0) {
        info->scheme = URL_AUDIO_HTTP_SCHEME_HTTPS;
        strncpy(info->port, "443", sizeof(info->port) - 1);
    } else {
        return -1;
    }

    authority = scheme_end + 3;
    path_start = strchr(authority, '/');
    if (path_start == NULL) {
        path_start = authority + strlen(authority);
        strncpy(info->path, "/", sizeof(info->path) - 1);
    } else {
        path_len = strlen(path_start);
        if (path_len >= sizeof(info->path)) {
            return -1;
        }
        memcpy(info->path, path_start, path_len + 1);
    }

    if (authority[0] == '[') {
        host_end = strchr(authority, ']');
        if (host_end == NULL || host_end > path_start) {
            return -1;
        }
        host_len = (size_t)(host_end - authority - 1);
        if (host_len >= sizeof(info->host)) {
            return -1;
        }
        memcpy(info->host, authority + 1, host_len);
        info->host[host_len] = '\0';

        if (*(host_end + 1) == ':') {
            size_t port_len = (size_t)(path_start - host_end - 2);
            if (port_len == 0 || port_len >= sizeof(info->port)) {
                return -1;
            }
            memcpy(info->port, host_end + 2, port_len);
            info->port[port_len] = '\0';
        }
    } else {
        const char *colon = NULL;
        const char *scan;

        for (scan = authority; scan < path_start; scan++) {
            if (*scan == ':') {
                colon = scan;
            }
        }

        if (colon) {
            host_len = (size_t)(colon - authority);
            if (host_len == 0 || host_len >= sizeof(info->host)) {
                return -1;
            }
            memcpy(info->host, authority, host_len);
            info->host[host_len] = '\0';

            host_len = (size_t)(path_start - colon - 1);
            if (host_len == 0 || host_len >= sizeof(info->port)) {
                return -1;
            }
            memcpy(info->port, colon + 1, host_len);
            info->port[host_len] = '\0';
        } else {
            host_len = (size_t)(path_start - authority);
            if (host_len == 0 || host_len >= sizeof(info->host)) {
                return -1;
            }
            memcpy(info->host, authority, host_len);
            info->host[host_len] = '\0';
        }
    }

    if (info->path[0] == '\0') {
        strncpy(info->path, "/", sizeof(info->path) - 1);
    }

    return 0;
}

static int url_audio_http_is_redirect_status(int status_code)
{
    return status_code == 301 || status_code == 302 || status_code == 303 ||
           status_code == 307 || status_code == 308;
}

static int url_audio_http_is_default_port(url_audio_http_scheme_t scheme, const char *port)
{
    if (port == NULL) {
        return 1;
    }

    if (scheme == URL_AUDIO_HTTP_SCHEME_HTTP) {
        return strcmp(port, "80") == 0;
    }

    return strcmp(port, "443") == 0;
}

static int url_audio_http_build_request(url_audio_http_client_t *client)
{
    int len;
    char host_header[URL_AUDIO_HTTP_HOST_MAX_LEN + URL_AUDIO_HTTP_PORT_MAX_LEN + 4];

    if (client == NULL) {
        return -1;
    }

    if (url_audio_http_is_default_port(client->url.scheme, client->url.port)) {
        snprintf(host_header, sizeof(host_header), "%s", client->url.host);
    } else {
        snprintf(host_header, sizeof(host_header), "%s:%s", client->url.host, client->url.port);
    }

    len = snprintf((char *)client->raw_buf, URL_AUDIO_HTTP_REQUEST_BUFFER_SIZE,
                   "GET %s HTTP/1.1\r\n"
                   "Host: %s\r\n"
                   "User-Agent: %s\r\n"
                   "Accept: audio/mpeg,*/*\r\n"
                   "Connection: close\r\n"
                   "Icy-MetaData: 0\r\n"
                   "\r\n",
                   client->url.path,
                   host_header,
                   URL_AUDIO_HTTP_USER_AGENT);

    if (len <= 0 || len >= URL_AUDIO_HTTP_REQUEST_BUFFER_SIZE) {
        return -1;
    }

    return len;
}

static int url_audio_http_set_socket_timeout(int fd, int recv_timeout_ms, int send_timeout_ms)
{
    struct timeval tv;

    if (fd < 0) {
        return -1;
    }

    tv.tv_sec = recv_timeout_ms / 1000;
    tv.tv_usec = (recv_timeout_ms % 1000) * 1000;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    tv.tv_sec = send_timeout_ms / 1000;
    tv.tv_usec = (send_timeout_ms % 1000) * 1000;
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    return 0;
}

static int url_audio_http_tcp_connect(url_audio_http_client_t *client)
{
    struct addrinfo hints;
    struct addrinfo *res = NULL;
    struct addrinfo *it;
    int ret;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;

    ret = getaddrinfo(client->url.host, client->url.port, &hints, &res);
    if (ret != 0 || res == NULL) {
        URL_AUDIO_LOG_E("DNS resolve failed for %s:%s", client->url.host, client->url.port);
        return -1;
    }

    for (it = res; it != NULL; it = it->ai_next) {
        int fd = socket(it->ai_family, it->ai_socktype, it->ai_protocol);
        if (fd < 0) {
            continue;
        }

        url_audio_http_set_socket_timeout(fd,
                                          URL_AUDIO_HTTP_READ_TIMEOUT_MS,
                                          URL_AUDIO_HTTP_WRITE_TIMEOUT_MS);
        if (connect(fd, it->ai_addr, it->ai_addrlen) == 0) {
            client->socket_fd = fd;
            freeaddrinfo(res);
            return 0;
        }

        close(fd);
    }

    freeaddrinfo(res);
    URL_AUDIO_LOG_E("connect failed for %s:%s", client->url.host, client->url.port);
    return -1;
}

static int url_audio_http_connect_transport(url_audio_http_client_t *client)
{
    if (client == NULL) {
        return -1;
    }

    client->use_tls = (client->url.scheme == URL_AUDIO_HTTP_SCHEME_HTTPS);
    client->raw_pos = 0;
    client->raw_len = 0;
    client->status_code = 0;
    client->content_length = -1;
    client->received_body = 0;
    client->chunked = 0;
    client->chunk_finished = 0;
    client->chunk_bytes_left = 0;
    client->header_parsed = 0;
    client->last_transport_error = 0;

    if (client->use_tls) {
        const char *ca_data = client->ca_data ? client->ca_data : url_audio_ca_r46;

        if (url_audio_tls_client_init(&client->tls, client->url.host, ca_data) != 0) {
            return -1;
        }
        if (url_audio_tls_client_connect(&client->tls,
                                         client->url.host,
                                         client->url.port) != 0) {
            url_audio_tls_client_close(&client->tls);
            return -1;
        }
        URL_AUDIO_LOG_I("HTTPS connected: %s:%s", client->url.host, client->url.port);
        return 0;
    }

    if (url_audio_http_tcp_connect(client) != 0) {
        return -1;
    }

    URL_AUDIO_LOG_I("HTTP connected: %s:%s", client->url.host, client->url.port);
    return 0;
}

static void url_audio_http_disconnect_transport(url_audio_http_client_t *client)
{
    if (client == NULL) {
        return;
    }

    if (client->use_tls) {
        url_audio_tls_client_close(&client->tls);
        client->use_tls = 0;
    }

    if (client->socket_fd >= 0) {
        close(client->socket_fd);
        client->socket_fd = -1;
    }

    client->raw_pos = 0;
    client->raw_len = 0;
}

static int url_audio_http_build_redirect_url(const url_audio_http_client_t *client,
                                             const char *location,
                                             char *out,
                                             size_t out_size)
{
    const char *scheme;
    char base_dir[URL_AUDIO_HTTP_PATH_MAX_LEN];
    char port_part[16];
    char *last_slash;
    int len;

    if (client == NULL || location == NULL || out == NULL || out_size == 0) {
        return -1;
    }

    if (strncmp(location, "http://", 7) == 0 || strncmp(location, "https://", 8) == 0) {
        if (strlen(location) >= out_size) {
            return -1;
        }
        strcpy(out, location);
        return 0;
    }

    scheme = (client->url.scheme == URL_AUDIO_HTTP_SCHEME_HTTPS) ? "https" : "http";
    if (url_audio_http_is_default_port(client->url.scheme, client->url.port)) {
        port_part[0] = '\0';
    } else {
        snprintf(port_part, sizeof(port_part), ":%s", client->url.port);
    }

    if (location[0] == '/') {
        len = snprintf(out, out_size, "%s://%s%s%s",
                       scheme, client->url.host, port_part, location);
        return (len > 0 && (size_t)len < out_size) ? 0 : -1;
    }

    strncpy(base_dir, client->url.path, sizeof(base_dir) - 1);
    base_dir[sizeof(base_dir) - 1] = '\0';
    last_slash = strrchr(base_dir, '/');
    if (last_slash) {
        *(last_slash + 1) = '\0';
    } else {
        strncpy(base_dir, "/", sizeof(base_dir) - 1);
        base_dir[sizeof(base_dir) - 1] = '\0';
    }

    len = snprintf(out, out_size, "%s://%s%s%s%s",
                   scheme, client->url.host, port_part, base_dir, location);
    return (len > 0 && (size_t)len < out_size) ? 0 : -1;
}

static int url_audio_http_parse_status_code(const char *status_line)
{
    const char *p;

    if (status_line == NULL) {
        return -1;
    }

    if (strncmp(status_line, "HTTP/", 5) == 0) {
        p = strchr(status_line, ' ');
        if (p == NULL) {
            return -1;
        }
        return atoi(p + 1);
    }

    if (strncmp(status_line, "ICY ", 4) == 0) {
        return atoi(status_line + 4);
    }

    return -1;
}

static int url_audio_http_parse_chunk_size(const char *line)
{
    char chunk_line[64];
    char *end;
    unsigned long size;

    if (line == NULL) {
        return -1;
    }

    strncpy(chunk_line, line, sizeof(chunk_line) - 1);
    chunk_line[sizeof(chunk_line) - 1] = '\0';
    url_audio_http_rstrip(chunk_line);

    end = strchr(chunk_line, ';');
    if (end) {
        *end = '\0';
    }

    end = chunk_line;
    while (*end == ' ' || *end == '\t') {
        end++;
    }

    size = strtoul(end, &end, 16);
    if (*end != '\0') {
        while (*end == ' ' || *end == '\t') {
            end++;
        }
    }

    if (*end != '\0' || size > INT32_MAX) {
        return -1;
    }

    return (int)size;
}

static int url_audio_http_read_response_headers(url_audio_http_client_t *client,
                                                char *redirect_url,
                                                size_t redirect_url_size)
{
    char line[URL_AUDIO_HTTP_HEADER_LINE_MAX];
    int line_len;
    int status_code;

    if (client == NULL) {
        return -1;
    }

    line_len = url_audio_http_read_line(client, line, sizeof(line));
    if (line_len <= 0) {
        URL_AUDIO_LOG_E("read status line failed");
        return -1;
    }

    url_audio_http_rstrip(line);
    status_code = url_audio_http_parse_status_code(line);
    if (status_code < 0) {
        URL_AUDIO_LOG_E("invalid HTTP status line: %s", line);
        return -1;
    }

    client->status_code = status_code;
    client->content_length = -1;
    client->chunked = 0;
    client->chunk_finished = 0;
    client->chunk_bytes_left = 0;
    if (redirect_url && redirect_url_size > 0) {
        redirect_url[0] = '\0';
    }

    while (1) {
        char *value;

        line_len = url_audio_http_read_line(client, line, sizeof(line));
        if (line_len < 0) {
            URL_AUDIO_LOG_E("read header line failed");
            return -1;
        }

        url_audio_http_rstrip(line);
        if (url_audio_http_is_blank_line(line)) {
            break;
        }

        if (url_audio_http_strncasecmp_local(line, "Content-Length:", 15) == 0) {
            value = url_audio_http_skip_spaces(line + 15);
            client->content_length = atoi(value);
        } else if (url_audio_http_strncasecmp_local(line, "Transfer-Encoding:", 18) == 0) {
            value = url_audio_http_skip_spaces(line + 18);
            if (value && strstr(value, "chunked")) {
                client->chunked = 1;
            }
        } else if (url_audio_http_strncasecmp_local(line, "Location:", 9) == 0) {
            value = url_audio_http_skip_spaces(line + 9);
            if (redirect_url && redirect_url_size > 0 && value && *value) {
                strncpy(redirect_url, value, redirect_url_size - 1);
                redirect_url[redirect_url_size - 1] = '\0';
            }
        }
    }

    client->header_parsed = 1;

    if (url_audio_http_is_redirect_status(client->status_code)) {
        if (redirect_url && redirect_url[0] != '\0') {
            return 1;
        }
        URL_AUDIO_LOG_E("redirect without Location, status=%d", client->status_code);
        return -1;
    }

    if (client->status_code != URL_AUDIO_HTTP_STATUS_OK &&
        client->status_code != URL_AUDIO_HTTP_STATUS_PARTIAL) {
        URL_AUDIO_LOG_E("HTTP status not supported: %d", client->status_code);
        return -1;
    }

    URL_AUDIO_LOG_I("HTTP status=%d, content_length=%d, chunked=%d",
                    client->status_code,
                    client->content_length,
                    client->chunked);
    return 0;
}

static int url_audio_http_open_internal(url_audio_http_client_t *client, const char *url)
{
    char current_url[URL_AUDIO_HTTP_URL_MAX_LEN];
    char redirect_url[URL_AUDIO_HTTP_URL_MAX_LEN];
    int req_len;
    int i;

    if (client == NULL || url == NULL) {
        return -1;
    }

    if (strlen(url) >= sizeof(current_url)) {
        URL_AUDIO_LOG_E("URL too long");
        return -1;
    }

    strcpy(current_url, url);

    for (i = 0; i <= URL_AUDIO_HTTP_MAX_REDIRECTS; i++) {
        if (url_audio_http_parse_url(current_url, &client->url) != 0) {
            URL_AUDIO_LOG_E("parse URL failed: %s", current_url);
            return -1;
        }

        if (url_audio_http_connect_transport(client) != 0) {
            URL_AUDIO_LOG_E("connect transport failed: %s", current_url);
            return -1;
        }

        req_len = url_audio_http_build_request(client);
        if (req_len <= 0) {
            URL_AUDIO_LOG_E("build request failed");
            url_audio_http_disconnect_transport(client);
            return -1;
        }

        if (url_audio_http_transport_send_all(client,
                                              client->raw_buf,
                                              (size_t)req_len) != 0) {
            URL_AUDIO_LOG_E("send request failed");
            url_audio_http_disconnect_transport(client);
            return -1;
        }

        redirect_url[0] = '\0';
        req_len = url_audio_http_read_response_headers(client,
                                                       redirect_url,
                                                       sizeof(redirect_url));
        if (req_len == 0) {
            return 0;
        }

        url_audio_http_disconnect_transport(client);
        if (req_len > 0) {
            if (i == URL_AUDIO_HTTP_MAX_REDIRECTS) {
                URL_AUDIO_LOG_E("too many redirects");
                return -1;
            }
            if (url_audio_http_build_redirect_url(client,
                                                  redirect_url,
                                                  current_url,
                                                  sizeof(current_url)) != 0) {
                URL_AUDIO_LOG_E("build redirect URL failed: %s", redirect_url);
                return -1;
            }
            URL_AUDIO_LOG_I("redirect -> %s", current_url);
            continue;
        }

        return -1;
    }

    return -1;
}

static int url_audio_http_read_chunked_body(url_audio_http_client_t *client,
                                            uint8_t *buf,
                                            size_t len)
{
    size_t total = 0;

    while (total < len) {
        if (client->chunk_finished) {
            break;
        }

        if (client->chunk_bytes_left == 0) {
            char line[URL_AUDIO_HTTP_HEADER_LINE_MAX];
            int chunk_size;

            if (url_audio_http_read_line(client, line, sizeof(line)) <= 0) {
                return (total > 0) ? (int)total : -1;
            }

            chunk_size = url_audio_http_parse_chunk_size(line);
            if (chunk_size < 0) {
                URL_AUDIO_LOG_E("parse chunk size failed: %s", line);
                return (total > 0) ? (int)total : -1;
            }

            if (chunk_size == 0) {
                while (1) {
                    if (url_audio_http_read_line(client, line, sizeof(line)) <= 0) {
                        break;
                    }
                    url_audio_http_rstrip(line);
                    if (url_audio_http_is_blank_line(line)) {
                        break;
                    }
                }
                client->chunk_finished = 1;
                break;
            }

            client->chunk_bytes_left = chunk_size;
        }

        if (client->chunk_bytes_left > 0) {
            size_t to_read = len - total;
            uint8_t crlf[2];
            int got;

            if (to_read > (size_t)client->chunk_bytes_left) {
                to_read = (size_t)client->chunk_bytes_left;
            }

            got = url_audio_http_read_raw(client, buf + total, to_read);
            if (got <= 0) {
                return (total > 0) ? (int)total : -1;
            }

            total += (size_t)got;
            client->chunk_bytes_left -= got;
            client->received_body += got;

            if (client->chunk_bytes_left == 0) {
                got = url_audio_http_read_raw(client, crlf, sizeof(crlf));
                if (got != (int)sizeof(crlf)) {
                    return (total > 0) ? (int)total : -1;
                }
            }
        }

        if (total > 0) {
            break;
        }
    }

    return (int)total;
}

static int url_audio_http_read_plain_body(url_audio_http_client_t *client,
                                          uint8_t *buf,
                                          size_t len)
{
    size_t total = 0;
    int remaining = -1;

    if (client->content_length >= 0) {
        remaining = client->content_length - client->received_body;
        if (remaining <= 0) {
            return 0;
        }
        if ((size_t)remaining < len) {
            len = (size_t)remaining;
        }
    }

    while (total < len) {
        int got = url_audio_http_read_raw(client, buf + total, len - total);
        if (got < 0) {
            return (total > 0) ? (int)total : -1;
        }
        if (got == 0) {
            break;
        }

        total += (size_t)got;
        client->received_body += got;
        if (client->content_length >= 0 &&
            client->received_body >= client->content_length) {
            break;
        }
        if (total > 0) {
            break;
        }
    }

    return (int)total;
}

int url_audio_http_open(void *handle, const char *url)
{
    url_audio_http_client_t *client = (url_audio_http_client_t *)handle;
    const char *ca_data = NULL;

    if (client == NULL || url == NULL) {
        return -1;
    }

    ca_data = client->ca_data;
    url_audio_http_client_reset(client);
    client->ca_data = ca_data ? ca_data : url_audio_ca_r46;
    return url_audio_http_open_internal(client, url);
}

int url_audio_http_read(void *handle, uint8_t *buf, size_t len)
{
    url_audio_http_client_t *client = (url_audio_http_client_t *)handle;

    if (client == NULL || buf == NULL || len == 0) {
        return -1;
    }
    if (!client->header_parsed) {
        return -1;
    }
    if (client->chunked) {
        return url_audio_http_read_chunked_body(client, buf, len);
    }
    return url_audio_http_read_plain_body(client, buf, len);
}

int url_audio_http_close(void *handle)
{
    url_audio_http_client_t *client = (url_audio_http_client_t *)handle;
    const char *ca_data;

    if (client == NULL) {
        return 0;
    }

    ca_data = client->ca_data;
    url_audio_http_disconnect_transport(client);
    url_audio_http_client_reset(client);
    client->ca_data = ca_data;
    return 0;
}

int url_audio_http_get_content_length(void *handle)
{
    url_audio_http_client_t *client = (url_audio_http_client_t *)handle;

    if (client == NULL) {
        return -1;
    }

    return client->content_length;
}
