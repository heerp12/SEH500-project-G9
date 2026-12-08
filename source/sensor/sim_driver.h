/*
 * sim_driver.h - virtual sensor driver implementing sensor_driver_t.
 *
 * trigger() timestamps the start of a conversion; poll() reports BUSY until
 * the package's simulated conversion time has passed, then returns the true
 * field value at the node position + Gaussian noise, or fails with the
 * configured drop-out probability. A real driver (HTU21D, ADC, ...) can
 * replace it without touching the sampler, IDW or protocol code.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#ifndef SIM_DRIVER_H_
#define SIM_DRIVER_H_

#include "sensor/sensor_if.h"
#include "packages/package.h"

extern const sensor_driver_t g_sim_driver;

/* Select which package (node positions, channels) the driver simulates. */
void sim_driver_bind(const package_t *pkg);

#endif /* SIM_DRIVER_H_ */
