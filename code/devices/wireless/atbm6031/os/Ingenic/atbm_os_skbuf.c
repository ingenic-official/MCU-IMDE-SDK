/**
 * @file atbm_os_skbuf.c
 * @brief ATBM network buffer and lwIP netif integration — Phase 6.
 *
 * Ported from fpga_test/.../atbm6162/os/Ingenic/atbm_os_skbuf.c.
 *
 * Adaptations for proj:
 *  - DRV_EVENT_*       → IM_WIRELESS_DRV_EVENT_*
 *  - wireless_driver_cb → im_wireless_driver_callback_t
 *  - GFP_KERNEL         → 0
 *  - wireless.h         → devices/wireless/im_wireless.h
 */
#include <stdlib.h>
#include "atbm_hal.h"
#include "lwip/tcpip.h"
#include "lwip/netif.h"
#include "netif/etharp.h"
#include "lwip/ethip6.h"
#include "lwip/ip6_addr.h"
#include "atbm_os_skbuf.h"
#include "atbm_os_api.h"
#include "os/thread.h"
#include "devices/wireless/im_wireless.h"

/*
 * dhcpd_start / dhcpd_stop — DHCP server for AP mode.
 *
 * Implemented in os/Ingenic/user/dhcp_server_raw.c and compiled
 * via CMakeLists.txt.  The signatures take struct netif * directly
 * (not const char *name).
 */
extern void dhcpd_start(struct netif *netif);
extern void dhcpd_stop(struct netif *netif);

int atbm_wifi_tx_pkt_netvif(struct netif *netif, struct pbuf *p);

atbm_void atbm_skbbuffer_init(void)
{
}

static int atbm_wifi_if_init(struct netif *netif)
{
	netif->output = etharp_output;
#if LWIP_IPV6
	netif->output_ip6 = ethip6_output;
#endif
	netif->linkoutput = atbm_wifi_tx_pkt_netvif;
	netif->hwaddr_len = 6;
	/* maximum transfer unit */
	netif->mtu = 1500;
	/* device capabilities */
	/* don't set NETIF_FLAG_ETHARP if this device is not an ethernet one */
	netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP |
	               NETIF_FLAG_ETHERNET;
#if LWIP_IPV6 && LWIP_IPV6_MLD
	netif->flags |= NETIF_FLAG_MLD6;
#endif
#ifdef CONFIG_NET_MANAGE
	netif->metric = WIFIIF_METRIC;
	netif->type = NETIF_TYPE_WIFI;
#endif
	return 0;
}

int atbm_wifi_netif_init(struct atbm_net_device *dev)
{
	struct atbmwifi_vif *priv = netdev_drv_priv(dev);
	struct netif *p_netif = atbm_priv_get_netif(dev);
	atbm_uint32 ipaddr = 0;
	atbm_uint32 netmask = 0;
	atbm_uint32 gw = 0;

	sprintf(p_netif->name, "w%d", priv->if_id);

	if (netif_add(p_netif, &ipaddr, &netmask, &gw, priv,
	              atbm_wifi_if_init, tcpip_input) == 0) {
		iot_printf("wifi_netif_init netif_add err\n");
		return -1;
	}
	atbm_memcpy(p_netif->hwaddr, priv->mac_addr, 6);
#if LWIP_IPV6
	netif_create_ip6_linklocal_address(p_netif, 1);
	netif_set_ip6_autoconfig_enabled(p_netif, 1);
#endif
	iot_printf("if[%d] MAC addr :" MACSTR "\n",
	           priv->if_id, MAC2STR(p_netif->hwaddr));
	return 0;
}

/**
 * @brief wifi_netif_deinit, remove netif of wifi
 * @param  :
 * @retval void
 */
void atbm_wifi_netif_deinit(struct atbm_net_device *dev)
{
	struct netif *netif;

	ATBM_ASSERT(dev);
	netif = atbm_priv_get_netif(dev);
	if (netif) {
		netif_remove(netif);
	}
}


struct atbm_net_device *atbm_alloc_netdev(atbm_int32 size)
{
	struct atbm_net_device *netdev;

	netdev = atbm_kmalloc((unsigned int)size + sizeof(struct atbm_net_device), 0);
	ATBM_ASSERT((netdev != ATBM_NULL));
	if (netdev)
		atbm_memset(netdev, 0,
		            (unsigned int)size + sizeof(struct atbm_net_device));

	netdev->nif = atbm_kmalloc(sizeof(struct netif), 0);
	ATBM_ASSERT(netdev->nif != ATBM_NULL);
	if (netdev->nif)
		atbm_memset(netdev->nif, 0, sizeof(struct netif));
	atbm_os_init_waitevent(&netdev->tx_enable);
	atbm_os_init_waitevent(&netdev->rx_enable);

