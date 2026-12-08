/*
 * idw.h - Inverse Distance Weighting (power p = 2) on a regular grid.
 *
 *   value(p) = sum_i( w_i * v_i ) / sum_i( w_i ),   w_i = 1 / |p - n_i|^2
 *   if |p - n_i|^2 < IDW_EPS the voxel takes v_i directly (avoids 1/0).
 *
 * Grid order (docs 4.3): index = (k * ny + j) * nx + i,
 *   x = origin[0] + i * step[0], y = origin[1] + j * step[1], z = ...
 * A 2-D field is the special case nz = 1 with all node z equal to origin[2].
 *
 * Two implementations with the same interface:
 *   idw_ref   - portable C reference
 *   idw3d_asm - hand-written Cortex-M4F assembly (idw3d.S)
 * Both also return min / max / argmax / mean of the generated field, used for
 * hot-spot detection.
 *
 * The struct layouts below are read directly by idw3d.S, so the field
 * offsets are pinned with static asserts.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#ifndef IDW_H_
#define IDW_H_

#include <stdint.h>
#include <stddef.h>

#define IDW_EPS 1.0e-6f

typedef struct
{
    float x, y, z;   /* node position          */
    float v;         /* node value (one channel) */
} idw_node_t;        /* 16 bytes */

typedef struct
{
    uint16_t nx, ny, nz;  /* offsets 0, 2, 4 */
    uint16_t _pad;        /* offset 6        */
    float origin[3];      /* offsets 8, 12, 16  */
    float step[3];        /* offsets 20, 24, 28 */
} idw_grid_t;             /* 32 bytes */

typedef struct
{
    float    min;         /* offset 0 */
    float    max;         /* offset 4 */
    uint32_t argmax;      /* offset 8: voxel index of max */
    float    mean;        /* offset 12 */
} idw_stats_t;

_Static_assert(sizeof(idw_node_t) == 16, "idw_node_t layout used by idw3d.S");
_Static_assert(offsetof(idw_grid_t, origin) == 8, "idw_grid_t layout used by idw3d.S");
_Static_assert(offsetof(idw_grid_t, step) == 20, "idw_grid_t layout used by idw3d.S");
_Static_assert(offsetof(idw_stats_t, argmax) == 8, "idw_stats_t layout used by idw3d.S");
_Static_assert(offsetof(idw_stats_t, mean) == 12, "idw_stats_t layout used by idw3d.S");

/* Input of idw_gather: picks the nodes whose status is 0 (OK) and packs
 * (x, y, z, value of one channel) into an idw_node_t array.
 *   nodes : array of package node_t (16-byte stride, x/y/z at +4/+8/+12)
 *   status: one int8_t per node, 0 = valid
 *   values: address of the first node's value for the wanted channel
 *   value_stride: bytes from one node's value to the next one's          */
typedef struct
{
    const void   *nodes;        /* offset 0  */
    const int8_t *status;       /* offset 4  */
    const float  *values;       /* offset 8  */
    uint32_t      value_stride; /* offset 12 */
    uint32_t      n;            /* offset 16 */
} idw_gather_t;

#if UINTPTR_MAX == 0xFFFFFFFFu   /* 32-bit target only (pointers are 4 bytes) */
_Static_assert(offsetof(idw_gather_t, n) == 16, "idw_gather_t layout used by idw3d.S");
#endif

/* Both return the number of valid nodes written to dst. */
uint32_t idw_gather_ref(const idw_gather_t *a, idw_node_t *dst);
uint32_t idw_gather_asm(const idw_gather_t *a, idw_node_t *dst);

/* n must be >= 1. out must hold nx*ny*nz floats. st may not be NULL. */
void idw_ref(const idw_node_t *nodes, uint32_t n, const idw_grid_t *g,
             float *out, idw_stats_t *st);

void idw3d_asm(const idw_node_t *nodes, uint32_t n, const idw_grid_t *g,
               float *out, idw_stats_t *st);

#endif /* IDW_H_ */
