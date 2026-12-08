/*
 * field_tx.h - turn one sampling round into frames:
 *   RAW_SAMPLE per channel, then for each channel IDW -> FIELD_HDR + FIELD_CHUNKs.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#ifndef FIELD_TX_H_
#define FIELD_TX_H_

#include <stdint.h>
#include "packages/package.h"
#include "sensor/sampler.h"

#define FIELD_CHUNK_FLOATS 60u     /* 240 data bytes + 4 header bytes */

void field_tx_send_raw(const package_t *pkg, const sample_set_t *set);

/* Returns false if no node of this round was valid (ERR sent instead). */
bool field_tx_send_field(const package_t *pkg, const sample_set_t *set,
                         uint8_t ch, uint8_t impl);

#endif /* FIELD_TX_H_ */
