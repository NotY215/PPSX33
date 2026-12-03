#include "stream_window_cache.h"
#include <stdlib.h>
#include <string.h>

void stream_window_init(StreamWindowCache* c, size_t capacity) {
    if (!c) return;
    memset(c, 0, sizeof(*c));
    if (capacity < 4096) capacity = 4096;
    c->data = (uint8_t*)malloc(capacity);
    c->capacity = c->data ? capacity : 0;
}

void stream_window_free(StreamWindowCache* c) {
    if (!c) return;
    free(c->data);
    memset(c, 0, sizeof(*c));
}

int stream_window_hit(const StreamWindowCache* c, uint64_t off, size_t len) {
    if (!c || !c->valid || !c->data) return 0;
    if (off < c->base_off) return 0;
    uint64_t end = off + (uint64_t)len;
    uint64_t wend = c->base_off + (uint64_t)c->size;
    return end <= wend;
}

int stream_window_set(StreamWindowCache* c, uint64_t base_off, const uint8_t* src, size_t len) {
    if (!c || !c->data || !src || !len) return 0;
    if (len > c->capacity) len = c->capacity;
    memcpy(c->data, src, len);
    c->base_off = base_off;
    c->size = len;
    c->valid = 1;
    return 1;
}
