/*
 * SEH500-project.c - application entry point.
 *
 * K64F generic 2-D / 3-D scalar-field monitoring node (virtual nodes).
 * Board/clock init is the MCUXpresso-generated code; everything else lives
 * in app/ (state machine), hal/, protocol/, sensor/, packages/, idw/.
 *
 * The SDK debug console is deliberately NOT initialised: UART0 (OpenSDA
 * virtual COM port) carries the binary frame protocol instead.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#include "board.h"
#include "peripherals.h"
#include "pin_mux.h"
#include "clock_config.h"
#include "app/app_state.h"

int main(void)
{
    BOARD_InitBootPins();        /* UART0 pins (PTB16/17)            */
    BOARD_InitBootClocks();      /* 120 MHz core, 60 MHz bus         */
    BOARD_InitBootPeripherals();

    app_init();                  /* LEDs, buttons, PIT, UART, package */

    while (1)
    {
        app_poll();              /* all work happens here; ISRs only set flags */
    }
}
