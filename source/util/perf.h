/*
 * perf.h - cycle counting with the Cortex-M4 DWT cycle counter (CYCCNT).
 * At 120 MHz one count = 8.33 ns; the counter wraps after ~35 s.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#ifndef PERF_H_
#define PERF_H_

#include <stdint.h>
#include "fsl_device_registers.h"

static inline void perf_init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk; /* enable DWT/ITM block */
    DWT->CYCCNT = 0;
    DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;           /* start counting       */
}

static inline uint32_t perf_now(void)
{
    return DWT->CYCCNT;
}

/* Cycles elapsed since `start` (correct across one wrap-around). */
static inline uint32_t perf_since(uint32_t start)
{
    return DWT->CYCCNT - start;
}

#endif /* PERF_H_ */
