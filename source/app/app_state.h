/*
 * app_state.h - main-loop state machine.
 *
 * Interrupts only set flags (PIT1 -> sample due, PORTx -> button events,
 * UART0 -> bytes in the ring buffer); all real work runs in app_poll().
 *
 * States:  IDLE --START--> RUNNING
 *          RUNNING: on each sample tick -> SAMPLING -> SENDING -> RUNNING
 *          STOP from any state -> IDLE (a round in progress is finished first)
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#ifndef APP_STATE_H_
#define APP_STATE_H_

#include <stdint.h>
#include <stdbool.h>
#include "packages/package.h"

#define APP_DEFAULT_PERIOD_MS 2000u
#define APP_MIN_PERIOD_MS     100u

#define IDW_IMPL_C   0u
#define IDW_IMPL_ASM 1u

void app_init(void);
void app_poll(void);

void app_start(void);
void app_stop(void);
bool app_set_period(uint16_t ms);
bool app_set_impl(uint8_t impl);
bool app_set_package(uint16_t pkg_id);
bool app_busy(void);                 /* a sampling round is in progress */
const package_t *app_package(void);

#endif /* APP_STATE_H_ */
