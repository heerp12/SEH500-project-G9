/*
 * frame.c - frame encoder and byte-by-byte decoder (state machine).
 *
 * Decoder states:
 *   SYNC0 -> SYNC1 -> TYPE -> SEQ -> LEN_L -> LEN_H -> PAYLOAD -> CRC_L -> CRC_H
 * On a CRC or length error the frame is dropped and the decoder goes back to
 * hunting for 0xA5 0x5A, so the link re-synchronises by itself.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#include <string.h>
#include "protocol/frame.h"
#include "protocol/crc16.h"

enum
{
    ST_SYNC0 = 0,
    ST_SYNC1,
    ST_TYPE,
    ST_SEQ,
    ST_LEN_L,
    ST_LEN_H,
    ST_PAYLOAD,
    ST_CRC_L,
    ST_CRC_H,
};

/* ---------------------------------------------------------------- helpers */
void put_u16(uint8_t *p, uint16_t v) { memcpy(p, &v, 2); }
void put_u32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
void put_f32(uint8_t *p, float v)    { memcpy(p, &v, 4); }
uint16_t get_u16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }
uint32_t get_u32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
float    get_f32(const uint8_t *p) { float v;    memcpy(&v, p, 4); return v; }

/* ---------------------------------------------------------------- encoder */
size_t frame_encode(uint8_t *out, uint8_t type, uint8_t seq,
                    const uint8_t *payload, uint16_t len)
{
    if (len > FRAME_MAX_PAYLOAD)
    {
        return 0;
    }
    out[0] = FRAME_SYNC0;
    out[1] = FRAME_SYNC1;
    out[2] = type;
    out[3] = seq;
    put_u16(&out[4], len);
    if (len > 0u)
    {
        memcpy(&out[6], payload, len);
    }
    /* CRC over type, seq, len and payload = out[2 .. 6+len-1] */
    uint16_t crc = crc16_ccitt(&out[2], (size_t)len + 4u);
    put_u16(&out[6 + len], crc);
    return (size_t)len + FRAME_OVERHEAD;
}

/* ---------------------------------------------------------------- decoder */
void frame_parser_init(frame_parser_t *p)
{
    memset(p, 0, sizeof(*p));
    p->state = ST_SYNC0;
}

int frame_parser_feed(frame_parser_t *p, uint8_t b)
{
    switch (p->state)
    {
        case ST_SYNC0:
            if (b == FRAME_SYNC0)
            {
                p->state = ST_SYNC1;
            }
            break;

        case ST_SYNC1:
            if (b == FRAME_SYNC1)
            {
                p->state = ST_TYPE;
                p->crc   = CRC16_INIT;
            }
            else if (b != FRAME_SYNC0) /* "A5 A5 5A" still starts a frame */
            {
                p->state = ST_SYNC0;
            }
            break;

        case ST_TYPE:
            p->f.type = b;
            p->crc    = crc16_update_byte(p->crc, b);
            p->state  = ST_SEQ;
            break;

        case ST_SEQ:
            p->f.seq = b;
            p->crc   = crc16_update_byte(p->crc, b);
            p->state = ST_LEN_L;
            break;

        case ST_LEN_L:
            p->f.len = b;
            p->crc   = crc16_update_byte(p->crc, b);
            p->state = ST_LEN_H;
            break;

        case ST_LEN_H:
            p->f.len |= (uint16_t)((uint16_t)b << 8);
            p->crc    = crc16_update_byte(p->crc, b);
            if (p->f.len > FRAME_MAX_PAYLOAD)
            {
                p->n_len_err++;
                p->state = ST_SYNC0;
                return -1;
            }
            p->idx   = 0;
            p->state = (p->f.len == 0u) ? ST_CRC_L : ST_PAYLOAD;
            break;

        case ST_PAYLOAD:
            p->f.payload[p->idx++] = b;
            p->crc = crc16_update_byte(p->crc, b);
            if (p->idx >= p->f.len)
            {
                p->state = ST_CRC_L;
            }
            break;

        case ST_CRC_L:
            p->crc_rx = b;
            p->state  = ST_CRC_H;
            break;

        case ST_CRC_H:
            p->crc_rx |= (uint16_t)((uint16_t)b << 8);
            p->state   = ST_SYNC0;
            if (p->crc_rx == p->crc)
            {
                p->n_ok++;
                return 1;
            }
            p->n_crc_err++;
            return -1;

        default:
            p->state = ST_SYNC0;
            break;
    }
    return 0;
}
