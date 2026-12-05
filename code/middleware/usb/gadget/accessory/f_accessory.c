#include <common.h>
#include <malloc.h>
#include <os.h>
#include <usb/gadget_accessory.h>

#include "../composite.h"
#include "../../usb_lock.h"
#include "f_accessory.h"

#define ACCESSORY_BULK_BUFSIZE      8192U
#define ACCESSORY_REQUEST_COUNT     4U

struct f_accessory {
    spinlock_t lock;
    struct usb_gadget *gadget;
    struct usb_ep *in_ep;
    struct usb_ep *out_ep;
    s8 interface;

    struct list_head rx_free;
    struct list_head rx_active;
    struct list_head rx_done;
    struct usb_request *rx_cur_req;
    size_t rx_cur_bytes;
    u8 *rx_cur_buf;
    thread_waiter_t rx_wait;

    struct list_head tx_free;
    struct list_head tx_active;
    thread_waiter_t tx_wait;
    thread_waiter_t tx_flush_wait;
    thread_waiter_t connect_wait;

    u8 online;
    u8 started;
    u8 ctrl_pending;
    u8 ctrl_string_id;
    u8 host_string_valid;
    char host_strings[ACCESSORY_STRING_COUNT][ACCESSORY_STRING_MAX_LENGTH + 1];

    struct accessory_config *config;
    struct usb_function function;

    uint32_t ops_busy;
    u8 exit_flag;
    thread_waiter_t exit_wait;
};

static struct f_accessory *s_accessory;

static struct usb_interface_descriptor s_accessory_intf_desc = {
    .bLength = sizeof(s_accessory_intf_desc),
    .bDescriptorType = USB_DT_INTERFACE,
    .bNumEndpoints = 2,
    .bInterfaceClass = USB_CLASS_VENDOR_SPEC,
    .bInterfaceSubClass = USB_SUBCLASS_VENDOR_SPEC,
    .bInterfaceProtocol = 0,
    .iInterface = 0,
};

static struct usb_endpoint_descriptor s_accessory_fs_in_desc = {
    .bLength = USB_DT_ENDPOINT_SIZE,
    .bDescriptorType = USB_DT_ENDPOINT,
    .bEndpointAddress = USB_DIR_IN,
    .bmAttributes = USB_ENDPOINT_XFER_BULK,
};

static struct usb_endpoint_descriptor s_accessory_fs_out_desc = {
    .bLength = USB_DT_ENDPOINT_SIZE,
    .bDescriptorType = USB_DT_ENDPOINT,
    .bEndpointAddress = USB_DIR_OUT,
    .bmAttributes = USB_ENDPOINT_XFER_BULK,
};

static struct usb_endpoint_descriptor s_accessory_hs_in_desc = {
    .bLength = USB_DT_ENDPOINT_SIZE,
    .bDescriptorType = USB_DT_ENDPOINT,
    .bEndpointAddress = USB_DIR_IN,
    .bmAttributes = USB_ENDPOINT_XFER_BULK,
    .wMaxPacketSize = 512,
};

static struct usb_endpoint_descriptor s_accessory_hs_out_desc = {
    .bLength = USB_DT_ENDPOINT_SIZE,
    .bDescriptorType = USB_DT_ENDPOINT,
    .bEndpointAddress = USB_DIR_OUT,
    .bmAttributes = USB_ENDPOINT_XFER_BULK,
    .wMaxPacketSize = 512,
};

static struct usb_descriptor_header *s_accessory_fs_descs[] = {
    (struct usb_descriptor_header *)&s_accessory_intf_desc,
    (struct usb_descriptor_header *)&s_accessory_fs_in_desc,
    (struct usb_descriptor_header *)&s_accessory_fs_out_desc,
    NULL,
};

static struct usb_descriptor_header *s_accessory_hs_descs[] = {
    (struct usb_descriptor_header *)&s_accessory_intf_desc,
    (struct usb_descriptor_header *)&s_accessory_hs_in_desc,
    (struct usb_descriptor_header *)&s_accessory_hs_out_desc,
    NULL,
};

