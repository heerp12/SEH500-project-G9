/*
 * sim_model.h - "true" scalar field of the virtual deployment.
 *
 * Holds the live hot-spot list (scene + injected ones) and evaluates the
 * noise-free field at any point. Because the true field is known, the host
 * can measure interpolation error and hot-spot localisation exactly.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#ifndef SIM_MODEL_H_
#define SIM_MODEL_H_

#include <stdint.h>
#include <stdbool.h>
#include "packages/package.h"

void  sim_model_init(const package_t *pkg);
bool  sim_model_load_scene(uint8_t scene);          /* false if out of range */
uint8_t sim_model_scene(void);
bool  sim_model_add_hotspot(const sim_hotspot_t *h); /* false if list full    */
void  sim_model_add_random_hotspot(void);
void  sim_model_clear_hotspots(void);
uint8_t sim_model_hotspot_count(void);

void  sim_model_set_noise(float scale, float p_dropout);
float sim_model_noise_scale(void);
float sim_model_dropout(void);

/* Noise-free value of channel ch at point p (package units), at time now_ms. */
float sim_model_eval(uint8_t ch, const float p[3], uint32_t now_ms);

#endif /* SIM_MODEL_H_ */
