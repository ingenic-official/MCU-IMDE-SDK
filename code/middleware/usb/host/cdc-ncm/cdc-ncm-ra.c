#include "cdc-ncm.h"

#if LWIP_IPV6
#include <os/mutex.h>
#include <lwip/ip6.h>
#include <lwip/inet_chksum.h>
#include <lwip/prot/icmp6.h>
#include <lwip/prot/nd6.h>

#define CDC_NCM_RA_PREFIX_LEN        64
#define CDC_NCM_RA_ROUTER_LIFETIME    1800
#define CDC_NCM_RA_VALID_LIFETIME    86400
#define CDC_NCM_RA_PREFERRED_LIFETIME    14400
#define CDC_NCM_RA_INTERVAL_MS        30000
#define CDC_NCM_RA_FAST_INTERVAL_MS    1000
#define CDC_NCM_RA_FAST_COUNT        3
#define CDC_NCM_RA_WAIT_SLICE_MS    20
#define CDC_NCM_RA_THREAD_STACK        4096
#define CDC_NCM_RA_DEFAULT_PREFIX    "fd12:3456:789a:7::/64"

struct cdc_ncm_ra_config {
    bool enabled;
    ip6_addr_t prefix;
    u8 prefix_len;
    u32 valid_lifetime;
    u32 preferred_lifetime;
    u32 interval_ms;
};

static DEFINE_MUTEX(s_ra_lock);
static DEFINE_MUTEX(s_ra_lifecycle_lock);
static struct cdc_ncm_ra_config s_ra_cfg;
static struct cdc_ncm_ctx *s_ra_ctx;
static thread_ptr_t s_ra_thread;
static bool s_ra_running;
static bool s_ra_auto_default = true;

static bool cdc_ncm_ra_thread_running(void)
{
    bool running;

    os_mutex_lock(&s_ra_lock);
    running = s_ra_running;
    os_mutex_unlock(&s_ra_lock);

    return running;
}

static void cdc_ncm_ra_sanitize_prefix(ip6_addr_t *prefix)
{
    prefix->addr[2] = 0;
    prefix->addr[3] = 0;
    ip6_addr_clear_zone(prefix);
}

static void cdc_ncm_ra_make_host_addr(const ip6_addr_t *prefix,
                      ip6_addr_t *addr)
{
    ip6_addr_set(addr, prefix);
    addr->addr[2] = 0;
    addr->addr[3] = PP_HTONL(1);
    ip6_addr_clear_zone(addr);
}

static int cdc_ncm_ra_parse_prefix(const char *prefix_cidr,
                   ip6_addr_t *prefix, u8 *prefix_len)
{
    char buf[64];
    char *slash;
    int len;

    if (!prefix_cidr || !prefix || !prefix_len)
        return -EINVAL;

    if (strlen(prefix_cidr) >= sizeof(buf))
        return -EINVAL;

    strcpy(buf, prefix_cidr);
    slash = strchr(buf, '/');
    if (!slash)
        return -EINVAL;

    *slash = '\0';
    len = atoi(slash + 1);
    if (len != CDC_NCM_RA_PREFIX_LEN)
        return -EINVAL;

    if (!ip6addr_aton(buf, prefix))
        return -EINVAL;

    if (ip6_addr_ismulticast(prefix) || ip6_addr_islinklocal(prefix))
        return -EINVAL;

    cdc_ncm_ra_sanitize_prefix(prefix);
    *prefix_len = len;
    return 0;
}

static int cdc_ncm_ra_build_config(const char *prefix_cidr,
                   struct cdc_ncm_ra_config *cfg)
{
    int ret;

    if (!cfg)
        return -EINVAL;

    memset(cfg, 0, sizeof(*cfg));
    ret = cdc_ncm_ra_parse_prefix(prefix_cidr, &cfg->prefix,
                      &cfg->prefix_len);
    if (ret)
        return ret;

    cfg->enabled = true;
    cfg->valid_lifetime = CDC_NCM_RA_VALID_LIFETIME;
    cfg->preferred_lifetime = CDC_NCM_RA_PREFERRED_LIFETIME;
    cfg->interval_ms = CDC_NCM_RA_INTERVAL_MS;
    return 0;
}

static int cdc_ncm_ra_apply_host_addr(struct cdc_ncm_ctx *ctx,
                      const struct cdc_ncm_ra_config *cfg)
{
    ip6_addr_t host_addr;

    if (!ctx || !ctx->netif_registered || !cfg || !cfg->enabled)
        return -ENODEV;

    cdc_ncm_ra_make_host_addr(&cfg->prefix, &host_addr);
    return cdc_ncm_netif_set_ipv6(&ctx->netif, &host_addr, cfg->prefix_len);
}

