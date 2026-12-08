/*
 * field_tx.c - RAW_SAMPLE / FIELD_HDR / FIELD_CHUNK generation.
 *
 * FIELD_HDR payload (little-endian, 59 bytes):
 *   u16 field_id, u8 ch, u8 dim, u16 nx, ny, nz, f32 origin[3], f32 step[3],
 *   u8 dtype (0 = f32), u16 n_chunks, u32 gen_cycles,
 *   -- appended 2026-11-25 --
 *   u8 impl (0 = C, 1 = asm), u8 n_valid, f32 min, f32 max, u32 argmax, f32 mean
 * gen_cycles covers gather + IDW, measured with the DWT cycle counter.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#include <string.h>
#include "app/field_tx.h"
#include "app/app_state.h"
#include "protocol/cmd.h"
#include "idw/idw.h"
#include "util/perf.h"

static float      s_field[PKG_MAX_VOXELS];      /* 8 KB, one channel at a time */
static idw_node_t s_in[PKG_MAX_NODES];
static uint16_t   s_field_id;
static uint8_t    s_buf[FRAME_MAX_PAYLOAD];

void field_tx_send_raw(const package_t *pkg, const sample_set_t *set)
{
    for (uint8_t ch = 0; ch < pkg->n_ch; ch++)
    {
        uint16_t len = 2;
        s_buf[0] = ch;
        s_buf[1] = set->n;
        for (uint8_t s = 0; s < set->n; s++)          /* 2 + 36 * 6 = 218 bytes max */
        {
            s_buf[len++] = s;
            s_buf[len++] = (set->status[s] == SAMPLE_ST_OK) ? 0u : 1u;
            put_f32(&s_buf[len], set->val[s][ch]);
            len += 4;
        }
        cmd_send(FT_RAW_SAMPLE, s_buf, len);
    }
}

bool field_tx_send_field(const package_t *pkg, const sample_set_t *set,
                         uint8_t ch, uint8_t impl)
{
    const idw_gather_t ga = {
        .nodes        = pkg->nodes,
        .status       = set->status,
        .values       = &set->val[0][ch],
        .value_stride = sizeof(set->val[0]),
        .n            = set->n,
    };
    const idw_grid_t g = {
        .nx = pkg->nx, .ny = pkg->ny, .nz = pkg->nz, ._pad = 0,
        .origin = { pkg->origin[0], pkg->origin[1], pkg->origin[2] },
        .step   = { pkg->step[0], pkg->step[1], pkg->step[2] },
    };
    idw_stats_t st;
    uint32_t n_valid;

    /* ---- interpolate (timed) ---- */
    uint32_t t0 = perf_now();
    if (impl == IDW_IMPL_ASM)
    {
        n_valid = idw_gather_asm(&ga, s_in);
        if (n_valid > 0u) idw3d_asm(s_in, n_valid, &g, s_field, &st);
    }
    else
    {
        n_valid = idw_gather_ref(&ga, s_in);
        if (n_valid > 0u) idw_ref(s_in, n_valid, &g, s_field, &st);
    }
    uint32_t cycles = perf_since(t0);

    if (n_valid == 0u)
    {
        uint8_t code = ERR_NO_VALID_NODE;
        cmd_send(FT_ERR, &code, 1);
        return false;
    }

    uint32_t n_vox    = (uint32_t)pkg->nx * pkg->ny * pkg->nz;
    uint16_t n_chunks = (uint16_t)((n_vox + FIELD_CHUNK_FLOATS - 1u) / FIELD_CHUNK_FLOATS);
    uint16_t id       = s_field_id++;

    /* ---- header ---- */
    uint8_t *p = s_buf;
    put_u16(p, id);           p += 2;
    *p++ = ch;
    *p++ = pkg->dim;
    put_u16(p, pkg->nx);      p += 2;
    put_u16(p, pkg->ny);      p += 2;
    put_u16(p, pkg->nz);      p += 2;
    for (int i = 0; i < 3; i++) { put_f32(p, pkg->origin[i]); p += 4; }
    for (int i = 0; i < 3; i++) { put_f32(p, pkg->step[i]);   p += 4; }
    *p++ = 0;                 /* dtype f32 */
    put_u16(p, n_chunks);     p += 2;
    put_u32(p, cycles);       p += 4;
    *p++ = impl;
    *p++ = (uint8_t)n_valid;
    put_f32(p, st.min);       p += 4;
    put_f32(p, st.max);       p += 4;
    put_u32(p, st.argmax);    p += 4;
    put_f32(p, st.mean);      p += 4;
    cmd_send(FT_FIELD_HDR, s_buf, (uint16_t)(p - s_buf));

    /* ---- data chunks ---- */
    for (uint16_t c = 0; c < n_chunks; c++)
    {
        uint32_t first = (uint32_t)c * FIELD_CHUNK_FLOATS;
        uint32_t cnt   = n_vox - first;
        if (cnt > FIELD_CHUNK_FLOATS) cnt = FIELD_CHUNK_FLOATS;
        put_u16(&s_buf[0], id);
        put_u16(&s_buf[2], c);
        memcpy(&s_buf[4], &s_field[first], cnt * 4u);
        cmd_send(FT_FIELD_CHUNK, s_buf, (uint16_t)(4u + cnt * 4u));
    }
    return true;
}
