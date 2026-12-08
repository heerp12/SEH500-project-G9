/*
 * cmd.h - command dispatcher (host -> K64F) and frame sender (K64F -> host).
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#ifndef CMD_H_
#define CMD_H_

#include <stdint.h>
#include "protocol/frame.h"

/* Encode and transmit one frame (blue LED on while sending). */
void cmd_send(uint8_t type, const uint8_t *payload, uint16_t len);

/* Execute one received, CRC-valid frame and send the reply. */
void cmd_handle(const frame_t *f);

#endif /* CMD_H_ */