	wifi_printk(WIFI_ALWAYS,
	            "atbm_alloc_netdev,netdev(%p),nif(%p),priv(%p)\n",
	            netdev, netdev->nif, &netdev->drv_priv[0]);
	return netdev;
}

atbm_void *netdev_drv_priv(struct atbm_net_device *ndev)
{
	return &ndev->drv_priv[0];
}

atbm_void atbm_free_netdev(struct atbm_net_device *netdev)
{
	if (netdev != ATBM_NULL) {
		atbm_wifi_netif_deinit(netdev);
		atbm_os_delete_waitevent(&netdev->tx_enable);
		atbm_os_delete_waitevent(&netdev->rx_enable);
		if (netdev->nif) {
			atbm_kfree(netdev->nif);
		}
		atbm_kfree(netdev);
	}
}

atbm_void atbm_lwip_init(struct atbm_net_device *dev)
{
	(void)dev;
}

atbm_void atbm_lwip_enable(struct atbm_net_device *dev)
{
	int queue_id;
	struct atbmwifi_vif *priv = netdev_drv_priv(dev);
	struct netif *netif = atbm_priv_get_netif(dev);
	struct atbmwifi_common *hw_priv = _atbmwifi_vifpriv_to_hwpriv(priv);

	if (!dev->lwip_enable) {
		dev->lwip_enable = 1;
		dev->lwip_queue_enable = 1;
		atbm_os_wakeup_event(&dev->tx_enable);
		netif_set_default(netif);

		netif_set_link_up(netif);
		netif_set_up(netif);

		{
			im_wireless_driver_callback_t driver_cb = driver_get_callback();
			if (driver_cb != NULL) {
				driver_cb(IM_WIRELESS_DRV_EVENT_CONNECT_SUCCESS, NULL);
			}
		}

		if (atbmwifi_is_sta_mode(priv->iftype)) {
			iot_printf("dhcp start\r\n");
			dhcp_start(netif);
		} else {
			iot_printf("dhcpd start\r\n");
			dhcpd_start(netif);
		}
		for (queue_id = ATBM_IEEE80211_AC_VO;
		     queue_id <= ATBM_IEEE80211_AC_BK; queue_id++) {
			if (hw_priv->tx_queue[queue_id].overfull == ATBM_TRUE) {
				dev->lwip_queue_enable = 0;
			}
		}
	}
}

atbm_void atbm_lwip_disable(struct atbm_net_device *dev)
{
	struct netif *netif = atbm_priv_get_netif(dev);
	struct atbmwifi_vif *priv = netdev_drv_priv(dev);

	if (dev->lwip_enable) {
		dev->lwip_enable = 0;
		dev->lwip_queue_enable = 0;
		if (atbmwifi_is_sta_mode(priv->iftype)) {
			dhcp_stop(netif);
		} else {
			dhcpd_stop(netif);
		}

		netif_set_down(netif);
		netif_set_link_down(netif);

		{
			im_wireless_driver_callback_t driver_cb = driver_get_callback();
			if (driver_cb != NULL) {
				driver_cb(IM_WIRELESS_DRV_EVENT_DISCONNECTED, NULL);
			}
		}
	}
}

atbm_void atbm_lwip_txdone(struct atbm_net_device *dev)
{
	(void)dev;
}

atbm_void atbm_lwip_wake_queue(struct atbm_net_device *dev, int num)
{
	(void)num;
	if (!dev->lwip_queue_enable && dev->lwip_enable) {
		dev->lwip_queue_enable = 1;
		atbm_os_wakeup_event(&dev->tx_enable);
	}
}

atbm_void atbm_lwip_stop_queue(struct atbm_net_device *dev, int num)
{
	(void)num;
	if (dev->lwip_queue_enable && dev->lwip_enable) {
		dev->lwip_queue_enable = 0;
	}
}

atbm_void atbm_lwip_task_event(struct atbm_net_device *dev)
{
	(void)dev;
}

#if defined (WLAN_ZERO_COPY1)	
int atbm_os_skb_alloc_cnt =0;
int atbm_os_skb_free_cnt =0;

struct atbm_buff * atbm_dev_decriptor_os_skb(struct atbm_buff *atbm_buf , struct pbuf *p) 
{
	ATBM_OS_SKB_HEAD(atbm_buf) = p->payload;
	ATBM_OS_SKB_DATA(atbm_buf) = p->payload;
	//atbm_buf->dlen = p->len;

