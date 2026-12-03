/* Sliding window cache for PSARC/WAD virtual reads — reduces repeated inflate for linked assets. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct StreamWindowCache {
    uint8_t* data;
    size_t capacity;
    size_t size;
    uint64_t base_off;
    int valid;
} StreamWindowCache;

void stream_window_init(StreamWindowCache* c, size_t capacity);
void stream_window_free(StreamWindowCache* c);
/* Returns 1 if [off, off+len) is fully inside the cached window. */
int stream_window_hit(const StreamWindowCache* c, uint64_t off, size_t len);
/* Replace window contents. */
int stream_window_set(StreamWindowCache* c, uint64_t base_off, const uint8_t* src, size_t len);

#ifdef __cplusplus
}
#endif
