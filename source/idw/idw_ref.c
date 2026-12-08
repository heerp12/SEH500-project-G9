/*
 * idw_ref.c - C reference implementation of IDW (p = 2).
 *
 * Written to mirror idw3d.S step for step (coordinates are accumulated by
 * adding the step, not multiplied), so both versions should agree to within
 * float rounding. This file is also compiled on the PC for testing.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#include <float.h>
#include "idw/idw.h"

void idw_ref(const idw_node_t *nodes, uint32_t n, const idw_grid_t *g,
             float *out, idw_stats_t *st)
{
    float    vmin = FLT_MAX, vmax = -FLT_MAX;
    uint32_t argmax = 0, idx = 0;
    float    sum = 0.0f;

    if (n == 0u)
    {
        return;
    }

    float z = g->origin[2];
    for (uint32_t k = 0; k < g->nz; k++)
    {
        float y = g->origin[1];
        for (uint32_t j = 0; j < g->ny; j++)
        {
            float x = g->origin[0];
            for (uint32_t i = 0; i < g->nx; i++)
            {
                float num = 0.0f, den = 0.0f, val;
                uint32_t m;

                for (m = 0; m < n; m++)
                {
                    float dx = nodes[m].x - x;
                    float dy = nodes[m].y - y;
                    float dz = nodes[m].z - z;
                    float d2 = dx * dx + dy * dy + dz * dz;
                    if (d2 < IDW_EPS)
                    {
                        break;              /* voxel sits on a node */
                    }
                    float w = 1.0f / d2;
                    num += w * nodes[m].v;
                    den += w;
                }
                val = (m < n) ? nodes[m].v : (num / den);

                out[idx] = val;
                sum += val;
                if (val > vmax) { vmax = val; argmax = idx; }
                if (val < vmin) { vmin = val; }
                idx++;
                x += g->step[0];
            }
            y += g->step[1];
        }
        z += g->step[2];
    }
    st->min    = vmin;
    st->max    = vmax;
    st->argmax = argmax;
    st->mean   = sum / (float)idx;
}

uint32_t idw_gather_ref(const idw_gather_t *a, idw_node_t *dst)
{
    const uint8_t *node = (const uint8_t *)a->nodes;
    const uint8_t *val  = (const uint8_t *)a->values;
    uint32_t count = 0;

    for (uint32_t i = 0; i < a->n; i++)
    {
        if (a->status[i] == 0)
        {
            const float *xyz = (const float *)(node + 4);   /* skip slot_id, node_id, pad */
            dst[count].x = xyz[0];
            dst[count].y = xyz[1];
            dst[count].z = xyz[2];
            dst[count].v = *(const float *)val;
            count++;
        }
        node += 16;
        val  += a->value_stride;
    }
    return count;
}