static inline struct f_accessory *func_to_accessory(struct usb_function *f)
{
    return container_of(f, struct f_accessory, function);
}

static struct usb_request *accessory_req_alloc(struct usb_ep *ep)
{
    struct usb_request *req;

    req = usb_ep_alloc_request(ep);
    if (!req)
        return NULL;

    req->length = ACCESSORY_BULK_BUFSIZE;
    req->buf = cache_align_malloc(req->length);
    if (!req->buf) {
        usb_ep_free_request(ep, req);
        return NULL;
    }

    return req;
}

static void accessory_req_free(struct usb_ep *ep, struct usb_request *req)
{
    if (!ep || !req)
        return;

    free(req->buf);
    req->buf = NULL;
    usb_ep_free_request(ep, req);
}

static const char *accessory_configured_string(struct f_accessory *dev,
                                                unsigned int id)
{
    struct accessory_config *config = dev->config;

    switch (id) {
    case ACCESSORY_STRING_MANUFACTURER:
        return config->manufacturer ? config->manufacturer : "INGENIC";
    case ACCESSORY_STRING_MODEL:
        if (config->model)
            return config->model;
        return config->product ? config->product : "Accessory";
    case ACCESSORY_STRING_DESCRIPTION:
        if (config->description)
            return config->description;
        return config->product ? config->product : "Android Accessory Gadget";
    case ACCESSORY_STRING_VERSION:
        return config->version ? config->version : "1.0";
    case ACCESSORY_STRING_URI:
        return config->uri ? config->uri : "";
    case ACCESSORY_STRING_SERIAL:
        if (config->serial)
            return config->serial;
        return config->serialnumber ? config->serialnumber : "ingenic";
    default:
        return NULL;
    }
}

static void accessory_clear_session(struct f_accessory *dev)
{
    unsigned long flags;

    usb_spin_lock_irqsave(&dev->lock, flags);
    memset(dev->host_strings, 0, sizeof(dev->host_strings));
    dev->host_string_valid = 0;
    dev->started = 0;
    usb_spin_unlock_irqrestore(&dev->lock, flags);
}

static int accessory_queue_rx_locked(struct f_accessory *dev,
                                     struct usb_request *req)
{
    int ret;

    if (!dev->online || !dev->out_ep || !dev->out_ep->enabled)
        return -ENOLINK;

    req->length = ACCESSORY_BULK_BUFSIZE;
    req->actual = 0;
    req->zero = 0;
    ret = usb_ep_queue(dev->out_ep, req);
    if (ret)
        return ret;

    list_add_tail(&req->list, &dev->rx_active);
    return 0;
}

static int accessory_queue_rx_requests_locked(struct f_accessory *dev)
{
    int ret = 0;

    while (!list_empty(&dev->rx_free)) {
        struct usb_request *req;

        req = list_first_entry(&dev->rx_free, struct usb_request, list);
        list_del_init(&req->list);
        ret = accessory_queue_rx_locked(dev, req);
        if (ret) {
            list_add_tail(&req->list, &dev->rx_free);
            break;
        }
    }

    return ret;
}

static void accessory_rx_complete(struct usb_ep *ep, struct usb_request *req)
{
    struct f_accessory *dev = req->context;
    unsigned long flags;

    (void)ep;
    usb_spin_lock_irqsave(&dev->lock, flags);
    list_del_init(&req->list);

    if (!req->status && req->actual) {
        list_add_tail(&req->list, &dev->rx_done);
    } else {
        list_add_tail(&req->list, &dev->rx_free);
    }
    os_thread_waiter_wakeup(&dev->rx_wait);

    usb_spin_unlock_irqrestore(&dev->lock, flags);
}

