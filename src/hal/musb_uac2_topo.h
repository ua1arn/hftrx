/*
 * musb_uac2_topo.h
 * Обработчики запросов топологии USB Audio Class 2.0 (UAC2)
 */

#ifndef MUSB_UAC2_TOPO_H_
#define MUSB_UAC2_TOPO_H_

#include "musb_dev.h"
#include "musb_uac2.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Главный диспетчер Class-запросов топологии UAC2 (вызывается из uac2_handle_class_request) */
bool uac2_topology_class_request(uac2_inst_t *uac, const usb_setup_t *setup);

#ifdef __cplusplus
}
#endif

#endif /* MUSB_UAC2_TOPO_H_ */
