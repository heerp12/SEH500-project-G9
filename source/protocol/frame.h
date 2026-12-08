/*
 * frame.h - serial frame format (docs section 4.4 / 4.5).
 *
 *   | 0xA5 | 0x5A | type u8 | seq u8 | len u16 | payload[len] | crc16 u16 |
 *
 * All multi-byte fields are little-endian. CRC-16/CCITT-FALSE covers
 * `type` .. end of payload. len <= FRAME_MAX_PAYLOAD.
 *
 * This module is hardware independent (it is also compiled on the PC for
 * unit tests): it only encodes into a buffer and decodes byte by byte.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#ifndef FRAME_H_
#define FRAME_H_

#include <stdint.h>
#include <stddef.h>

#define FRAME_SYNC0        0xA5u
#define FRAME_SYNC1        0x5Au
#define FRAME_MAX_PAYLOAD  256u
#define FRAME_OVERHEAD     8u      /* 2 sync + type + seq + 2 len + 2 crc */
#define FRAME_MAX_SIZE     (FRAME_MAX_PAYLOAD + FRAME_OVERHEAD)

/* ---- host -> K64F ---- */
enum
{
    FT_PING           = 0x01, /* u32 token                          */
    FT_GET_INFO       = 0x02, /* -                                  */
    FT_START          = 0x03, /* -                                  */
    FT_STOP           = 0x04, /* -                                  */
    FT_SET_PERIOD     = 0x05, /* u16 ms                             */
    FT_ADD_HOTSPOT    = 0x06, /* f32 x, y, z, amp, sigma            */
    FT_CLEAR_HOTSPOTS = 0x07, /* -                                  */
    FT_SET_SEED       = 0x08, /* u32                                */
    FT_SET_NOISE      = 0x09, /* f32 sigma_scale, f32 p_dropout     */
    FT_SET_IDW_IMPL   = 0x0A, /* u8 0 = C reference, 1 = assembly   */
    FT_SET_PACKAGE    = 0x0B, /* u16 pkg_id                         */
    FT_SET_SCENE      = 0x0C, /* u8 scene index                     */
};

/* ---- K64F -> host ---- */
enum
{
    FT_PONG        = 0x81,
    FT_INFO        = 0x82,
    FT_ACK         = 0x90,
    FT_RAW_SAMPLE  = 0x91,
    FT_FIELD_HDR   = 0x92,
    FT_FIELD_CHUNK = 0x93,
    FT_STATS       = 0x94, /* link / sampling counters, see cmd.c */
    FT_ERR         = 0x9F,
};

/* ACK status codes */
enum
{
    ACK_OK        = 0,
    ACK_BAD_LEN   = 1,
    ACK_BAD_ARG   = 2,
    ACK_BUSY      = 3,
};

/* ERR codes */
enum
{
    ERR_UNKNOWN_TYPE = 0x01,
    ERR_NO_VALID_NODE = 0x02,
};

typedef struct
{
    uint8_t  type;
    uint8_t  seq;
    uint16_t len;
    uint8_t  payload[FRAME_MAX_PAYLOAD];
} frame_t;

typedef struct
{
    uint8_t  state;
    uint16_t idx;        /* payload bytes received so far */
    uint16_t crc;        /* running CRC                    */
    uint16_t crc_rx;     /* CRC received in the trailer    */
    frame_t  f;          /* frame being assembled / ready  */
    uint32_t n_ok;       /* good frames                    */
    uint32_t n_crc_err;  /* frames dropped for bad CRC     */
    uint32_t n_len_err;  /* frames dropped for len > max   */
} frame_parser_t;

/* Build a complete frame into `out` (must hold len + FRAME_OVERHEAD bytes).
 * Returns the total number of bytes written, or 0 if len is too large. */
size_t frame_encode(uint8_t *out, uint8_t type, uint8_t seq,
                    const uint8_t *payload, uint16_t len);

void frame_parser_init(frame_parser_t *p);

/* Feed one received byte.
 * Returns 1 when a complete, CRC-valid frame is available in p->f,
 *        -1 when a frame was dropped (CRC or length error),
 *         0 otherwise. */
int frame_parser_feed(frame_parser_t *p, uint8_t byte);

/* Little-endian helpers (the Cortex-M4 is little-endian; memcpy keeps
 * them safe for unaligned buffers). */
void     put_u16(uint8_t *p, uint16_t v);
void     put_u32(uint8_t *p, uint32_t v);
void     put_f32(uint8_t *p, float v);
uint16_t get_u16(const uint8_t *p);
uint32_t get_u32(const uint8_t *p);
float    get_f32(const uint8_t *p);

#endif /* FRAME_H_ */