static void accessory_tx_complete(struct usb_ep *ep, struct usb_request *req)
{
    struct f_accessory *dev = req->context;
    unsigned long flags;

    (void)ep;
    usb_spin_lock_irqsave(&dev->lock, flags);
    list_del_init(&req->list);
    list_add_tail(&req->list, &dev->tx_free);
    os_thread_waiter_wakeup(&dev->tx_wait);
    if (list_empty(&dev->tx_active))
        os_thread_waiter_wakeup(&dev->tx_flush_wait);
    usb_spin_unlock_irqrestore(&dev->lock, flags);
}

static void accessory_reset_interface(struct f_accessory *dev)
{
    unsigned long flags;
    struct usb_request *req;
    int was_online;

    usb_spin_lock_irqsave(&dev->lock, flags);
    was_online = dev->online;
    dev->online = 0;
    if (dev->rx_cur_req) {
        list_add_tail(&dev->rx_cur_req->list, &dev->rx_free);
        dev->rx_cur_req = NULL;
        dev->rx_cur_bytes = 0;
        dev->rx_cur_buf = NULL;
    }
    while (!list_empty(&dev->rx_done)) {
        req = list_first_entry(&dev->rx_done, struct usb_request, list);
        list_del_init(&req->list);
        list_add_tail(&req->list, &dev->rx_free);
    }
    dev->interface = -1;
    os_thread_waiter_wakeup(&dev->rx_wait);
    os_thread_waiter_wakeup(&dev->tx_wait);
    os_thread_waiter_wakeup(&dev->tx_flush_wait);
    os_thread_waiter_wakeup(&dev->connect_wait);
    usb_spin_unlock_irqrestore(&dev->lock, flags);

    if (dev->out_ep)
        usb_ep_disable(dev->out_ep);
    if (dev->in_ep)
        usb_ep_disable(dev->in_ep);

    usb_spin_lock_irqsave(&dev->lock, flags);
    if (dev->out_ep)
        dev->out_ep->desc = NULL;
    if (dev->in_ep)
        dev->in_ep->desc = NULL;
    usb_spin_unlock_irqrestore(&dev->lock, flags);

    if (was_online && dev->config->connect_cb)
        dev->config->connect_cb(0);
}

static int accessory_set_interface(struct f_accessory *dev, unsigned int number)
{
    struct usb_endpoint_descriptor *in_desc;
    struct usb_endpoint_descriptor *out_desc;
    unsigned long flags;
    int ret;
    int rx_ret;

    accessory_reset_interface(dev);

    if (dev->gadget->speed == USB_SPEED_HIGH) {
        in_desc = &s_accessory_hs_in_desc;
        out_desc = &s_accessory_hs_out_desc;
    } else {
        in_desc = &s_accessory_fs_in_desc;
        out_desc = &s_accessory_fs_out_desc;
    }

    dev->in_ep->desc = in_desc;
    dev->in_ep->driver_data = dev;
    dev->out_ep->desc = out_desc;
    dev->out_ep->driver_data = dev;

    ret = usb_ep_enable(dev->in_ep);
    if (ret)
        goto err_disable;

    ret = usb_ep_enable(dev->out_ep);
    if (ret)
        goto err_disable;

    usb_spin_lock_irqsave(&dev->lock, flags);
    dev->online = 1;
    dev->interface = number;
    rx_ret = accessory_queue_rx_requests_locked(dev);
    if (rx_ret)
        dev->online = 0;
    else
        os_thread_waiter_wakeup(&dev->connect_wait);
    usb_spin_unlock_irqrestore(&dev->lock, flags);

    if (rx_ret) {
        ret = rx_ret;
        goto err_disable;
    }

    if (dev->config->connect_cb)
        dev->config->connect_cb(1);
    return 0;

err_disable:
    usb_ep_disable(dev->out_ep);
    usb_ep_disable(dev->in_ep);
    dev->out_ep->desc = NULL;
    dev->in_ep->desc = NULL;
    usb_spin_lock_irqsave(&dev->lock, flags);
    dev->online = 0;
    dev->interface = -1;
    usb_spin_unlock_irqrestore(&dev->lock, flags);
    return ret;
}

