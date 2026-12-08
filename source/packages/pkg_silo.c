/*
 * pkg_silo.c - 3-D grain-silo package: 36 virtual temperature nodes
 * (4 layers x 3 x 3 cables) in a 6 m x 6 m x 2.8 m bin, 16 x 16 x 8 voxels (0.4 m).
 *
 * Keep in sync with packages/silo.json (used by the PC host).
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#include "packages/package.h"
#include "sensor/sim_driver.h"

/* slot = layer * 9 + row * 3 + col */
static const node_t s_nodes[] = {
    {  0,  0, 1.0f, 1.0f, 0.2f },
    {  1,  1, 3.0f, 1.0f, 0.2f },
    {  2,  2, 5.0f, 1.0f, 0.2f },
    {  3,  3, 1.0f, 3.0f, 0.2f },
    {  4,  4, 3.0f, 3.0f, 0.2f },
    {  5,  5, 5.0f, 3.0f, 0.2f },
    {  6,  6, 1.0f, 5.0f, 0.2f },
    {  7,  7, 3.0f, 5.0f, 0.2f },
    {  8,  8, 5.0f, 5.0f, 0.2f },
    {  9,  9, 1.0f, 1.0f, 1.0f },
    { 10, 10, 3.0f, 1.0f, 1.0f },
    { 11, 11, 5.0f, 1.0f, 1.0f },
    { 12, 12, 1.0f, 3.0f, 1.0f },
    { 13, 13, 3.0f, 3.0f, 1.0f },
    { 14, 14, 5.0f, 3.0f, 1.0f },
    { 15, 15, 1.0f, 5.0f, 1.0f },
    { 16, 16, 3.0f, 5.0f, 1.0f },
    { 17, 17, 5.0f, 5.0f, 1.0f },
    { 18, 18, 1.0f, 1.0f, 1.8f },
    { 19, 19, 3.0f, 1.0f, 1.8f },
    { 20, 20, 5.0f, 1.0f, 1.8f },
    { 21, 21, 1.0f, 3.0f, 1.8f },
    { 22, 22, 3.0f, 3.0f, 1.8f },
    { 23, 23, 5.0f, 3.0f, 1.8f },
    { 24, 24, 1.0f, 5.0f, 1.8f },
    { 25, 25, 3.0f, 5.0f, 1.8f },
    { 26, 26, 5.0f, 5.0f, 1.8f },
    { 27, 27, 1.0f, 1.0f, 2.6f },
    { 28, 28, 3.0f, 1.0f, 2.6f },
    { 29, 29, 5.0f, 1.0f, 2.6f },
    { 30, 30, 1.0f, 3.0f, 2.6f },
    { 31, 31, 3.0f, 3.0f, 2.6f },
    { 32, 32, 5.0f, 3.0f, 2.6f },
    { 33, 33, 1.0f, 5.0f, 2.6f },
    { 34, 34, 3.0f, 5.0f, 2.6f },
    { 35, 35, 5.0f, 5.0f, 2.6f },
};

static const char *const s_ch_name[] = { "temperature" };
static const char *const s_ch_unit[] = { "degC" };

/* Spoilage / insect activity shows up as a slowly growing warm spot. */
static const sim_cfg_t s_sim = {
    .base    = { 15.0f },
    .grad    = { { 0.0f, 0.0f, -0.8f } },     /* cooler towards the top     */
    .gain    = { 1.0f },
    .noise   = { 0.1f },
    .vmin    = { -20.0f },
    .vmax    = { 80.0f },
    .amp_max = 25.0f,
    .conv_ms = 2.0f,
    .hot_default = { 0.0f, 0.0f, 0.0f, 4.0f, 0.7f, 0.5f },
    .n_scenes = 3,
    .scenes  = {
        { .n_hot = 0 },                                                   /* 0: healthy */
        { .n_hot = 1, .hot = { { 2.0f, 4.2f, 1.0f, 6.0f, 0.8f, 0.5f } } }, /* 1: one hot spot */
        { .n_hot = 2, .hot = { { 2.0f, 4.2f, 1.0f, 6.0f, 0.8f, 0.5f },     /* 2: two hot spots */
                               { 4.6f, 1.4f, 2.2f, 4.0f, 0.6f, 1.0f } } },
    },
};

const package_t g_pkg_silo = {
    .pkg_id  = PKG_ID_SILO,
    .name    = "silo",
    .dim     = 3,
    .nx = 16, .ny = 16, .nz = 8,
    .origin  = { 0.0f, 0.0f, 0.0f },
    .step    = { 0.4f, 0.4f, 0.4f },
    .n_nodes = sizeof(s_nodes) / sizeof(s_nodes[0]),
    .nodes   = s_nodes,
    .n_ch    = 1,
    .ch_name = s_ch_name,
    .ch_unit = s_ch_unit,
    .drv     = &g_sim_driver,
    .sim     = &s_sim,
};