static int cdc_ncm_ra_send(struct cdc_ncm_ctx *ctx,
               const struct cdc_ncm_ra_config *cfg)
{
    struct pbuf *p;
    struct ra_header *ra;
    struct lladdr_option *lladdr;
    struct prefix_option *pio;
    ip6_addr_t dst;
    const ip6_addr_t *src;
    u16 len;
    u8 state;
    err_t err;

    if (!ctx || !ctx->netif_registered || !cfg || !cfg->enabled)
        return -ENODEV;

    state = netif_ip6_addr_state(&ctx->netif, 0);
    if (!ip6_addr_isvalid(state))
        return -ENODEV;

    src = netif_ip6_addr(&ctx->netif, 0);
    if (!ip6_addr_islinklocal(src))
        return -ENODEV;

    len = sizeof(*ra) + sizeof(*lladdr) + sizeof(*pio);
    p = pbuf_alloc(PBUF_IP, len, PBUF_RAM);
    if (!p)
        return -ENOMEM;

    memset(p->payload, 0, len);

    ra = (struct ra_header *)p->payload;
    ra->type = ICMP6_TYPE_RA;
    ra->code = 0;
    ra->current_hop_limit = 64;
    ra->flags = ND6_RA_PREFERENCE_MEDIUM;
    ra->router_lifetime = lwip_htons(CDC_NCM_RA_ROUTER_LIFETIME);

    lladdr = (struct lladdr_option *)(ra + 1);
    lladdr->type = ND6_OPTION_TYPE_SOURCE_LLADDR;
    lladdr->length = 1;
    memcpy(lladdr->addr, ctx->host_mac, 6);

    pio = (struct prefix_option *)(lladdr + 1);
    pio->type = ND6_OPTION_TYPE_PREFIX_INFO;
    pio->length = 4;
    pio->prefix_length = cfg->prefix_len;
    pio->flags = ND6_PREFIX_FLAG_ON_LINK | ND6_PREFIX_FLAG_AUTONOMOUS;
    pio->valid_lifetime = lwip_htonl(cfg->valid_lifetime);
    pio->preferred_lifetime = lwip_htonl(cfg->preferred_lifetime);
    ip6_addr_copy_to_packed(pio->prefix, cfg->prefix);

    IP6_ADDR(&dst, PP_HTONL(0xff020000UL), 0, 0, PP_HTONL(1));
    ra->chksum = ip6_chksum_pseudo(p, IP6_NEXTH_ICMP6, p->len, src, &dst);

    err = ip6_output_if(p, src, &dst, 255, 0, IP6_NEXTH_ICMP6, &ctx->netif);
    pbuf_free(p);

    return err == ERR_OK ? 0 : err;
}

static void cdc_ncm_ra_thread(void *data)
{
    u32 sent = 0;

    (void)data;

    while (cdc_ncm_ra_thread_running()) {
        struct cdc_ncm_ra_config cfg;
        struct cdc_ncm_ctx *ctx;
        u32 wait_ms;
        u32 waited = 0;

        os_mutex_lock(&s_ra_lock);
        cfg = s_ra_cfg;
        ctx = s_ra_ctx;
        os_mutex_unlock(&s_ra_lock);

        if (ctx && cfg.enabled)
            cdc_ncm_ra_send(ctx, &cfg);

        sent++;
        wait_ms = sent < CDC_NCM_RA_FAST_COUNT ?
              CDC_NCM_RA_FAST_INTERVAL_MS : cfg.interval_ms;

        while (cdc_ncm_ra_thread_running() && waited < wait_ms) {
            os_msleep(CDC_NCM_RA_WAIT_SLICE_MS);
            waited += CDC_NCM_RA_WAIT_SLICE_MS;
        }
    }

    os_thread_delete(NULL);
}

static int cdc_ncm_ra_thread_start_locked(void)
{
    if (s_ra_thread)
        return 0;

    s_ra_running = true;
    s_ra_thread = os_thread_create("ncm ra", CDC_NCM_RA_THREAD_STACK,
                    cdc_ncm_ra_thread, NULL);
    if (!s_ra_thread) {
        s_ra_running = false;
        return -ENOMEM;
    }

    return 0;
}

static void cdc_ncm_ra_thread_stop(void)
{
    thread_ptr_t thread;

    os_mutex_lock(&s_ra_lock);
    s_ra_running = false;
    thread = s_ra_thread;
    os_mutex_unlock(&s_ra_lock);

    if (!thread)
        return;

    os_thread_join(thread, NULL);

    os_mutex_lock(&s_ra_lock);
    if (s_ra_thread == thread)
        s_ra_thread = NULL;
    os_mutex_unlock(&s_ra_lock);
}

