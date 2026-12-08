/*
 * cmd.c - host command handling (docs section 4.5).
 *
 * Every command except PING / GET_INFO is answered with
 * ACK { u8 command type, u8 status }. Unknown types get ERR { 0x01 }.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#include "protocol/cmd.h"
#include "app/app_state.h"
#include "hal/hal_uart.h"
#include "hal/hal_led.h"
#include "sensor/sim_model.h"
#include "sensor/rng.h"

static uint8_t s_tx_seq;
static uint8_t s_tx_buf[FRAME_MAX_SIZE];

void cmd_send(uint8_t type, const uint8_t *payload, uint16_t len)
{
    size_t n = frame_encode(s_tx_buf, type, s_tx_seq++, payload, len);
    if (n == 0u)
    {
        return;
    }
    hal_led_on(LED_BLUE);
    hal_uart_write(s_tx_buf, n);
    hal_led_off(LED_BLUE);
}

static void send_ack(uint8_t type, uint8_t status)
{
    uint8_t p[2] = { type, status };
    cmd_send(FT_ACK, p, 2);
}

static void send_info(void)
{
    const package_t *k = app_package();
    uint8_t p[11];
    put_u16(&p[0], k->pkg_id);
    p[2] = k->dim;
    put_u16(&p[3], k->nx);
    put_u16(&p[5], k->ny);
    put_u16(&p[7], k->nz);
    p[9]  = k->n_nodes;
    p[10] = k->n_ch;
    cmd_send(FT_INFO, p, sizeof(p));
}

/* Returns ACK status, or 0xFF if the reply was already sent. */
static uint8_t dispatch(const frame_t *f)
{
    const uint8_t *p = f->payload;

    switch (f->type)
    {
        case FT_PING:
            if (f->len != 4u) return ACK_BAD_LEN;
            cmd_send(FT_PONG, p, 4);              /* echo the token */
            return 0xFF;

        case FT_GET_INFO:
            send_info();
            return 0xFF;

        case FT_START:
            app_start();
            return ACK_OK;

        case FT_STOP:
            app_stop();
            return ACK_OK;

        case FT_SET_PERIOD:
            if (f->len != 2u) return ACK_BAD_LEN;
            return app_set_period(get_u16(p)) ? ACK_OK : ACK_BAD_ARG;

        case FT_ADD_HOTSPOT:
        {
            if (f->len != 20u) return ACK_BAD_LEN;
            sim_hotspot_t h = app_package()->sim->hot_default;  /* keeps growth rate */
            h.x     = get_f32(&p[0]);
            h.y     = get_f32(&p[4]);
            h.z     = get_f32(&p[8]);
            h.amp   = get_f32(&p[12]);
            h.sigma = get_f32(&p[16]);
            return sim_model_add_hotspot(&h) ? ACK_OK : ACK_BAD_ARG;
        }

        case FT_CLEAR_HOTSPOTS:
            sim_model_clear_hotspots();
            return ACK_OK;

        case FT_SET_SEED:
            if (f->len != 4u) return ACK_BAD_LEN;
            rng_seed(get_u32(p));
            return ACK_OK;

        case FT_SET_NOISE:
            if (f->len != 8u) return ACK_BAD_LEN;
            sim_model_set_noise(get_f32(&p[0]), get_f32(&p[4]));
            return ACK_OK;

        case FT_SET_IDW_IMPL:
            if (f->len != 1u) return ACK_BAD_LEN;
            return app_set_impl(p[0]) ? ACK_OK : ACK_BAD_ARG;

        case FT_SET_PACKAGE:
            if (f->len != 2u) return ACK_BAD_LEN;
            if (app_busy()) return ACK_BUSY;
            return app_set_package(get_u16(p)) ? ACK_OK : ACK_BAD_ARG;

        case FT_SET_SCENE:
            if (f->len != 1u) return ACK_BAD_LEN;
            return sim_model_load_scene(p[0]) ? ACK_OK : ACK_BAD_ARG;

        default:
        {
            uint8_t code = ERR_UNKNOWN_TYPE;
            cmd_send(FT_ERR, &code, 1);
            return 0xFF;
        }
    }
}

void cmd_handle(const frame_t *f)
{
    uint8_t st = dispatch(f);
    if (st != 0xFFu)
    {
        send_ack(f->type, st);
    }
}