static void accessory_control_complete(struct usb_ep *ep,
                                       struct usb_request *req)
{
    struct f_accessory *dev = req->context;
    unsigned long flags;
    unsigned int id;
    unsigned int length;

    (void)ep;
    usb_spin_lock_irqsave(&dev->lock, flags);
    id = dev->ctrl_string_id;
    if (dev->ctrl_pending && id < ACCESSORY_STRING_COUNT && !req->status) {
        length = req->actual;
        if (length > ACCESSORY_STRING_MAX_LENGTH)
            length = ACCESSORY_STRING_MAX_LENGTH;
        memcpy(dev->host_strings[id], req->buf, length);
        dev->host_strings[id][length] = '\0';
        dev->host_string_valid |= (1U << id);
    }
    dev->ctrl_pending = 0;
    usb_spin_unlock_irqrestore(&dev->lock, flags);
}

static bool accessory_req_match(struct usb_function *f,
                                const struct usb_ctrlrequest *ctrl,
                                bool config0)
{
    u8 request_type;

    (void)f;
    (void)config0;

    request_type = ctrl->bRequestType &
                   (USB_TYPE_MASK | USB_RECIP_MASK);
    if (request_type != (USB_TYPE_VENDOR | USB_RECIP_DEVICE))
        return false;

    switch (ctrl->bRequest) {
    case ACCESSORY_GET_PROTOCOL:
        return (ctrl->bRequestType & USB_DIR_IN) &&
               ctrl->wValue == 0 && ctrl->wIndex == 0 &&
               ctrl->wLength >= 2;
    case ACCESSORY_SEND_STRING:
        return !(ctrl->bRequestType & USB_DIR_IN) &&
               ctrl->wValue == 0 &&
               ctrl->wIndex < ACCESSORY_STRING_COUNT &&
               ctrl->wLength <= ACCESSORY_STRING_MAX_LENGTH;
    case ACCESSORY_START:
        return !(ctrl->bRequestType & USB_DIR_IN) &&
               ctrl->wValue == 0 && ctrl->wIndex == 0 &&
               ctrl->wLength == 0;
    default:
        return false;
    }
}

static int accessory_setup(struct usb_function *f,
                           const struct usb_ctrlrequest *ctrl)
{
    struct f_accessory *dev = func_to_accessory(f);
    struct usb_composite_dev *cdev = f->config->cdev;
    struct usb_request *req = cdev->req;
    u16 length = ctrl->wLength;
    int ret;

    if (!accessory_req_match(f, ctrl, cdev->config == NULL))
        return -EOPNOTSUPP;

    switch (ctrl->bRequest) {
    case ACCESSORY_GET_PROTOCOL:
        accessory_clear_session(dev);
        ((u8 *)req->buf)[0] = ACCESSORY_PROTOCOL_VERSION;
        ((u8 *)req->buf)[1] = 0;
        req->length = length < 2 ? length : 2;
        break;

    case ACCESSORY_SEND_STRING:
        if (dev->ctrl_pending)
            return -EBUSY;

        dev->ctrl_string_id = ctrl->wIndex;
        dev->ctrl_pending = 1;
        req->length = length;
        req->zero = 0;
        req->complete = accessory_control_complete;
        req->context = dev;
        ret = usb_ep_queue(cdev->gadget->ep0, req);
        if (ret) {
            dev->ctrl_pending = 0;
            req->context = cdev;
        }
        return ret;

    case ACCESSORY_START:
        {
            unsigned long flags;
            int first_start;

            usb_spin_lock_irqsave(&dev->lock, flags);
            first_start = !dev->started;
            dev->started = 1;
            usb_spin_unlock_irqrestore(&dev->lock, flags);

            if (first_start && dev->config->start_cb)
                dev->config->start_cb(dev->config->start_context);
        }
        req->length = 0;
        break;

    default:
        return -EOPNOTSUPP;
    }

    ret = usb_ep_queue(cdev->gadget->ep0, req);
    if (ret)
        req->status = 0;
    return ret;
}

