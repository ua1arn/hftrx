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
#include "btstack_hftrx_audio_spp.h"

/* Внешние функции вашего BSP (hftrx) */
//extern uint32_t board_get_time_ms(void);
//extern void     board_spinlock_irq_save(void);
//extern void     board_spinlock_irq_restore(void);
//extern void     board_cpu_wfi_sleep(void);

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

///* ============================================================================
// * 2. ИНИЦИАЛИЗАЦИЯ СТЕКА И HCI-ТРАНСПОРТА
// * ============================================================================ */
//
///* Пример для HCI UART H4 (если используется USB HCI — подставляется hci_transport_usb_instance()) */
//extern const btstack_uart_block_t *hal_uart_dma_instance(void);
//
//static hci_transport_config_uart_t hci_uart_config = {
//    .type          = HCI_TRANSPORT_CONFIG_UART,
//    .baudrate_init = 115200,
//    .baudrate_main = 921600,
//    .flowcontrol   = 1,
//    .device_name   = NULL,
//};
//
//void btstack_baremetal_init(void) {
//    /* 1. Инициализация статических пулов памяти (согласно btstack_config.h) */
//    btstack_memory_init();
//
//    /* 2. Инициализация bare-metal цикла событий */
//    btstack_run_loop_init(btstack_run_loop_embedded_get_instance());
//
//    /* 3. Привязка HCI-транспорта к вашему UART DMA или USB драйверу */
//    const btstack_uart_block_t *uart_driver = hal_uart_dma_instance();
//    const hci_transport_t      *transport   = hci_transport_h4_instance(uart_driver);
//    hci_init(transport, (void *)&hci_uart_config);
//
//    /* (Опционально) Подключение чипсета контроллера (Cypress/Infineon, Realtek, TI, Intel)
//     * hci_set_chipset(btstack_chipset_bcm_instance());
//     */
//
//    /* 4. Регистрация сервисов HSP + SPP + NVRAM Link Keys и включение контроллера */
//    btstack_hftrx_app_init();
//}
//
///* ============================================================================
// * 3. ВЫЗОВ В ГЛАВНОМ ЦИКЛЕ (SUPERLOOP) ПРОШИВКИ
// * ============================================================================ */
//
//void btstack_baremetal_poll(void) {
//    /* Выполняет один шаг диспетчера событий и таймеров BTstack без блокировки */
//    btstack_run_loop_embedded_execute_once();
//}

#if 0
static int btactive;


static btstack_packet_callback_registration_t hci_event_callback_registration;
static btstack_tlv_flash_bank_t btstack_tlv_flash_bank_context;
//static hal_flash_bank_stm32_t   hal_flash_bank_context;

//// hal_time_ms.h
//#include "hal_time_ms.h"
//uint32_t hal_time_ms(void){
//    return HAL_GetTick();
//}

//#define HAL_FLASH_BANK_SIZE (128 * 1024)
//#define HAL_FLASH_BANK_0_ADDR 0x080C0000
//#define HAL_FLASH_BANK_1_ADDR 0x080E0000
//#define HAL_FLASH_BANK_0_SECTOR FLASH_SECTOR_10
//#define HAL_FLASH_BANK_1_SECTOR FLASH_SECTOR_11

//int btstack_main(int argc, char ** argv);

