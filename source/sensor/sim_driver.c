/*
 * sim_driver.c - virtual node driver (see sim_driver.h).
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#include "sensor/sim_driver.h"
#include "sensor/sim_model.h"
#include "sensor/rng.h"
#include <stddef.h>
#include "hal/hal_timer.h"

static const package_t *s_pkg;
static uint32_t s_t_trig[PKG_MAX_NODES];
static uint8_t  s_pending[PKG_MAX_NODES];

void sim_driver_bind(const package_t *pkg)
{
    s_pkg = pkg;
}

static int sim_init(void)
{
    for (uint32_t i = 0; i < PKG_MAX_NODES; i++)
    {
        s_pending[i] = 0;
    }
    return SENSOR_OK;
}

static int sim_trigger(uint8_t slot)
{
    if (s_pkg == NULL || slot >= s_pkg->n_nodes)
    {
        return SENSOR_FAIL;
    }
    s_t_trig[slot]  = hal_millis();
    s_pending[slot] = 1;
    return SENSOR_OK;
}

static int sim_poll(uint8_t slot, float *out)
{
    if (s_pkg == NULL || slot >= s_pkg->n_nodes || !s_pending[slot])
    {
        return SENSOR_FAIL;
    }
    uint32_t now = hal_millis();
    if ((float)(now - s_t_trig[slot]) < s_pkg->sim->conv_ms)
    {
        return SENSOR_BUSY;                   /* conversion still "running" */
    }
    s_pending[slot] = 0;

    if (rng_uniform() < sim_model_dropout())
    {
        return SENSOR_FAIL;                   /* simulated bus / sensor error */
    }

    const node_t *n = &s_pkg->nodes[slot];
    const float p[3] = { n->x, n->y, n->z };
    const sim_cfg_t *c = s_pkg->sim;
    for (uint8_t ch = 0; ch < s_pkg->n_ch; ch++)
    {
        float v = sim_model_eval(ch, p, now);
        v += c->noise[ch] * sim_model_noise_scale() * rng_gauss();
        if (v < c->vmin[ch]) v = c->vmin[ch];
        if (v > c->vmax[ch]) v = c->vmax[ch];
        out[ch] = v;
    }
    return SENSOR_OK;
}

const sensor_driver_t g_sim_driver = {
    .init    = sim_init,
    .trigger = sim_trigger,
    .poll    = sim_poll,
    .unit    = "virtual",
};