static int accessory_bind(struct usb_configuration *c, struct usb_function *f)
{
    struct f_accessory *dev = func_to_accessory(f);
    struct usb_gadget *gadget = c->cdev->gadget;
    unsigned int i;
    int id;
    int ret;

    accessory_clear_session(dev);

    id = usb_interface_id(c, f);
    if (id < 0)
        return id;
    s_accessory_intf_desc.bInterfaceNumber = id;

    dev->gadget = gadget;
    dev->in_ep = usb_ep_autoconfig(gadget, &s_accessory_fs_in_desc);
    if (!dev->in_ep)
        return -ENODEV;

    dev->out_ep = usb_ep_autoconfig(gadget, &s_accessory_fs_out_desc);
    if (!dev->out_ep) {
        usb_ep_autoconfig_release(dev->in_ep);
        dev->in_ep = NULL;
        return -ENODEV;
    }

    s_accessory_hs_in_desc.bEndpointAddress =
        s_accessory_fs_in_desc.bEndpointAddress;
    s_accessory_hs_out_desc.bEndpointAddress =
        s_accessory_fs_out_desc.bEndpointAddress;

    ret = usb_assign_descriptors(f, s_accessory_fs_descs,
                                 s_accessory_hs_descs);
    if (ret)
        return ret;

    for (i = 0; i < ACCESSORY_REQUEST_COUNT; i++) {
        struct usb_request *req;

        req = accessory_req_alloc(dev->in_ep);
        if (!req) {
            ret = -ENOMEM;
            goto err_tx;
        }
        req->complete = accessory_tx_complete;
        req->context = dev;
        list_add_tail(&req->list, &dev->tx_free);
    }

    for (i = 0; i < ACCESSORY_REQUEST_COUNT; i++) {
        struct usb_request *req;

        req = accessory_req_alloc(dev->out_ep);
        if (!req) {
            ret = -ENOMEM;
            goto err_rx;
        }
        req->complete = accessory_rx_complete;
        req->context = dev;
        list_add_tail(&req->list, &dev->rx_free);
    }

    return 0;

err_rx:
    while (!list_empty(&dev->rx_free)) {
        struct usb_request *req;

        req = list_first_entry(&dev->rx_free, struct usb_request, list);
        list_del(&req->list);
        accessory_req_free(dev->out_ep, req);
    }

err_tx:
    while (!list_empty(&dev->tx_free)) {
        struct usb_request *req;

        req = list_first_entry(&dev->tx_free, struct usb_request, list);
        list_del(&req->list);
        accessory_req_free(dev->in_ep, req);
    }
    usb_free_all_descriptors(f);
    return ret;
}

static int accessory_set_alt(struct usb_function *f, unsigned int intf,
                             unsigned int alt)
{
    struct f_accessory *dev = func_to_accessory(f);

    if (alt)
        return -EINVAL;

    return accessory_set_interface(dev, intf);
}

static void accessory_disable(struct usb_function *f)
{
    struct f_accessory *dev = func_to_accessory(f);

    accessory_reset_interface(dev);
}

static void accessory_unbind(struct usb_configuration *c, struct usb_function *f)
{
    (void)c;
    usb_free_all_descriptors(f);
}

static int accessory_ops_begin(void)
{
    os_enter_critical();
    if (!s_accessory || s_accessory->exit_flag) {
        os_exit_critical();
        return -ENODEV;
    }
    s_accessory->ops_busy++;
    os_exit_critical();
    return 0;
}

static void accessory_ops_end(void)
{
    os_enter_critical();
    if (s_accessory) {
        s_accessory->ops_busy--;
        if (s_accessory->exit_flag)
            os_thread_waiter_wakeup(&s_accessory->exit_wait);
    }
    os_exit_critical();
}

