#include "hardware.h"
#include "formats.h"
#include "board.h"
#include "gpio.h"
#include "spi.h"

#if WITHSPIHW || WITHSPISW || WITHSPIDEV

static const spi_speeds_t MCP3208_SPISPEED = SPIC_SPEED400k;
static const spi_modes_t MCP3208_SPISMODE = SPIC_MODE3;

// Read ADC MCP3204/MCP3208
uint_fast16_t
mcp3208_read(
	spitarget_t target,
	uint_fast8_t diff,
	uint_fast8_t adci,
	uint_fast8_t * valid
	)
{
	// сдвинуто, чтобы позиция временной диаграммы,
	// где формируется время выборки, не попадала на паузу между байтами.
	const uint_fast8_t cmd1 = 0x10 | (diff ? 0x00 : 0x08) | (adci & 0x07);
	uint_fast32_t rv;

	enum { LSBPOS = 0 };

	// Работа совместно с фоновым обменом SPI по прерываниям

#if WITHSPI32BIT
	uint32_t txbuf [1];
	uint32_t rxbuf [ARRAY_SIZE(txbuf)];

	txbuf [0] = (uint_fast32_t) cmd1 << (LSBPOS + 14);

	prog_spi_exchange32(target, MCP3208_SPISPEED, MCP3208_SPISMODE, txbuf, rxbuf, ARRAY_SIZE(txbuf));

	rv = rxbuf [0];
#else
	uint8_t txbuf [4];
	uint8_t rxbuf [ARRAY_SIZE(txbuf)];

	USBD_poke_u32_BE(txbuf, (uint_fast32_t) cmd1 << (LSBPOS + 14));

	prog_spi_exchange(target, MCP3208_SPISPEED, MCP3208_SPISMODE, txbuf, rxbuf, ARRAY_SIZE(txbuf));

	rv = USBD_peek_u32_BE(rxbuf);
#endif /* WITHSPI32BIT */

	if (valid) {
		* valid = ((rv >> (LSBPOS + 12)) & 0x01) == 0;
	}
	return (rv >> LSBPOS) & 0xFFF;
}


#endif /* WITHSPIHW || WITHSPISW || WITHSPIDEV */

