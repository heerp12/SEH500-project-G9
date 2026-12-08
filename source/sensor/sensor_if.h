/*
 * sensor_if.h - sensor driver interface (docs section 4.1), trigger + poll.
 *
 * A real I2C sensor (e.g. HTU21D in no-hold mode) is started with trigger()
 * and read later with poll(), so the sampler can start every node first and
 * collect the results afterwards. The virtual driver behaves the same way.
 *
 * poll() writes one value per channel: out must hold package n_ch floats.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#ifndef SENSOR_IF_H_
#define SENSOR_IF_H_

#include <stdint.h>

#define SENSOR_OK       0
#define SENSOR_BUSY     1
#define SENSOR_FAIL    (-1)

typedef struct
{
    int (*init)(void);
    int (*trigger)(uint8_t slot);            /* start one conversion          */
    int (*poll)(uint8_t slot, float *out);   /* 0 done, 1 busy, <0 failed     */
    const char *unit;                        /* informative only              */
} sensor_driver_t;

#endif /* SENSOR_IF_H_ */