int gadget_accessory_read(uint8_t *buffer, uint32_t len, uint8_t block,
                          uint32_t timeout_ms)
{
    struct f_accessory *dev;
    unsigned long flags;
    uint32_t copied = 0;
    int ret = 0;

    if (!buffer || !len)
        return -EINVAL;
    if (accessory_ops_begin())
        return -ENODEV;

    dev = s_accessory;
    usb_spin_lock_irqsave(&dev->lock, flags);
    if (!dev->online) {
        ret = -ENOLINK;
        goto out;
    }

    (void)accessory_queue_rx_requests_locked(dev);

    while (!dev->rx_cur_bytes && list_empty(&dev->rx_done)) {
        if (!block) {
            ret = -EAGAIN;
            goto out;
        }

        usb_spin_unlock_irqrestore(&dev->lock, flags);
        ret = os_thread_waiter_wait_timeout(&dev->rx_wait, timeout_ms);
        usb_spin_lock_irqsave(&dev->lock, flags);

        if (!dev->online) {
            ret = -ENOLINK;
            goto out;
        }
        if (ret) {
            ret = -ETIMEDOUT;
            goto out;
        }
    }

    while (len && (dev->rx_cur_bytes || !list_empty(&dev->rx_done))) {
        struct usb_request *req;
        uint32_t size;

        if (!dev->rx_cur_bytes) {
            req = list_first_entry(&dev->rx_done, struct usb_request, list);
            list_del_init(&req->list);
            dev->rx_cur_req = req;
            dev->rx_cur_bytes = req->actual;
            dev->rx_cur_buf = req->buf;
        }

        size = dev->rx_cur_bytes < len ? dev->rx_cur_bytes : len;
        memcpy(buffer, dev->rx_cur_buf, size);
        buffer += size;
        len -= size;
        copied += size;
        dev->rx_cur_bytes -= size;
        dev->rx_cur_buf += size;

        if (!dev->rx_cur_bytes) {
            list_add_tail(&dev->rx_cur_req->list, &dev->rx_free);
            dev->rx_cur_req = NULL;
            dev->rx_cur_buf = NULL;
        }
    }

    (void)accessory_queue_rx_requests_locked(dev);
    ret = copied;

out:
    usb_spin_unlock_irqrestore(&dev->lock, flags);
    accessory_ops_end();
    return ret;
}

int gadget_accessory_write(const uint8_t *buffer, uint32_t len, uint8_t block,
                           uint32_t timeout_ms)
{
    struct f_accessory *dev;
    unsigned long flags;
    uint32_t copied = 0;
    int ret = 0;

    if (!buffer || !len)
        return -EINVAL;
    if (accessory_ops_begin())
        return -ENODEV;

    dev = s_accessory;
    usb_spin_lock_irqsave(&dev->lock, flags);
    if (!dev->online) {
        ret = -ENOLINK;
        goto out;
    }

    while (list_empty(&dev->tx_free)) {
        if (!block) {
            ret = -EAGAIN;
            goto out;
        }

        usb_spin_unlock_irqrestore(&dev->lock, flags);
        ret = os_thread_waiter_wait_timeout(&dev->tx_wait, timeout_ms);
        usb_spin_lock_irqsave(&dev->lock, flags);

        if (!dev->online) {
            ret = -ENOLINK;
            goto out;
        }
        if (ret) {
            ret = -ETIMEDOUT;
            goto out;
        }
    }

    while (len && !list_empty(&dev->tx_free)) {
        struct usb_request *req;
        size_t size;

        size = len < ACCESSORY_BULK_BUFSIZE ?
               len : ACCESSORY_BULK_BUFSIZE;
        req = list_first_entry(&dev->tx_free, struct usb_request, list);
        list_del_init(&req->list);

        memcpy(req->buf, buffer, size);
        req->length = size;
        req->actual = 0;
        req->zero = ((size == len) &&
                     ((size % dev->in_ep->maxpacket) == 0));
        ret = usb_ep_queue(dev->in_ep, req);
        if (ret) {
            list_add_tail(&req->list, &dev->tx_free);
            break;
        }

        list_add_tail(&req->list, &dev->tx_active);
        buffer += size;
        len -= size;
        copied += size;
    }

    ret = copied ? (int)copied : ret;

out:
    usb_spin_unlock_irqrestore(&dev->lock, flags);
    accessory_ops_end();
    return ret;
}

