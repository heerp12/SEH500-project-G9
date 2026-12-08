/*
 * rng.h - xorshift32 pseudo-random generator with settable seed.
 * A fixed seed makes every simulated experiment reproducible.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#ifndef RNG_H_
#define RNG_H_

#include <stdint.h>

void     rng_seed(uint32_t seed);   /* seed 0 is replaced by a fixed constant */
uint32_t rng_u32(void);
float    rng_uniform(void);         /* [0, 1)                 */
float    rng_gauss(void);           /* standard normal N(0,1) */

#endif /* RNG_H_ */
