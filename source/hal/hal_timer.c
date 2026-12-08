/*
 * hal_timer.c - PIT channels 0 (1 ms tick) and 1 (sampling period).
 *
 * The PIT counts down from LDVAL at the bus clock (60 MHz with the default
 * BOARD_BootClockRUN). When it reaches 0 it sets TFLG.TIF, raises the
 * interrupt if TCTRL.TIE = 1 and reloads LDVAL. Writing 1 to TIF clears it.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#include "hal/hal_timer.h"
#include <stddef.h>
#include "fsl_common.h"
#include "fsl_clock.h"

#define PIT_IRQ_PRIO_TICK   2u
#define PIT_IRQ_PRIO_SAMPLE 3u

static volatile uint32_t s_ms;
static hal_timer_cb_t    s_sample_cb;
static uint32_t          s_ticks_per_ms;

void hal_timer_init(void)
{
    CLOCK_EnableClock(kCLOCK_Pit0);           /* SIM_SCGC6[PIT] */
    PIT->MCR = PIT_MCR_FRZ_MASK;              /* MDIS = 0: module on; FRZ: stop while debugger halts */

    s_ticks_per_ms = CLOCK_GetFreq(kCLOCK_BusClk) / 1000u;

    /* channel 0: 1 ms tick */
    PIT->CHANNEL[0].TCTRL = 0;
    PIT->CHANNEL[0].LDVAL = s_ticks_per_ms - 1u;
    PIT->CHANNEL[0].TFLG  = PIT_TFLG_TIF_MASK;
    PIT->CHANNEL[0].TCTRL = PIT_TCTRL_TIE_MASK | PIT_TCTRL_TEN_MASK;

    NVIC_SetPriority(PIT0_IRQn, PIT_IRQ_PRIO_TICK);
    EnableIRQ(PIT0_IRQn);
    NVIC_SetPriority(PIT1_IRQn, PIT_IRQ_PRIO_SAMPLE);
    EnableIRQ(PIT1_IRQn);
}

uint32_t hal_millis(void)
{
    return s_ms; /* 32-bit aligned read is atomic on Cortex-M4 */
}

void hal_delay_ms(uint32_t ms)
{
    uint32_t t0 = s_ms;
    while ((uint32_t)(s_ms - t0) < ms)
    {
    }
}

void hal_timer_sample_start(uint32_t period_ms, hal_timer_cb_t cb)
{
    if (period_ms == 0u)
    {
        period_ms = 1u;
    }
    s_sample_cb = cb;
    PIT->CHANNEL[1].TCTRL = 0;                                 /* stop          */
    PIT->CHANNEL[1].LDVAL = period_ms * s_ticks_per_ms - 1u;   /* max ~71 s at 60 MHz */
    PIT->CHANNEL[1].TFLG  = PIT_TFLG_TIF_MASK;                 /* clear pending */
    PIT->CHANNEL[1].TCTRL = PIT_TCTRL_TIE_MASK | PIT_TCTRL_TEN_MASK; /* restart from LDVAL */
}

void hal_timer_sample_stop(void)
{
    PIT->CHANNEL[1].TCTRL = 0;
    PIT->CHANNEL[1].TFLG  = PIT_TFLG_TIF_MASK;
}

/* ------------------------------------------------------------ interrupts */
void PIT0_IRQHandler(void)
{
    PIT->CHANNEL[0].TFLG = PIT_TFLG_TIF_MASK;
    s_ms++;
    SDK_ISR_EXIT_BARRIER;
}

void PIT1_IRQHandler(void)
{
    PIT->CHANNEL[1].TFLG = PIT_TFLG_TIF_MASK;
    if (s_sample_cb != NULL)
    {
        s_sample_cb();
    }
    SDK_ISR_EXIT_BARRIER;
}
