/*
 * hci_transport_h2_usbh.h
 * HCI Transport API declaration for EHCI/OHCI USB Host Stack
 */

#ifndef HCI_TRANSPORT_H2_USBH_H_
#define HCI_TRANSPORT_H2_USBH_H_

#include <stdint.h>
#include "btstack_defines.h"
#include "hci_transport.h"

#ifdef __cplusplus
extern "C" {
#endif

const hci_transport_t * hci_transport_h2_usbh_instance(void);

#ifdef __cplusplus
}
#endif

#endif /* HCI_TRANSPORT_H2_USBH_H_ */
