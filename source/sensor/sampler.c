/*
 * sampler.c - trigger-all-then-poll sampling round.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#include "sensor/sampler.h"
#include "hal/hal_timer.h"

static const package_t *s_pkg;
static sample_set_t s_set;
static bool     s_busy;
static uint32_t s_attempts, s_successes;

void sampler_init(const package_t *pkg)
{
    s_pkg  = pkg;
    s_busy = false;
    (void)pkg->drv->init();
}

bool sampler_busy(void) { return s_busy; }

void sampler_start(void)
{
    s_set.n    = s_pkg->n_nodes;
    s_set.t_ms = hal_millis();
    for (uint8_t s = 0; s < s_set.n; s++)
    {
        uint8_t slot = s_pkg->nodes[s].slot_id;
        s_attempts++;
        s_set.status[slot] = (s_pkg->drv->trigger(slot) == SENSOR_OK)
                                 ? SAMPLE_ST_PENDING : SAMPLE_ST_FAIL;
    }
    s_busy = true;
}

bool sampler_poll(void)
{
    if (!s_busy)
    {
        return false;
    }
    bool timeout = (hal_millis() - s_set.t_ms) > SAMPLER_TIMEOUT_MS;
    bool all_done = true;

    for (uint8_t slot = 0; slot < s_set.n; slot++)
    {
        if (s_set.status[slot] != SAMPLE_ST_PENDING)
        {
            continue;
        }
        int r = s_pkg->drv->poll(slot, s_set.val[slot]);
        if (r == SENSOR_OK)
        {
            s_set.status[slot] = SAMPLE_ST_OK;
            s_successes++;
        }
        else if (r < 0 || timeout)
        {
            s_set.status[slot] = SAMPLE_ST_FAIL;
        }
        else
        {
            all_done = false;              /* still busy */
        }
    }
    if (all_done)
    {
        s_busy = false;
    }
    return all_done;
}

const sample_set_t *sampler_result(void) { return &s_set; }
uint32_t sampler_attempts(void)  { return s_attempts; }
uint32_t sampler_successes(void) { return s_successes; }