// main.c
static void port_packet_handler (uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size){
    UNUSED(size);
    UNUSED(channel);
    bd_addr_t local_addr;
	bd_addr_t address;
    if (packet_type != HCI_EVENT_PACKET) return;
//#if 1
//    PRINTF("port_packet_handler: hci_event=0x%02X\n", (unsigned) hci_event_packet_get_type(packet));
//    return;
//#endif
    switch(hci_event_packet_get_type(packet))
    {
    case BTSTACK_EVENT_SCAN_MODE_CHANGED:
        PRINTF("port: BTSTACK_EVENT_SCAN_MODE_CHANGED\n");
    	break;
    case BTSTACK_EVENT_STATE:
        switch (btstack_event_state_get_state(packet))
		{
		case HCI_STATE_INITIALIZING:
			PRINTF("port: HCI_STATE_INITIALIZING\n");
			break;
		case HCI_STATE_WORKING:
			gap_local_bd_addr(local_addr);
			PRINTF("port: BTstack up and running on %s.\n", bd_addr_to_str(local_addr));
			break;
		default:
			PRINTF("port: BTstack hci_state=%u.\n", (unsigned) btstack_event_state_get_state(packet));
			break;
		}
		break;
	case HCI_EVENT_COMMAND_STATUS:
		break;

    case HCI_EVENT_PIN_CODE_REQUEST:
        PRINTF("port: Pin code request - using '0000'\n");
        hci_event_pin_code_request_get_bd_addr(packet, address);
        gap_pin_code_response(address, "0000");
        break;
    case GAP_EVENT_PAIRING_COMPLETE:
        PRINTF("port: Paired!\n");
        break;
    case HCI_EVENT_QOS_SETUP_COMPLETE:
        //PRINTF("port: HCI_EVENT_QOS_SETUP_COMPLETE!\n");
        break;

    case HCI_EVENT_USER_CONFIRMATION_REQUEST:
        // ssp: inform about user confirmation request
        PRINTF("port: User Confirmation Request with numeric value '%06" PRIu32 "'\n", little_endian_read_32(packet, 8));
        PRINTF("port: User Confirmation Auto accept\n");
        hci_event_user_confirmation_request_get_bd_addr(packet, address);
        gap_ssp_confirmation_response(address);
        break;
    case HCI_EVENT_DISCONNECTION_COMPLETE:
        PRINTF("port: Disconnection!, reason=0x%04X\n", hci_event_disconnection_complete_get_reason(packet));
    	break;
	default:
		break;
    }
}

void btstack_assert_failed(const char * file, uint16_t line_nr){
    PRINTF("ASSERT in %s, line %u failed - HALT\n", file, line_nr);
    while(1);
}

static uint32_t hal_fram_get_size(void * context){
//	hal_flash_bank_t * self = (hal_flash_bank_t *) context;
	unsigned tlvbase;
	const unsigned tlvsize = nvram_tlv_getparam(& tlvbase);
	return tlvsize;;
}

static uint32_t hal_fram_get_alignment(void * context){
    UNUSED(context);
    return 1;
}

static void hal_fram_erase(void * context, int bank)
{
//	PRINTF("hal_fram_erase:\n");
//	unsigned tlvbase;
//	const unsigned tlvsize = nvram_tlv_getparam(& tlvbase);
//	for (unsigned i = 0; i < tlvsize; ++ i)
//	{
//		save_i8(tlvbase + i, 0xFF);
//	}
}

static void hal_fram_read(void * context, int bank, uint32_t offset, uint8_t * buffer, uint32_t size)
{
	//PRINTF("hal_fram_read: bank=%u, off=%u, size=%u\n", (unsigned) bank, (unsigned) offset, (unsigned) size);
	unsigned tlvbase;
	const unsigned tlvsize = nvram_tlv_getparam(& tlvbase);
	ASSERT(offset + size <= tlvsize);
	nvram_read(tlvbase + offset, buffer, size);
}

static void hal_fram_write(void * context, int bank, uint32_t offset, const uint8_t * data, uint32_t size){
//	hal_flash_bank_t * self = (hal_flash_bank_t *) context;

//	if (bank > 1) return;
//	if (offset > self->sector_size) return;
//	if ((offset + size) > self->sector_size) return;
//
//	unsigned int i;
//	HAL_FLASH_Unlock();
//	for (i=0;i<size;i++){
//		HAL_FLASH_Program(FLASH_TYPEPROGRAM_BYTE, self->banks[bank] + offset +i, data[i]);
//	}
//	HAL_FLASH_Lock();
	//printhex(0, data, size);
	//PRINTF("hal_fram_write: bank=%u, off=%u, size=%u\n", (unsigned) bank, (unsigned) offset, (unsigned) size);
	unsigned tlvbase;
	const unsigned tlvsize = nvram_tlv_getparam(& tlvbase);
	ASSERT(offset + size <= tlvsize);
	nvram_write(tlvbase + offset, data, size);
}