void cdc_ncm_ra_attach(struct cdc_ncm_ctx *ctx)
{
    int ret = 0;

    os_mutex_lock(&s_ra_lifecycle_lock);
    os_mutex_lock(&s_ra_lock);
    s_ra_ctx = ctx;
    if (ctx && !s_ra_cfg.enabled && s_ra_auto_default)
        ret = cdc_ncm_ra_build_config(CDC_NCM_RA_DEFAULT_PREFIX,
                          &s_ra_cfg);
    if (ctx && s_ra_cfg.enabled) {
        ret = cdc_ncm_ra_apply_host_addr(ctx, &s_ra_cfg);
        if (!ret)
            ret = cdc_ncm_ra_thread_start_locked();
    }
    os_mutex_unlock(&s_ra_lock);
    os_mutex_unlock(&s_ra_lifecycle_lock);

    if (ret)
        printf("cdc_ncm: restore ra failed %d\n", ret);
}

void cdc_ncm_ra_detach(struct cdc_ncm_ctx *ctx)
{
    os_mutex_lock(&s_ra_lifecycle_lock);
    os_mutex_lock(&s_ra_lock);
    if (s_ra_ctx != ctx) {
        os_mutex_unlock(&s_ra_lock);
        os_mutex_unlock(&s_ra_lifecycle_lock);
        return;
    }
    os_mutex_unlock(&s_ra_lock);

    cdc_ncm_ra_thread_stop();

    os_mutex_lock(&s_ra_lock);
    if (s_ra_ctx == ctx)
        s_ra_ctx = NULL;
    os_mutex_unlock(&s_ra_lock);
    os_mutex_unlock(&s_ra_lifecycle_lock);
}

int usb_host_cdc_ncm_ra_start(const char *prefix_cidr)
{
    struct cdc_ncm_ra_config cfg;
    struct cdc_ncm_ctx *ctx;
    int ret;

    ret = cdc_ncm_ra_build_config(prefix_cidr, &cfg);
    if (ret)
        return ret;

    os_mutex_lock(&s_ra_lifecycle_lock);
    os_mutex_lock(&s_ra_lock);
    s_ra_auto_default = true;
    s_ra_cfg = cfg;
    ctx = s_ra_ctx;
    if (ctx) {
        ret = cdc_ncm_ra_apply_host_addr(ctx, &s_ra_cfg);
        if (!ret)
            ret = cdc_ncm_ra_thread_start_locked();
    }
    os_mutex_unlock(&s_ra_lock);
    os_mutex_unlock(&s_ra_lifecycle_lock);

    return ret;
}

int usb_host_cdc_ncm_ra_stop(void)
{
    os_mutex_lock(&s_ra_lifecycle_lock);
    cdc_ncm_ra_thread_stop();

    os_mutex_lock(&s_ra_lock);
    s_ra_auto_default = false;
    s_ra_cfg.enabled = false;
    os_mutex_unlock(&s_ra_lock);
    os_mutex_unlock(&s_ra_lifecycle_lock);

    return 0;
}

int usb_host_cdc_ncm_ra_once(void)
{
    struct cdc_ncm_ra_config cfg;
    struct cdc_ncm_ctx *ctx;

    os_mutex_lock(&s_ra_lock);
    cfg = s_ra_cfg;
    ctx = s_ra_ctx;
    os_mutex_unlock(&s_ra_lock);

    return cdc_ncm_ra_send(ctx, &cfg);
}

void usb_host_cdc_ncm_dump_ra(void)
{
    struct cdc_ncm_ra_config cfg;
    char prefix[IP6ADDR_STRLEN_MAX];
    bool running;
    bool auto_default;

    os_mutex_lock(&s_ra_lock);
    cfg = s_ra_cfg;
    running = s_ra_thread != NULL;
    auto_default = s_ra_auto_default;
    os_mutex_unlock(&s_ra_lock);

    if (!cfg.enabled) {
        printf("cdc_ncm: ra disabled running=%d auto_default=%d default=%s\n",
               running ? 1 : 0, auto_default ? 1 : 0,
               CDC_NCM_RA_DEFAULT_PREFIX);
        return;
    }

    ip6addr_ntoa_r(&cfg.prefix, prefix, sizeof(prefix));
    printf("cdc_ncm: ra enabled running=%d auto_default=%d prefix=%s/%u interval=%ums valid=%us preferred=%us\n",
           running ? 1 : 0, auto_default ? 1 : 0, prefix,
           cfg.prefix_len, cfg.interval_ms, cfg.valid_lifetime,
           cfg.preferred_lifetime);
}

#else
void cdc_ncm_ra_attach(struct cdc_ncm_ctx *ctx)
{
    (void)ctx;
}

void cdc_ncm_ra_detach(struct cdc_ncm_ctx *ctx)
{
    (void)ctx;
}

int usb_host_cdc_ncm_ra_start(const char *prefix_cidr)
{
    (void)prefix_cidr;
    return -EOPNOTSUPP;
}

int usb_host_cdc_ncm_ra_stop(void)
{
    return -EOPNOTSUPP;
}

int usb_host_cdc_ncm_ra_once(void)
{
    return -EOPNOTSUPP;
}

void usb_host_cdc_ncm_dump_ra(void)
{
    printf("cdc_ncm: ra not supported\n");
}
#endif
