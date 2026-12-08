/*
 * hal_button.h - SW2 (PTC6) and SW3 (PTA4) with GPIO interrupts + debounce.
 *
 * Each press sets a bit in an event mask from the PORTx interrupt; the main
 * loop collects the events with hal_button_take_events().
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#ifndef HAL_BUTTON_H_
#define HAL_BUTTON_H_

#include <stdint.h>

#define BTN_SW2 0x1u
#define BTN_SW3 0x2u

#define BTN_DEBOUNCE_MS 50u

void    hal_button_init(void);
/* Returns the presses since the last call and clears them. */
uint8_t hal_button_take_events(void);

#endif /* HAL_BUTTON_H_ */