static const hal_flash_bank_t hal_fram_bank_impl = {
	/* uint32_t (*get_size)() */         &hal_fram_get_size,
	/* uint32_t (*get_alignment)(..); */ &hal_fram_get_alignment,
	/* void (*erase)(..);             */ &hal_fram_erase,
	/* void (*read)(..);              */ &hal_fram_read,
	/* void (*write)(..);             */ &hal_fram_write,
};
#endif

//////////////////////////////////////////////

#if WITHUSEUSBBTAUDIO && 0
#define DRIVER_POLL_INTERVAL_MS          ((BTSSCALE * 10) - 1)	// вызов раз в 10 мс btstack_run_loop_embedded_execute_once

// client
static void (*playback_callback)(int16_t * buffer, uint16_t num_samples, const btstack_audio_context_t * context);	// получаем сэмплы для воспроизвеление
static void (*recording_callback)(const int16_t * buffer, uint16_t num_samples, const btstack_audio_context_t * context);	// отдаем сэмплы из трансивера

// timer to fill output ring buffer
static btstack_timer_source_t  driver_timer_sink;
static btstack_timer_source_t  driver_timer_source;

static int source_active;
static int sink_active;
static uint32_t sink_samplerate;
static uint32_t source_samplerate;
static uint32_t sink_channels;
static uint32_t source_channels;

static int btstack_audio_storch_sink_init(
	    uint8_t channels,
	    uint32_t samplerate,
	    void (*playback)(int16_t * buffer, uint16_t num_samples, const btstack_audio_context_t * context)
){
	////PRINTF("%s:\n", __func__);
	PRINTF("btstack_audio_storch_sink_init: channels=%u, samplerate=%u\n", (unsigned) channels, (unsigned) samplerate);
    btstack_assert(playback != NULL);
    btstack_assert(channels != 0);

#ifdef HAVE_HAL_AUDIO_SINK_STEREO_ONLY
    // always use stereo from hal, duplicate samples if needed
    output_duplicate_samples = channels != 2;
    channels = 2;
#endif

    playback_callback  = playback;
    sink_samplerate = samplerate;
    sink_channels = channels;
    //hal_audio_sink_init(channels, samplerate, &btstack_audio_audio_played);

    return 0;
}

// Звук в трансивер
static void driver_timer_handler_sink(btstack_timer_source_t * ts){
	const btstack_audio_context_t * ctx = NULL;
	//PRINTF("%s:\n", __func__);
	uintptr_t addr;
	switch (sink_samplerate)
	{
	case 44100:
		addr = allocate_dmabufferbtout44p1k();
		(*playback_callback)((int16_t *) addr, datasize_dmabufferbtout44p1k() / sizeof (int16_t) / sink_channels, ctx);
		//printhex(0, (int16_t *) addr, datasize_dmabufferbtout44p1k());
		save_dmabufferbtout44p1k(addr);
		break;
	case 32000:
		addr = allocate_dmabufferbtout32k();
		(*playback_callback)((int16_t *) addr, datasize_dmabufferbtout32k() / sizeof (int16_t) / sink_channels, ctx);
		//printhex(0, (int16_t *) addr, datasize_dmabufferbtout32k());
		save_dmabufferbtout32k(addr);
		break;
	case 16000:
		addr = allocate_dmabufferbtout16k();
		(*playback_callback)((int16_t *) addr, datasize_dmabufferbtout16k() / sizeof (int16_t) / sink_channels, ctx);
		//printhex(0, (int16_t *) addr, datasize_dmabufferbtout16k());
		save_dmabufferbtout16k(addr);
		break;
	case 8000:
		addr = allocate_dmabufferbtout8k();
		(*playback_callback)((int16_t *) addr, datasize_dmabufferbtout8k() / sizeof (int16_t) / sink_channels, ctx);
		//printhex(0, (int16_t *) addr, datasize_dmabufferbtout16k());
		save_dmabufferbtout8k(addr);
		break;
	default:
		TP();
		break;
	}
    // playback buffer ready to fill
//    while (output_buffer_to_play != output_buffer_to_fill){
//        (*playback_callback)(output_buffers[output_buffer_to_fill], NUM_FRAMES_PER_PA_BUFFER);
//
//        // next
//        output_buffer_to_fill = (output_buffer_to_fill + 1 ) % NUM_OUTPUT_BUFFERS;
//    }

    // re-set timer
    //btstack_run_loop_set_timer(&driver_timer_sink, DRIVER_POLL_INTERVAL_MS);
    ts->timeout += DRIVER_POLL_INTERVAL_MS;
    btstack_run_loop_add_timer(ts);
}

