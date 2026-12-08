/*
 * pkg_water.c - 2-D water-quality package: 5 virtual nodes on a 32 m x 32 m
 * river reach, 33 x 33 grid (1 m), channels pH / turbidity / temperature.
 *
 * Keep in sync with packages/water.json (used by the PC host).
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#include "packages/package.h"
#include "sensor/sim_driver.h"

static const node_t s_nodes[] = {
    { 0, 0, 4.0f, 16.0f, 0.0f },
    { 1, 1, 16.0f, 4.0f, 0.0f },
    { 2, 2, 16.0f, 16.0f, 0.0f },
    { 3, 3, 16.0f, 28.0f, 0.0f },
    { 4, 4, 28.0f, 16.0f, 0.0f },
};

static const char *const s_ch_name[] = { "pH", "turbidity", "temperature" };
static const char *const s_ch_unit[] = { "pH", "NTU", "degC" };

/* Pollution source: lowers pH, raises turbidity, slightly warms the water. */
static const sim_cfg_t s_sim = {
    .base    = { 7.2f, 5.0f, 12.0f },
    .grad    = { { 0.0f, 0.0f, 0.0f },        /* pH: flat                    */
                 { 0.15f, 0.0f, 0.0f },       /* turbidity rises downstream  */
                 { 0.0f, 0.03f, 0.0f } },     /* temperature: bank to bank   */
    .gain    = { -0.4f, 12.0f, 0.6f },
    .noise   = { 0.02f, 0.5f, 0.05f },
    .vmin    = { 0.0f, 0.0f, -5.0f },
    .vmax    = { 14.0f, 1000.0f, 40.0f },
    .amp_max = 5.0f,
    .conv_ms = 2.0f,
    .hot_default = { 0.0f, 0.0f, 0.0f, 2.0f, 5.0f, 0.2f },
    .n_scenes = 3,
    .scenes  = {
        { .n_hot = 0 },                                               /* 0: clean      */
        { .n_hot = 1, .hot = { { 6.0f, 10.0f, 0.0f, 2.5f, 6.0f, 0.1f } } }, /* 1: one source */
        { .n_hot = 2, .hot = { { 6.0f, 10.0f, 0.0f, 2.0f, 5.0f, 0.1f },     /* 2: two sources */
                               { 26.0f, 24.0f, 0.0f, 2.0f, 5.0f, 0.1f } } },
    },
};

const package_t g_pkg_water = {
    .pkg_id  = PKG_ID_WATER,
    .name    = "water",
    .dim     = 2,
    .nx = 33, .ny = 33, .nz = 1,
    .origin  = { 0.0f, 0.0f, 0.0f },
    .step    = { 1.0f, 1.0f, 1.0f },
    .n_nodes = sizeof(s_nodes) / sizeof(s_nodes[0]),
    .nodes   = s_nodes,
    .n_ch    = 3,
    .ch_name = s_ch_name,
    .ch_unit = s_ch_unit,
    .drv     = &g_sim_driver,
    .sim     = &s_sim,
};
