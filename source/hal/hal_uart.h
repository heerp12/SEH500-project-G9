/*
 * hal_uart.h - UART0 (OpenSDA virtual COM port, PTB16 RX / PTB17 TX).
 *
 * RX: interrupt driven, bytes go into a ring buffer read by the main loop.
 * TX: blocking (fsl_uart UART_WriteBlocking).
 *
 * UART0 is used for the binary protocol, so the SDK debug console
 * (PRINTF) must NOT be initialised on it.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#ifndef HAL_UART_H_
#define HAL_UART_H_

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define HAL_UART_BAUD     115200u
#define HAL_UART_RX_SIZE  1024u    /* power of two */

void     hal_uart_init(uint32_t baud);
bool     hal_uart_read_byte(uint8_t *b);
void     hal_uart_write(const uint8_t *data, size_t len);
uint32_t hal_uart_overruns(void);  /* hardware overruns (OR flag)    */
uint32_t hal_uart_rx_dropped(void);/* ring buffer full drops         */

#endif /* HAL_UART_H_ */
