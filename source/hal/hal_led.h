/*
 * hal_led.h - on-board RGB LED (FRDM-K64F: red PTB22, green PTE26, blue PTB21).
 * The LED is active-low: driving the pin to 0 turns the colour on.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#ifndef HAL_LED_H_
#define HAL_LED_H_

#include <stdint.h>

#define LED_RED   0x1u
#define LED_GREEN 0x2u
#define LED_BLUE  0x4u
#define LED_ALL   (LED_RED | LED_GREEN | LED_BLUE)

void hal_led_init(void);
void hal_led_on(uint8_t mask);
void hal_led_off(uint8_t mask);
void hal_led_toggle(uint8_t mask);
/* Show exactly `mask` (colours not in mask are switched off). */
void hal_led_set(uint8_t mask);

#endif /* HAL_LED_H_ */