	atbm_buf->ref = 1;
	atbm_buf->bufferLen = p->len + WLAN_HEADROOM_SIZE;
	
	atbm_buf->pOsBuffer = p;
	atbm_buf->is_os_buffer = 1;
	atbm_os_skb_alloc_cnt++;
	/*add for wifi*/
	ATBM_OS_SKB_LEN(atbm_buf) = p->len;
	atbm_buf->Tail = ATBM_OS_SKB_DATA(atbm_buf)+ATBM_OS_SKB_LEN(atbm_buf);
}




struct atbm_buff * atbm_dev_save_free_os_skb(struct atbm_buff * atbm_buf) 
{
	struct pbuf *p = atbm_buf->pOsBuffer;
	
	if(atbm_buf->is_os_buffer){
		atbm_os_skb_free_cnt++;
		//just save addr1 and framecontrol 
		ATBM_OS_SKB_DATA(atbm_buf) = ATBM_MEM_ALIGN((void *)((atbm_uint8 *)atbm_buf + sizeof(struct atbm_buff) + ATBM_HWBUF_EXTERN_HEADROM_LEN));
		memcpy(ATBM_OS_SKB_DATA(atbm_buf),p->payload,10);
		//free tcpip pbuf
		pbuf_free(p);
		atbm_buf->pOsBuffer = ATBM_NULL;
		atbm_buf->is_os_buffer = 0;
		atbm_skb_reinit(atbm_buf);
	}
		
	
	//atbm_dev_kfree_skb(atbm_buf);
}

struct atbm_buff * atbm_dev_free_os_skb(struct atbm_buff * atbm_buf) 
{
	struct pbuf *p = atbm_buf->pOsBuffer;
	
	if(atbm_buf->is_os_buffer){
		atbm_os_skb_free_cnt++;
		pbuf_free(p);
		atbm_buf->pOsBuffer = ATBM_NULL;
		atbm_buf->is_os_buffer = 0;
	}		
	
	//atbm_dev_kfree_skb(atbm_buf);
}

#endif  //#if defined (WLAN_ZERO_COPY1)	

/****************************************************************************
 * Function:	atbm_wifi_tx_pkt_netvif
 *
 * Purpose:	This function is used to send packet to wifi driver
 *
 * Parameters: point to buffer of packet
 *
 * Returns:	None.
 ******************************************************************************/
int atbm_wifi_tx_pkt_netvif(struct netif *netif, struct pbuf *p)
{
	struct pbuf *q = p;
	struct pbuf *temp_pbuf = ATBM_NULL;
	struct atbm_buff *AtbmBuf = ATBM_NULL;
	struct atbmwifi_vif *priv = (struct atbmwifi_vif *)(netif->state);
	struct atbmwifi_common *hw_priv = priv->hw_priv;

	(void)hw_priv;

	if (priv == ATBM_NULL)
		return -1;
#if defined (WLAN_ZERO_COPY1)
	if (q->len == q->tot_len) {
		AtbmBuf = atbm_dev_alloc_skbhdr();
		if (!AtbmBuf) {
			wifi_printk(WIFI_TX, "<ERROR> tx_pkt alloc skb \n");
			return -1;
		}
		pbuf_ref(p);
		atbm_dev_decriptor_os_skb(AtbmBuf, p);
	} else
#endif /* WLAN_ZERO_COPY1 */
	{
		AtbmBuf = atbm_dev_alloc_skb(p->tot_len);
		if (!AtbmBuf) {
			ATBM_BUG_ON(1);
			wifi_printk(WIFI_TX, "<ERROR> tx_pkt alloc skb \n");
			return -1;
		}
		/* Here should copy pubf chain packet to atbmBuf */
		for (temp_pbuf = p; temp_pbuf != NULL; temp_pbuf = temp_pbuf->next) {
			atbm_memcpy(atbm_skb_put(AtbmBuf, temp_pbuf->len),
			            temp_pbuf->payload, temp_pbuf->len);
			/* if q->len==q->tot_len,it means that it is the last packet */
			if (temp_pbuf->len == temp_pbuf->tot_len) {
				break;
			}
		}
	}

	if (priv->ndev && priv->ndev->netdev_ops) {
		priv->ndev->netdev_ops->ndo_start_xmit(priv, AtbmBuf);
	} else {
		ATBM_BUG_ON(1);
		atbm_dev_kfree_skb(AtbmBuf);
	}

	return 0;
}

#if ATBM_RX_REUSE_PACKET
struct atbm_rx_pbuf {
	struct pbuf_custom p;
	struct atbm_buff *skb;
};

