/*
 * sim_model.c - field model: baseline + linear gradient + growing Gaussian
 * hot spots (parameters from the package's sim_cfg_t).
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#include <math.h>
#include <string.h>
#include "sensor/sim_model.h"
#include "sensor/rng.h"
#include "hal/hal_timer.h"

typedef struct
{
    sim_hotspot_t h;
    uint32_t t0_ms;            /* when it was added (for growth) */
} live_hot_t;

static const package_t *s_pkg;
static live_hot_t s_hot[SIM_MAX_HOTSPOTS];
static uint8_t    s_n_hot;
static uint8_t    s_scene;
static float      s_noise_scale = 1.0f;
static float      s_dropout     = 0.0f;

void sim_model_init(const package_t *pkg)
{
    s_pkg = pkg;
    (void)sim_model_load_scene(0);
}

bool sim_model_load_scene(uint8_t scene)
{
    const sim_cfg_t *c = s_pkg->sim;
    if (scene >= c->n_scenes)
    {
        return false;
    }
    s_scene = scene;
    s_n_hot = 0;
    for (uint8_t i = 0; i < c->scenes[scene].n_hot; i++)
    {
        (void)sim_model_add_hotspot(&c->scenes[scene].hot[i]);
    }
    return true;
}

uint8_t sim_model_scene(void) { return s_scene; }

bool sim_model_add_hotspot(const sim_hotspot_t *h)
{
    if (s_n_hot >= SIM_MAX_HOTSPOTS || h->sigma <= 0.0f)
    {
        return false;
    }
    s_hot[s_n_hot].h     = *h;
    s_hot[s_n_hot].t0_ms = hal_millis();
    s_n_hot++;
    return true;
}

void sim_model_add_random_hotspot(void)
{
    sim_hotspot_t h = s_pkg->sim->hot_default;
    /* uniform position inside the grid volume */
    h.x = s_pkg->origin[0] + rng_uniform() * s_pkg->step[0] * (float)(s_pkg->nx - 1u);
    h.y = s_pkg->origin[1] + rng_uniform() * s_pkg->step[1] * (float)(s_pkg->ny - 1u);
    h.z = s_pkg->origin[2] + rng_uniform() * s_pkg->step[2] * (float)(s_pkg->nz - 1u);
    if (!sim_model_add_hotspot(&h))
    {
        /* list full: replace the oldest one */
        memmove(&s_hot[0], &s_hot[1], sizeof(live_hot_t) * (SIM_MAX_HOTSPOTS - 1u));
        s_n_hot--;
        (void)sim_model_add_hotspot(&h);
    }
}

void    sim_model_clear_hotspots(void) { s_n_hot = 0; }
uint8_t sim_model_hotspot_count(void)  { return s_n_hot; }

void sim_model_set_noise(float scale, float p_dropout)
{
    s_noise_scale = (scale < 0.0f) ? 0.0f : scale;
    s_dropout     = (p_dropout < 0.0f) ? 0.0f : (p_dropout > 1.0f ? 1.0f : p_dropout);
}
float sim_model_noise_scale(void) { return s_noise_scale; }
float sim_model_dropout(void)     { return s_dropout; }

float sim_model_eval(uint8_t ch, const float p[3], uint32_t now_ms)
{
    const sim_cfg_t *c = s_pkg->sim;
    float v = c->base[ch] + c->grad[ch][0] * p[0] + c->grad[ch][1] * p[1] + c->grad[ch][2] * p[2];

    if (c->gain[ch] != 0.0f)
    {
        float acc = 0.0f;
        for (uint8_t i = 0; i < s_n_hot; i++)
        {
            const sim_hotspot_t *h = &s_hot[i].h;
            float minutes = (float)(now_ms - s_hot[i].t0_ms) * (1.0f / 60000.0f);
            float amp = h->amp + h->rate_per_min * minutes;
            if (amp > c->amp_max) amp = c->amp_max;
            float dx = p[0] - h->x, dy = p[1] - h->y, dz = p[2] - h->z;
            float d2 = dx * dx + dy * dy + dz * dz;
            acc += amp * expf(-d2 / (2.0f * h->sigma * h->sigma));
        }
        v += c->gain[ch] * acc;
    }
    return v;
}
