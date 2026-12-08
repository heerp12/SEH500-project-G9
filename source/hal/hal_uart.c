/*
 * hal_uart.c - UART0 with RX interrupt + ring buffer.
 *
 * UART0 on the K64F has an 8-byte RX FIFO. The SDK default config sets the
 * RX watermark to 1, so RDRF (and the interrupt) is raised as soon as one
 * byte is waiting. The ISR drains the whole FIFO each time.
 *
 * Note: the SDK UART adapter (component/uart) only defines its own
 * UART0_RX_TX_IRQHandler when UART_ADAPTER_NON_BLOCKING_MODE > 0, which is
 * not the case in this project, so the handler below does not clash.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#include "hal/hal_uart.h"
#include "protocol/ringbuf.h"
#include "fsl_common.h"
#include "fsl_clock.h"
#include "fsl_uart.h"

#define UART_IRQ_PRIO 1u   /* highest of our interrupts: never lose RX bytes */

static uint8_t   s_rx_storage[HAL_UART_RX_SIZE];
static ringbuf_t s_rx;
static volatile uint32_t s_overruns;

void hal_uart_init(uint32_t baud)
{
    uart_config_t cfg;

    ringbuf_init(&s_rx, s_rx_storage, HAL_UART_RX_SIZE);

    /* Pins PTB16/PTB17 are already muxed by BOARD_InitBootPins(). */
    UART_GetDefaultConfig(&cfg);       /* 8N1, FIFO on, RX watermark 1 */
    cfg.baudRate_Bps = baud;
    cfg.enableTx     = true;
    cfg.enableRx     = true;
    /* UART0 and UART1 are clocked from the core/system clock. */
    (void)UART_Init(UART0, &cfg, CLOCK_GetFreq(kCLOCK_CoreSysClk));

    UART_EnableInterrupts(UART0, kUART_RxDataRegFullInterruptEnable |
                                 kUART_RxOverrunInterruptEnable);
    NVIC_SetPriority(UART0_RX_TX_IRQn, UART_IRQ_PRIO);
    EnableIRQ(UART0_RX_TX_IRQn);
}

bool hal_uart_read_byte(uint8_t *b)
{
    return ringbuf_get(&s_rx, b);
}

void hal_uart_write(const uint8_t *data, size_t len)
{
    (void)UART_WriteBlocking(UART0, data, len);
}

uint32_t hal_uart_overruns(void)   { return s_overruns; }
uint32_t hal_uart_rx_dropped(void) { return s_rx.dropped; }

void UART0_RX_TX_IRQHandler(void)
{
    uint8_t s1 = UART0->S1;           /* reading S1 is step 1 of clearing OR/RDRF */

    if (s1 & UART_S1_OR_MASK)
    {
        s_overruns++;
        /* OR is cleared by reading S1 then D; the drain below reads D.
         * If the FIFO is already empty, do a dummy read. */
        if (UART0->RCFIFO == 0u)
        {
            (void)UART0->D;
        }
    }

    while (UART0->RCFIFO > 0u)        /* drain all bytes waiting in the FIFO */
    {
        (void)ringbuf_put(&s_rx, UART0->D);
    }
    SDK_ISR_EXIT_BARRIER;
}