static void atbm_rx_pbuf_free(struct pbuf *p)
{
	struct atbm_rx_pbuf *rp = (struct atbm_rx_pbuf *)p;

	atbm_dev_kfree_skb(rp->skb);
	atbm_kfree(rp);
}
#endif /* ATBM_RX_REUSE_PACKET */

static atbm_void __atbm_wifi_rx_pkt(struct atbm_net_device *dev,
                                    struct atbm_buff *atbm_skb)
{
	struct pbuf *p = ATBM_NULL;
	atbm_uint16 len = 0;
	atbm_uint8 *data = ATBM_NULL;
	struct netif *netif = dev->nif;

	data = ATBM_OS_SKB_DATA(atbm_skb);
	/* Obtain the size of the packet and put it into the "len" variable. */
	len = ATBM_OS_SKB_LEN(atbm_skb);

	if (netif == NULL)
		goto RcvErr;
	if (len == 0)
		goto RcvErr;
#if ATBM_RX_REUSE_PACKET
	{
		/* Zero copy RX: the pbuf references the driver buffer directly and
		 * releases it through atbm_rx_pbuf_free() when lwIP is done. */
		struct atbm_rx_pbuf *rp;
		int retry_tcp_ip = 0;

		rp = (struct atbm_rx_pbuf *)atbm_kmalloc(
			sizeof(struct atbm_rx_pbuf), ATBM_GFP_ATOMIC);
		if (rp == ATBM_NULL)
			goto RcvErr;
		rp->p.custom_free_function = atbm_rx_pbuf_free;
		rp->skb = atbm_skb;

		p = pbuf_alloced_custom(PBUF_RAW, len, PBUF_REF, &rp->p, data, len);
		if (p == ATBM_NULL) {
			atbm_kfree(rp);
			goto RcvErr;
		}
retry:
		if (netif->input) {
			if (netif->input(p, netif) != ERR_OK)
				goto AllocErr;
		} else {
			goto AllocErr;
		}
exit:
		return;
AllocErr:
		if (++retry_tcp_ip < 4) {
			os_thread_yield();
			goto retry;
		}
		iot_printf("err\n");
		pbuf_free(p);
		goto exit;
RcvErr:
		atbm_dev_kfree_skb(atbm_skb);
		goto exit;
	}
#else
	/* p = pbuf_alloc(PBUF_RAW, len, PBUF_POOL); */
	p = pbuf_alloc(PBUF_RAW, len, PBUF_RAM);
	if (p == ATBM_NULL) {
		ATBM_BUG_ON(1);
		goto AllocErr;
	}
	pbuf_take(p, data, len);
	/* full packet send to tcpip_thread to process */
	if (netif->input) {
		if (netif->input(p, netif) != ERR_OK)
			goto AllocErr;
	} else {
		goto AllocErr;
	}
	atbm_dev_kfree_skb(atbm_skb);
	return;
AllocErr:
	if (p) {
		pbuf_free(p);
	}
RcvErr:
	atbm_dev_kfree_skb(atbm_skb);
	atbm_skb = ATBM_NULL;
	p = ATBM_NULL;
	return;
#endif /* ATBM_RX_REUSE_PACKET */
}

atbm_uint32 atbm_wifi_rx_pkt(struct atbm_net_device *dev,
                             struct atbm_buff *at_skb)
{
	struct eth_hdr *ethhdr;

	ethhdr = (struct eth_hdr *)ATBM_OS_SKB_DATA(at_skb);

	switch (htons(ethhdr->type)) {
	/* IP or ARP packet? */
	case ETHTYPE_IP:
	case ETHTYPE_ARP:
	case ETHTYPE_IPV6:
	case 0x888E:
#if PPPOE_SUPPORT
	/* PPPoE packet? */
	case ETHTYPE_PPPOEDISC:
	case ETHTYPE_PPPOE:
#endif /* PPPOE_SUPPORT */
		/* full packet send to tcpip_thread to process */
		__atbm_wifi_rx_pkt(dev, at_skb);
		break;
	default:
		atbm_dev_kfree_skb(at_skb);
		break;
	}
	return 0;
}

struct tcpip_opt lwip_tcp_opt = {
	.net_init        = atbm_lwip_init,
	.net_enable      = atbm_lwip_enable,
	.net_disable     = atbm_lwip_disable,
	.net_rx          = atbm_wifi_rx_pkt,
	.net_tx_done     = atbm_lwip_txdone,
	.net_start_queue = atbm_lwip_wake_queue,
	.net_stop_queue  = atbm_lwip_stop_queue,
	.net_task_event  = atbm_lwip_task_event,
};
