/*
 * crc16.h - CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF, no reflection, no xorout)
 *
 * Used by the serial frame layer (see docs: section 4.4). The CRC covers the
 * frame from the `type` byte to the end of the payload.
 * Check value: crc16_ccitt("123456789", 9) == 0x29B1.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-24, reviewed by the team.
 */
#ifndef CRC16_H_
#define CRC16_H_

#include <stdint.h>
#include <stddef.h>

#define CRC16_INIT 0xFFFFu

/* Feed `len` bytes into a running CRC and return the new CRC. */
uint16_t crc16_update(uint16_t crc, const uint8_t *data, size_t len);

/* Feed a single byte (used by the byte-by-byte frame parser). */
uint16_t crc16_update_byte(uint16_t crc, uint8_t byte);

/* One-shot CRC over a buffer, starting from CRC16_INIT. */
static inline uint16_t crc16_ccitt(const uint8_t *data, size_t len)
{
    return crc16_update(CRC16_INIT, data, len);
}

#endif /* CRC16_H_ */
