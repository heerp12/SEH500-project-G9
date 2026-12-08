/*
 * ringbuf.h - single-producer / single-consumer byte ring buffer.
 *
 * The producer is the UART RX interrupt, the consumer is the main loop.
 * Only the producer writes `head` and only the consumer writes `tail`, so no
 * interrupt locking is needed. Size must be a power of two (index masking).
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-24, reviewed by the team.
 */
#ifndef RINGBUF_H_
#define RINGBUF_H_

#include <stdint.h>
#include <stdbool.h>

typedef struct
{
    uint8_t *buf;
    uint16_t mask;          /* size - 1 */
    volatile uint16_t head; /* next write position (producer) */
    volatile uint16_t tail; /* next read position (consumer) */
    volatile uint32_t dropped; /* bytes lost because the buffer was full */
} ringbuf_t;

/* `size` must be a power of two, at most 32768. */
void ringbuf_init(ringbuf_t *rb, uint8_t *storage, uint16_t size);

/* Producer side (ISR). Returns false and counts a drop if full. */
bool ringbuf_put(ringbuf_t *rb, uint8_t byte);

/* Consumer side (main loop). Returns false if empty. */
bool ringbuf_get(ringbuf_t *rb, uint8_t *byte);

uint16_t ringbuf_count(const ringbuf_t *rb);

#endif /* RINGBUF_H_ */
