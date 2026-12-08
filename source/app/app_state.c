/*
 * app_state.c - main-loop state machine (see app_state.h).
 *
 * LED meaning: green toggles once per completed round while running,
 *              blue = transmitting (cmd_send), red = error for 300 ms
 *              (CRC/length error on RX, or a round with no valid node).
 * Buttons:     SW2 = next scene, SW3 = inject a hot spot at a random place.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#include "app/app_state.h"
#include "app/field_tx.h"
#include "protocol/cmd.h"
#include "protocol/frame.h"
#include "hal/hal_uart.h"
#include "hal/hal_led.h"
#include "hal/hal_timer.h"
#include "hal/hal_button.h"
#include "sensor/sampler.h"
#include "sensor/sim_driver.h"
#include "sensor/sim_model.h"
#include "sensor/rng.h"
#include "util/perf.h"

#ifndef APP_DEFAULT_PKG
#define APP_DEFAULT_PKG PKG_ID_SILO    /* override with -DAPP_DEFAULT_PKG=1 */
#endif

#define ERR_LED_MS 300u

static const package_t *s_pkg;
static frame_parser_t   s_parser;
static volatile uint8_t s_sample_due;  /* set by PIT1 ISR */
static bool     s_running;
static uint16_t s_period_ms = APP_DEFAULT_PERIOD_MS;
static uint8_t  s_impl      = IDW_IMPL_ASM;
static uint32_t s_err_until;
static uint32_t s_rounds, s_sample_overruns;

/* ------------------------------------------------------------- helpers */
static void on_sample_tick(void)        /* runs in PIT1 interrupt context */
{
    s_sample_due = 1;
}

static void flag_error(void)
{
    s_err_until = hal_millis() + ERR_LED_MS;
    hal_led_on(LED_RED);
}

static void bind_package(const package_t *pkg)
{
    s_pkg = pkg;
    sim_driver_bind(pkg);
    sim_model_init(pkg);
    sampler_init(pkg);
}

static void send_stats(void)
{
    uint8_t p[36];
    put_u32(&p[0],  s_rounds);
    put_u32(&p[4],  sampler_attempts());
    put_u32(&p[8],  sampler_successes());
    put_u32(&p[12], s_parser.n_crc_err);
    put_u32(&p[16], s_parser.n_len_err);
    put_u32(&p[20], hal_uart_overruns());
    put_u32(&p[24], hal_uart_rx_dropped());
    put_u32(&p[28], s_sample_overruns);
    put_u32(&p[32], hal_millis());
    cmd_send(FT_STATS, p, sizeof(p));
}

/* --------------------------------------------------------------- API */
void app_init(void)
{
    hal_led_init();
    hal_timer_init();
    hal_button_init();
    hal_uart_init(HAL_UART_BAUD);
    perf_init();
    frame_parser_init(&s_parser);
    rng_seed(0);

    const package_t *pkg = package_find(APP_DEFAULT_PKG);
    bind_package(pkg != NULL ? pkg : &g_pkg_silo);

    /* power-on blink: all three colours */
    hal_led_set(LED_ALL);
    hal_delay_ms(150);
    hal_led_set(0);
}

void app_start(void)
{
    s_running    = true;
    s_sample_due = 1;                                  /* first round right away */
    hal_timer_sample_start(s_period_ms, on_sample_tick);
}

void app_stop(void)
{
    s_running = false;
    hal_timer_sample_stop();
    s_sample_due = 0;
    hal_led_off(LED_GREEN);
}

bool app_set_period(uint16_t ms)
{
    if (ms < APP_MIN_PERIOD_MS)
    {
        return false;
    }
    s_period_ms = ms;
    if (s_running)
    {
        hal_timer_sample_start(s_period_ms, on_sample_tick);
    }
    return true;
}

bool app_set_impl(uint8_t impl)
{
    if (impl > IDW_IMPL_ASM)
    {
        return false;
    }
    s_impl = impl;
    return true;
}

bool app_set_package(uint16_t pkg_id)
{
    const package_t *pkg = package_find(pkg_id);
    if (pkg == NULL)
    {
        return false;
    }
    bind_package(pkg);
    return true;
}

bool app_busy(void)                 { return sampler_busy(); }
const package_t *app_package(void)  { return s_pkg; }

/* ------------------------------------------------------- main loop body */
void app_poll(void)
{
    uint8_t b;

    /* 1. received bytes -> frames -> commands */
    while (hal_uart_read_byte(&b))
    {
        int r = frame_parser_feed(&s_parser, b);
        if (r > 0)
        {
            cmd_handle(&s_parser.f);
        }
        else if (r < 0)
        {
            flag_error();
        }
    }

    /* 2. buttons */
    uint8_t ev = hal_button_take_events();
    if (ev & BTN_SW2)
    {
        uint8_t next = (uint8_t)(sim_model_scene() + 1u);
        if (!sim_model_load_scene(next))
        {
            (void)sim_model_load_scene(0);             /* wrap around */
        }
    }
    if (ev & BTN_SW3)
    {
        sim_model_add_random_hotspot();
    }

    /* 3. sampling tick */
    if (s_sample_due && s_running)
    {
        s_sample_due = 0;
        if (sampler_busy())
        {
            s_sample_overruns++;                       /* previous round still running */
        }
        else
        {
            sampler_start();
        }
    }

    /* 4. round finished -> send raw data and fields */
    if (sampler_busy() && sampler_poll())
    {
        const sample_set_t *set = sampler_result();
        s_rounds++;
        hal_led_toggle(LED_GREEN);
        field_tx_send_raw(s_pkg, set);
        for (uint8_t ch = 0; ch < s_pkg->n_ch; ch++)
        {
            if (!field_tx_send_field(s_pkg, set, ch, s_impl))
            {
                flag_error();
            }
        }
        send_stats();
    }

    /* 5. error LED timeout */
    if (s_err_until != 0u && (int32_t)(hal_millis() - s_err_until) >= 0)
    {
        s_err_until = 0;
        hal_led_off(LED_RED);
    }
}
