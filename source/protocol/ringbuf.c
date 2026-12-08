/*
 * ringbuf.c - SPSC byte ring buffer (see ringbuf.h).
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#include "protocol/ringbuf.h"

void ringbuf_init(ringbuf_t *rb, uint8_t *storage, uint16_t size)
{
    rb->buf     = storage;
    rb->mask    = (uint16_t)(size - 1u);
    rb->head    = 0;
    rb->tail    = 0;
    rb->dropped = 0;
}

bool ringbuf_put(ringbuf_t *rb, uint8_t byte)
{
    uint16_t next = (uint16_t)((rb->head + 1u) & rb->mask);
    if (next == rb->tail)
    {
        rb->dropped++;          /* full: keep old data, drop the new byte */
        return false;
    }
    rb->buf[rb->head] = byte;   /* write data first ...            */
    rb->head = next;            /* ... then publish the new head   */
    return true;
}

bool ringbuf_get(ringbuf_t *rb, uint8_t *byte)
{
    if (rb->tail == rb->head)
    {
        return false;           /* empty */
    }
    *byte = rb->buf[rb->tail];
    rb->tail = (uint16_t)((rb->tail + 1u) & rb->mask);
    return true;
}

uint16_t ringbuf_count(const ringbuf_t *rb)
{
    return (uint16_t)((rb->head - rb->tail) & rb->mask);
}