int gadget_accessory_flush_data(uint32_t timeout_ms)
{
    struct f_accessory *dev;
    unsigned long flags;
    int ret = 0;

    if (accessory_ops_begin())
        return -ENODEV;

    dev = s_accessory;
    usb_spin_lock_irqsave(&dev->lock, flags);
    if (!dev->online) {
        ret = -ENOLINK;
        goto out;
    }

    while (!list_empty(&dev->tx_active)) {
        usb_spin_unlock_irqrestore(&dev->lock, flags);
        ret = os_thread_waiter_wait_timeout(&dev->tx_flush_wait, timeout_ms);
        usb_spin_lock_irqsave(&dev->lock, flags);

        if (!dev->online) {
            ret = -ENOLINK;
            goto out;
        }
        if (ret) {
            ret = -ETIMEDOUT;
            goto out;
        }
    }

out:
    usb_spin_unlock_irqrestore(&dev->lock, flags);
    accessory_ops_end();
    return ret;
}

int gadget_accessory_get_connect_status(void)
{
    struct f_accessory *dev;
    unsigned long flags;
    int connected;

    if (accessory_ops_begin())
        return -ENODEV;

    dev = s_accessory;
    usb_spin_lock_irqsave(&dev->lock, flags);
    connected = dev->online;
    usb_spin_unlock_irqrestore(&dev->lock, flags);
    accessory_ops_end();
    return connected;
}

int gadget_accessory_wait_connect(uint32_t timeout_ms)
{
    struct f_accessory *dev;
    unsigned long flags;
    int ret = 0;

    if (accessory_ops_begin())
        return -ENODEV;

    dev = s_accessory;
    usb_spin_lock_irqsave(&dev->lock, flags);
    while (!dev->online) {
        if (dev->exit_flag) {
            ret = -ENODEV;
            break;
        }
        usb_spin_unlock_irqrestore(&dev->lock, flags);
        ret = os_thread_waiter_wait_timeout(&dev->connect_wait, timeout_ms);
        usb_spin_lock_irqsave(&dev->lock, flags);
        if (ret) {
            ret = -ETIMEDOUT;
            break;
        }
    }
    usb_spin_unlock_irqrestore(&dev->lock, flags);
    accessory_ops_end();
    return ret;
}

int gadget_accessory_is_started(void)
{
    struct f_accessory *dev;
    unsigned long flags;
    int started;

    if (accessory_ops_begin())
        return -ENODEV;

    dev = s_accessory;
    usb_spin_lock_irqsave(&dev->lock, flags);
    started = dev->started;
    usb_spin_unlock_irqrestore(&dev->lock, flags);
    accessory_ops_end();
    return started;
}

int gadget_accessory_get_string(unsigned int id, char *buffer,
                                uint32_t buffer_size)
{
    struct f_accessory *dev;
    const char *source;
    unsigned long flags;
    size_t length;

    if (id >= ACCESSORY_STRING_COUNT || !buffer || !buffer_size)
        return -EINVAL;
    if (accessory_ops_begin())
        return -ENODEV;

    dev = s_accessory;
    usb_spin_lock_irqsave(&dev->lock, flags);
    if (dev->host_string_valid & (1U << id))
        source = dev->host_strings[id];
    else
        source = accessory_configured_string(dev, id);

    length = strlen(source);
    if (length >= buffer_size)
        length = buffer_size - 1;
    memcpy(buffer, source, length);
    buffer[length] = '\0';
    usb_spin_unlock_irqrestore(&dev->lock, flags);

    accessory_ops_end();
    return length;
}

