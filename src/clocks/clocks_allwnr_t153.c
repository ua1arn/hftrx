/* $Id$ */
//
// Проект HF Dream Receiver (КВ приёмник мечты)
// автор Гена Завидовский mgs2001@mail.ru
// UA1ARN
//

#include "hardware.h"	/* зависящие от процессора функции работы с портами */
#include "formats.h"	// for debug prints

#include "board.h"
#include "gpio.h"
#include "clocks.h"

#if CPUSTYLE_T153
uint_fast32_t allwnr_t153_get_arm_freq(void)
{
	return 24000000;
}
uint_fast32_t allwnr_t153_get_uart_freq(void)
{
	return 24000000;
}
uint_fast32_t allwnr_t153_get_twi_freq(void)
{
	return 24000000;
}

#endif /* CPUSTYLE_T153 */