// Звук из трансивера
static void driver_timer_handler_source(btstack_timer_source_t * ts){
	const btstack_audio_context_t * ctx = NULL;
	//PRINTF("%s:\n", __func__);
   // recording buffer ready to process
//    if (input_buffer_to_record != input_buffer_to_fill){
//
//        (*recording_callback)(input_buffers[input_buffer_to_record], NUM_FRAMES_PER_PA_BUFFER);
//
//        // next
//        input_buffer_to_record = (input_buffer_to_record + 1 ) % NUM_INPUT_BUFFERS;
//    }
	uintptr_t addr;
	switch (source_samplerate)
	{
	case 44100:
		addr = getfilled_dmabufferbtin44p1k();
		if (addr != 0)
		{
			ASSERT(recording_callback != NULL);
			(*recording_callback)((int16_t *) addr, datasize_dmabufferbtin44p1k() / sizeof (int16_t) / source_channels, ctx);
			release_dmabufferbtin44p1k(addr);
		}
		break;
	case 32000:
		addr = getfilled_dmabufferbtin32k();
		if (addr != 0)
		{
			ASSERT(recording_callback != NULL);
			(*recording_callback)((int16_t *) addr, datasize_dmabufferbtin32k() / sizeof (int16_t) / source_channels, ctx);
			release_dmabufferbtin32k(addr);
		}
		break;
	case 16000:
		addr = getfilled_dmabufferbtin16k();
		if (addr != 0)
		{
			ASSERT(recording_callback != NULL);
			(*recording_callback)((int16_t *) addr, datasize_dmabufferbtin16k() / sizeof (int16_t) / source_channels, ctx);
			release_dmabufferbtin16k(addr);
		}
		break;
	case 8000:
		addr = getfilled_dmabufferbtin8k();
		if (addr != 0)
		{
			ASSERT(recording_callback != NULL);
			(*recording_callback)((int16_t *) addr, datasize_dmabufferbtin8k() / sizeof (int16_t) / source_channels, ctx);
			release_dmabufferbtin8k(addr);
		}
		break;
	default:
		TP();
		break;
	}

    // re-set timer
    //btstack_run_loop_set_timer(ts, DRIVER_POLL_INTERVAL_MS);
    ts->timeout += DRIVER_POLL_INTERVAL_MS;
    btstack_run_loop_add_timer(ts);
}

static uint32_t btstack_audio_storch_sink_get_samplerate(void) {
    return ARMSAIRATE;//BSP_AUDIO_OUT_GetFrequency();
}

static int btstack_audio_storch_source_init(
	    uint8_t channels,
	    uint32_t samplerate,
	    void (*recording)(const int16_t * buffer, uint16_t num_samples, const btstack_audio_context_t * context)
){
	//PRINTF("%s:\n", __func__);
    if (!recording){
        PRINTF("No recording callback\n");
        return 1;
    }

    PRINTF("btstack_audio_storch_source_init: channels=%u, samplerate=%u\n", (unsigned) channels, (unsigned) samplerate);
    recording_callback  = recording;
    source_samplerate = samplerate;
    source_channels = channels;
//    hal_audio_source_init(channels, samplerate, &btstack_audio_audio_recorded);

    return 0;
}

static uint32_t btstack_audio_storch_source_get_samplerate(void) {
	//PRINTF("%s:\n", __func__);
    return source_samplerate;
}

static void btstack_audio_storch_sink_set_volume(uint8_t volume){
    UNUSED(volume);
	//PRINTF("%s:\n", __func__);
}