struct usb_function *accessory_function_alloc(struct accessory_config *config)
{
    struct f_accessory *dev;

    if (!config)
        return ERR_PTR(-EINVAL);

    os_enter_critical();
    if (s_accessory) {
        os_exit_critical();
        return ERR_PTR(-EBUSY);
    }

    dev = malloc(sizeof(*dev));
    if (!dev) {
        os_exit_critical();
        return ERR_PTR(-ENOMEM);
    }
    memset(dev, 0, sizeof(*dev));

    dev->config = config;
    dev->interface = -1;
    spin_lock_init_recursive(&dev->lock);
    INIT_LIST_HEAD(&dev->rx_free);
    INIT_LIST_HEAD(&dev->rx_active);
    INIT_LIST_HEAD(&dev->rx_done);
    INIT_LIST_HEAD(&dev->tx_free);
    INIT_LIST_HEAD(&dev->tx_active);
    os_thread_waiter_init(&dev->rx_wait);
    os_thread_waiter_init(&dev->tx_wait);
    os_thread_waiter_init(&dev->tx_flush_wait);
    os_thread_waiter_init(&dev->connect_wait);
    os_thread_waiter_init(&dev->exit_wait);

    dev->function.name = "accessory";
    dev->function.bind = accessory_bind;
    dev->function.unbind = accessory_unbind;
    dev->function.set_alt = accessory_set_alt;
    dev->function.disable = accessory_disable;
    dev->function.setup = accessory_setup;
    dev->function.req_match = accessory_req_match;

    s_accessory = dev;
    os_exit_critical();
    return &dev->function;
}

void accessory_function_free(struct usb_function *function)
{
    struct f_accessory *dev;

    if (!function)
        return;
    dev = container_of(function, struct f_accessory, function);

    os_enter_critical();
    dev->exit_flag = 1;
    os_thread_waiter_wakeup(&dev->rx_wait);
    os_thread_waiter_wakeup(&dev->tx_wait);
    os_thread_waiter_wakeup(&dev->tx_flush_wait);
    os_thread_waiter_wakeup(&dev->connect_wait);
    while (dev->ops_busy) {
        os_exit_critical();
        os_thread_waiter_wait(&dev->exit_wait);
        os_enter_critical();
    }
    os_exit_critical();

    if (dev->in_ep && dev->in_ep->enabled)
        usb_ep_disable(dev->in_ep);
    if (dev->out_ep && dev->out_ep->enabled)
        usb_ep_disable(dev->out_ep);

    while (!list_empty(&dev->rx_free)) {
        struct usb_request *req;

        req = list_first_entry(&dev->rx_free, struct usb_request, list);
        list_del(&req->list);
        accessory_req_free(dev->out_ep, req);
    }
    while (!list_empty(&dev->rx_done)) {
        struct usb_request *req;

        req = list_first_entry(&dev->rx_done, struct usb_request, list);
        list_del(&req->list);
        accessory_req_free(dev->out_ep, req);
    }
    while (!list_empty(&dev->tx_free)) {
        struct usb_request *req;

        req = list_first_entry(&dev->tx_free, struct usb_request, list);
        list_del(&req->list);
        accessory_req_free(dev->in_ep, req);
    }
    if (dev->rx_cur_req) {
        accessory_req_free(dev->out_ep, dev->rx_cur_req);
        dev->rx_cur_req = NULL;
    }
    if (!list_empty(&dev->rx_active) || !list_empty(&dev->tx_active))
        printf("accessory: active requests remain during free\n");

    os_enter_critical();
    if (s_accessory == dev)
        s_accessory = NULL;
    os_exit_critical();

    usb_free_all_descriptors(function);
    free(dev);
}
