/*
 * sampler.h - one sampling round over all nodes of a package.
 *
 * sampler_start() triggers every slot; sampler_poll() is called from the main
 * loop and collects results until every slot is done, failed or timed out.
 * Output per slot: (slot_id, status, value[n_ch]) - the sampler does not
 * care whether the values come from the virtual driver or real hardware.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#ifndef SAMPLER_H_
#define SAMPLER_H_

#include <stdint.h>
#include <stdbool.h>
#include "packages/package.h"

#define SAMPLE_ST_OK      0
#define SAMPLE_ST_FAIL    1
#define SAMPLE_ST_PENDING 2

#define SAMPLER_TIMEOUT_MS 100u

typedef struct
{
    uint8_t  n;                                   /* = package n_nodes       */
    int8_t   status[PKG_MAX_NODES];               /* SAMPLE_ST_*             */
    float    val[PKG_MAX_NODES][PKG_MAX_CH];      /* value per slot/channel  */
    uint32_t t_ms;                                /* time the round started  */
} sample_set_t;

void sampler_init(const package_t *pkg);
bool sampler_busy(void);
void sampler_start(void);
/* Returns true once the round started by sampler_start() is complete. */
bool sampler_poll(void);
const sample_set_t *sampler_result(void);

uint32_t sampler_attempts(void);   /* total node reads attempted */
uint32_t sampler_successes(void);  /* successful node reads      */

#endif /* SAMPLER_H_ */
