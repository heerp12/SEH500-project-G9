/*
 * crc16.c - bitwise CRC-16/CCITT-FALSE.
 *
 * A bitwise loop (8 shifts per byte) is used instead of a 512-byte table:
 * the largest frame is 262 bytes, so this costs only a few microseconds at
 * 120 MHz and keeps flash usage small.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-24, reviewed by the team.
 */
#include "protocol/crc16.h"

uint16_t crc16_update_byte(uint16_t crc, uint8_t byte)
{
    crc ^= (uint16_t)((uint16_t)byte << 8);  /* bring the new byte into the top 8 bits */
    for (int bit = 0; bit < 8; bit++)
    {
        if (crc & 0x8000u)
        {
            crc = (uint16_t)((crc << 1) ^ 0x1021u); /* MSB was 1: shift and subtract poly */
        }
        else
        {
            crc = (uint16_t)(crc << 1);
        }
    }
    return crc;
}

uint16_t crc16_update(uint16_t crc, const uint8_t *data, size_t len)
{
    while (len--)
    {
        crc = crc16_update_byte(crc, *data++);
    }
    return crc;
}
