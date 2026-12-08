/*
 * rng.c - xorshift32 (Marsaglia 2003) + Box-Muller Gaussian.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#include <math.h>
#include "sensor/rng.h"

#define RNG_DEFAULT_SEED 0x12345678u

static uint32_t s_state = RNG_DEFAULT_SEED;
static int      s_have_spare;
static float    s_spare;

void rng_seed(uint32_t seed)
{
    s_state      = (seed != 0u) ? seed : RNG_DEFAULT_SEED; /* 0 is a fixed point */
    s_have_spare = 0;
}

uint32_t rng_u32(void)
{
    uint32_t x = s_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    s_state = x;
    return x;
}

float rng_uniform(void)
{
    /* top 24 bits -> exactly representable float in [0, 1) */
    return (float)(rng_u32() >> 8) * (1.0f / 16777216.0f);
}

float rng_gauss(void)
{
    /* Box-Muller produces two independent normals; keep the second. */
    if (s_have_spare)
    {
        s_have_spare = 0;
        return s_spare;
    }
    float u1 = rng_uniform();
    float u2 = rng_uniform();
    if (u1 < 1.0e-7f)
    {
        u1 = 1.0e-7f;          /* avoid log(0) */
    }
    float r     = sqrtf(-2.0f * logf(u1));
    float theta = 6.2831853f * u2;
    s_spare      = r * sinf(theta);
    s_have_spare = 1;
    return r * cosf(theta);
}
