/*
 * package.h - description of one monitoring deployment ("package").
 *
 * The firmware core never hard-codes a sensor or a geometry: everything that
 * differs between the water-quality (2-D) and grain-silo (3-D) applications
 * is in a package_t. The same numbers are in packages/<name>.json for the
 * PC host.
 *
 * Interface per docs section 4.2. Additions (2026-11-25):
 *   - ch_name / ch_unit       : per-channel labels
 *   - sim                     : parameters of the virtual-node field model
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#ifndef PACKAGE_H_
#define PACKAGE_H_

#include <stdint.h>
#include "sensor/sensor_if.h"

#define PKG_MAX_NODES    36u
#define PKG_MAX_CH       3u
#define PKG_MAX_VOXELS   2048u      /* 16 x 16 x 8 */
#define SIM_MAX_HOTSPOTS 8u
#define SIM_MAX_SCENES   4u

#define PKG_ID_WATER 0x0001u
#define PKG_ID_SILO  0x0002u

typedef struct
{
    uint8_t slot_id;   /* physical slot (index into sample arrays) */
    uint8_t node_id;   /* logical node; equals slot_id for now      */
    float   x, y, z;   /* position in package units (m)             */
} node_t;              /* 16 bytes: slot 0, node 1, pad, x 4, y 8, z 12 */

/* One Gaussian hot spot of the virtual field model. */
typedef struct
{
    float x, y, z;       /* centre                                 */
    float amp;           /* peak amplitude at t0 (channel-0 units)  */
    float sigma;         /* spatial spread (m)                      */
    float rate_per_min;  /* amplitude growth per minute             */
} sim_hotspot_t;

typedef struct
{
    uint8_t n_hot;
    sim_hotspot_t hot[SIM_MAX_HOTSPOTS];
} sim_scene_t;

/* Field model per channel:
 *   v(p,t) = base + grad . p + gain * sum_h amp_h(t) * exp(-|p-c_h|^2 / (2 sigma_h^2))
 *            + N(0, noise * noise_scale)
 * amp_h(t) = min(amp + rate * minutes_since_added, amp_max)              */
typedef struct
{
    float base[PKG_MAX_CH];
    float grad[PKG_MAX_CH][3];
    float gain[PKG_MAX_CH];     /* hot spot effect on each channel      */
    float noise[PKG_MAX_CH];    /* nominal noise std-dev per channel    */
    float vmin[PKG_MAX_CH];     /* physical clamp                       */
    float vmax[PKG_MAX_CH];
    float amp_max;              /* growth cap for hot spots             */
    float conv_ms;              /* simulated conversion time per read   */
    sim_hotspot_t hot_default;  /* used by SW3 / random injection       */
    uint8_t n_scenes;
    sim_scene_t scenes[SIM_MAX_SCENES];
} sim_cfg_t;

typedef struct
{
    uint16_t pkg_id;
    const char *name;
    uint8_t  dim;                 /* 2 or 3                    */
    uint16_t nx, ny, nz;          /* nz = 1 for 2-D            */
    float    origin[3], step[3];
    uint8_t  n_nodes;
    const node_t *nodes;
    uint8_t  n_ch;                /* physical quantities        */
    const char *const *ch_name;
    const char *const *ch_unit;
    const sensor_driver_t *drv;
    const sim_cfg_t *sim;
} package_t;

extern const package_t g_pkg_water;
extern const package_t g_pkg_silo;

/* Look up a package by id; NULL if unknown. */
const package_t *package_find(uint16_t pkg_id);

#endif /* PACKAGE_H_ */