static void btstack_audio_storch_source_set_gain(uint8_t gain){
    UNUSED(gain);
	//PRINTF("%s:\n", __func__);
}

static void btstack_audio_storch_sink_start_stream(void){
	//PRINTF("%s:\n", __func__);
//    output_buffer_count   = hal_audio_sink_get_num_output_buffers();
//    output_buffer_samples = hal_audio_sink_get_num_output_buffer_samples();
//
//    btstack_assert(output_buffer_samples > 0);
//
//    // pre-fill HAL buffers
//    uint16_t i;
//    for (i=0;i<output_buffer_count;i++){
//        int16_t * buffer = hal_audio_sink_get_output_buffer(i);
//        (*playback_callback)(buffer, output_buffer_samples);
//    }
//
//    output_buffer_to_play = 0;
//    output_buffer_to_fill = 0;
//
//    // start playback
//    hal_audio_sink_start();
//
    // start timer
    btstack_run_loop_set_timer_handler(&driver_timer_sink, &driver_timer_handler_sink);
    btstack_run_loop_set_timer(&driver_timer_sink, DRIVER_POLL_INTERVAL_MS);
    btstack_run_loop_add_timer(&driver_timer_sink);

    // state
    sink_active = 1;
}

static void btstack_audio_storch_source_start_stream(void){
    // just started, no data ready
	//PRINTF("%s:\n", __func__);
//    input_buffer_ready = 0;
//
//    // start recording
//    hal_audio_source_start();
//
    // start timer
    btstack_run_loop_set_timer_handler(&driver_timer_source, &driver_timer_handler_source);
    btstack_run_loop_set_timer(&driver_timer_source, DRIVER_POLL_INTERVAL_MS);
    btstack_run_loop_add_timer(&driver_timer_source);

    // state
    source_active = 1;
}

static void btstack_audio_storch_sink_stop_stream(void){
    // stop stream
	//PRINTF("%s:\n", __func__);
//    hal_audio_sink_stop();
    // stop timer
    btstack_run_loop_remove_timer(&driver_timer_sink);
    // state
    sink_active = 0;
}

static void btstack_audio_storch_source_stop_stream(void){
    // stop stream
	//PRINTF("%s:\n", __func__);
//    hal_audio_source_stop();
    // stop timer
    btstack_run_loop_remove_timer(&driver_timer_source);
    // state
    source_active = 0;
}

static void btstack_audio_storch_sink_close(void){
    // stop stream if needed
    if (sink_active){
        btstack_audio_storch_sink_stop_stream();
    }
    // close HAL
//    hal_audio_sink_close();
}

static void btstack_audio_storch_source_close(void){
    // stop stream if needed
	//PRINTF("%s:\n", __func__);
    if (source_active){
        btstack_audio_storch_source_stop_stream();
    }
    // close HAL
//    hal_audio_source_close();
}

static const btstack_audio_sink_t btstack_audio_storch_sink = {
        .init           = &btstack_audio_storch_sink_init,
        .get_samplerate = &btstack_audio_storch_sink_get_samplerate,
        .set_volume     = &btstack_audio_storch_sink_set_volume,
        .start_stream   = &btstack_audio_storch_sink_start_stream,
        .stop_stream    = &btstack_audio_storch_sink_stop_stream,
        .close          = &btstack_audio_storch_sink_close
};

static const btstack_audio_source_t btstack_audio_storch_source = {
        .init           = &btstack_audio_storch_source_init,
        .get_samplerate = &btstack_audio_storch_source_get_samplerate,
        .set_gain       = &btstack_audio_storch_source_set_gain,
        .start_stream   = &btstack_audio_storch_source_start_stream,
        .stop_stream    = &btstack_audio_storch_source_stop_stream,
        .close          = &btstack_audio_storch_source_close
};

const btstack_audio_sink_t * btstack_audio_storch_sink_get_instance(void){
    return &btstack_audio_storch_sink;
}

const btstack_audio_source_t * btstack_audio_storch_source_get_instance(void){
    return &btstack_audio_storch_source;
}
#endif /* WITHUSEUSBBTAUDIO */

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
	btstack_run_loop_embedded_execute_once();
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

