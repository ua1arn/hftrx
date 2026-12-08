/*
 * musb_uac1_topo.h
 * Обработчики запросов топологии и управления частотой USB Audio Class 1.0 (UAC1)
 */

#ifndef MUSB_UAC1_TOPO_H_
#define MUSB_UAC1_TOPO_H_

#include "musb_dev.h"
#include "musb_uac1.h"

#ifdef __cplusplus
extern "C" {
#endif

bool uac1_topology_class_request(uac1_inst_t *uac, const usb_setup_t *setup);

#ifdef __cplusplus
}
#endif

#endif /* MUSB_UAC1_TOPO_H_ */
