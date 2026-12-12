/*
 * Copyright (C) 2020 BlueKitchen GmbH
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the copyright holders nor the names of
 *    contributors may be used to endorse or promote products derived
 *    from this software without specific prior written permission.
 * 4. Any redistribution, use, or modification is done solely for
 *    personal benefit and not for any commercial purpose or for
 *    monetary gain.
 *
 * THIS SOFTWARE IS PROVIDED BY BLUEKITCHEN GMBH AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
 * FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL BLUEKITCHEN
 * GMBH OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
 * BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS
 * OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
 * AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF
 * THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 * Please inquire about commercial licensing options at
 * contact@bluekitchen-gmbh.com
 *
 */

#include "hardware.h"
#include "board.h"
#include "formats.h"

#if WITHUSEUSBBT

#include "buffers.h"
#include "clocks.h"
#include "audio.h"

#include "port.h"

#include <stdio.h>
#include <stddef.h>

#include "port.h"
#include "btstack.h"
#include "btstack_debug.h"
#include "btstack_audio.h"
#include "btstack_run_loop_embedded.h"
#include "btstack_tlv.h"
#include "btstack_tlv_flash_bank.h"
#include "ble/le_device_db_tlv.h"
#include "classic/btstack_link_key_db_tlv.h"
//#include "hal_flash_bank_stm32.h"
#include "hci_transport.h"
#include "hci_transport_h2_stm32.h"
//#include "hci_transport_h2_tinyusb.h"
//#include "hci_transport_h2_cherryusb.h"
#include "hci_transport_h2_usbh.h"

#include "btstack_hftrx_audio_spp.h"

#ifdef ENABLE_SEGGER_RTT
#include "SEGGER_RTT.h"
#include "hci_dump_segger_rtt_stdout.h"
#else
#include "hci_dump_embedded_stdout.h"
#endif

#include <stdint.h>
#include "btstack.h"
#include "btstack_run_loop_embedded.h"

#include "src/ehci/usbh_bt.h"
/* ============================================================================
 * 1. ОБЯЗАТЕЛЬНЫЕ ФУНКЦИИ HAL ДЛЯ BTSTACK_RUN_LOOP_EMBEDDED
 * ============================================================================ */

/* Возвращает монотонное время в миллисекундах (требуется при HAVE_EMBEDDED_TIME_MS) */
uint32_t hal_time_ms(void) {
    return sys_now();
}

static IRQL_t irqls [HARDWARE_NCORES];
static LCLSPINLOCK_t cs = IRQLSPINLOCK_INIT;

/* Вход в критическую секцию (защита очереди событий от прерываний DMA/UART/USB) */
void hal_cpu_disable_irqs(void) {
	IRQLSPIN_LOCK_YIELD(& cs, & irqls [arm_hardware_cpuid()], IRQL_SYSTEM);
}

/* Выход из критической секции */
void hal_cpu_enable_irqs(void) {
	IRQLSPIN_UNLOCK(& cs, irqls [arm_hardware_cpuid()]);
}

/* Атомарное разрешение прерываний и перевод ядра в сон (WFI) при простое run-loop */
void hal_cpu_enable_irqs_and_sleep(void) {
	IRQLSPIN_UNLOCK(& cs, irqls [arm_hardware_cpuid()]);
    //board_cpu_wfi_sleep(); /* Если главный цикл hftrx не должен спать — оставьте пустым */
}

//////////////////////////////////////////////

uint_fast8_t hamradio_get_usbbth_active(void)
{
	return hftrx_bt_spp_is_connected();
}

uint_fast8_t buffers_get_btoutactive(void)
{
	return bt_audio_is_connected();
}


static void dpc_0p01_s_timer_fn(void * ctx)
{
	(void) ctx;
	if (usbh_bt_is_ready())
	{
		btstack_run_loop_poll_data_sources_from_irq();
		btstack_run_loop_embedded_execute_once();
	}
}

static dpcobj_t dpcobspooij;

static void dpc_bt_init_fn(void * ctx)
{
	TP();
	btstack_baremetal_init();

	dpcobj_initialize(& dpcobspooij, dpc_0p01_s_timer_fn, NULL, "dpc_0p01_s_timer_fn");
	board_dpc_addentry(& dpcobspooij, board_dpc_coreid());
	TP();
}

static void dpc_bt_deinit_fn(void * ctx)
{
	TP();
	board_dpc_delentry(& dpcobspooij);
	btstack_baremetal_deinit();
	TP();
}

static dpcobj_t dpcobjinit;
static dpcobj_t dpcobjdeinit;

void usbh_bt_on_attached(struct usbh_dev *dev)
{

	(void)dev;

	dpcobj_initialize(& dpcobjinit, dpc_bt_init_fn, NULL, "dpc_init_fn");
	board_dpc_call(& dpcobjinit, board_dpc_coreid());

}
void     usbh_bt_on_detached(void)
{
	dpcobj_initialize(& dpcobjdeinit, dpc_bt_deinit_fn, NULL, "dpc_bt_deinit_fn");
	board_dpc_call(& dpcobjdeinit, board_dpc_coreid());

}

/* Bluetooth initialize */
void bt_initialize(void)
{
	PRINTF("bt_initialize start\n");

	PRINTF("bt_initialize done\n");
}


#else  /* WITHUSEUSBBT */

void bt_initialize(void)
{

}

void tuh_bth_mount_cb(uint8_t idx)
{
	PRINTF("tuh_bth_mount_cb: idx=%u\n", idx);
}

void tuh_bth_umount_cb(uint8_t idx)
{
	PRINTF("tuh_bth_umount_cb: idx=%u\n", idx);
}

uint_fast8_t hamradio_get_usbbth_active(void)
{
	return 0;
}

uint_fast8_t buffers_get_btoutactive(void)
{
	return 0;
}

#endif /* WITHUSEUSBBT */


void btspp_tx(void * ctx, uint_fast8_t c)            /* передача символа после прерывания о готовности передатчика - вызывается из HARDWARE_CDC_ONTXCHAR */
{

}
void btspp_enabletx(uint_fast8_t state)    /* вызывается из обработчика прерываний */
{

}
void btspp_enablerx(uint_fast8_t state)    /* вызывается из обработчика прерываний */
{

}

