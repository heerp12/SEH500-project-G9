/*
 * hal_timer.h - PIT (Periodic Interrupt Timer) based time base.
 *
 *   PIT channel 0 : 1 ms system tick  -> hal_millis()
 *   PIT channel 1 : sampling period   -> callback (sets the "sample due" flag)
 *
 * The PIT is programmed at register level (MK64F12.h), so the SDK fsl_pit
 * driver is not required.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#ifndef HAL_TIMER_H_
#define HAL_TIMER_H_

#include <stdint.h>

typedef void (*hal_timer_cb_t)(void);

void     hal_timer_init(void);
uint32_t hal_millis(void);
void     hal_delay_ms(uint32_t ms);

/* Start/restart the sampling timer with the given period (ms > 0). */
void hal_timer_sample_start(uint32_t period_ms, hal_timer_cb_t cb);
void hal_timer_sample_stop(void);

#endif /* HAL_TIMER_H_ */
