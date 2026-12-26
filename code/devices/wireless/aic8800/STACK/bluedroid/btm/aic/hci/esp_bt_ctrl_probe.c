#include <string.h>
#include "device/controller.h"
#include "hci/hci_layer.h"
#include "hci/hci_packet_factory.h"
#include "hci/hci_packet_parser.h"
#include "stack/hcidefs.h"

#include "aic_log.h" /* 平台日志接口: BT 模块 DBG_BT_ERR/DBG_BT_INF */

void aic_bt_probe_controller_caps(void)
{
	const controller_t *ctrl;
	const hci_t *hci;
	const hci_packet_factory_t *fact;
	const hci_packet_parser_t *parse;
	const bt_bdaddr_t *addr;
	bt_device_features_t feat;
	BT_HDR *rsp;
	const uint8_t *f;
	int dual;
	int ssp;

	ctrl = controller_get_interface();
	if (ctrl == NULL || !ctrl->get_is_ready()) {
		return;
	}

	hci = hci_layer_get_interface();
	fact = hci_packet_factory_get_interface();
	parse = hci_packet_parser_get_interface();
	if (hci == NULL || fact == NULL || parse == NULL) {
		return;
	}

	memset(&feat, 0, sizeof(feat));
	rsp = (BT_HDR *)future_await(
		hci->transmit_command_futured(fact->make_read_local_supported_features()));
	if (rsp == NULL) {
		return;
	}
	parse->parse_read_local_supported_features_response(rsp, &feat);
	f = feat.as_array;
	dual = (!HCI_BREDR_NOT_SPT_SUPPORTED(f) && HCI_FEATURES_KNOWN(f)) ? 1 : 0;
	ssp = HCI_SIMPLE_PAIRING_SUPPORTED(f) ? 1 : 0;

	addr = ctrl->get_address();
	if (addr != NULL) {
		DBG_BT_INF("bdaddr %02x:%02x:%02x:%02x:%02x:%02x dual=%d ssp=%d\n",
		        addr->address[0], addr->address[1], addr->address[2],
		        addr->address[3], addr->address[4], addr->address[5],
		        dual, ssp);
	} else {
		DBG_BT_INF("ctrl dual=%d ssp=%d\n", dual, ssp);
	}
}
