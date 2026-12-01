/* MPEG-2 Program/Elementary (.M2V) stream probe for FMV / in-game video.
 * Full decode is future; this identifies streams and exposes size/rate hints
 * so present path can later blit decoded frames (OpenGL / DX11). */
#pragma once
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct m2v_info {
    uint32_t width;
    uint32_t height;
    uint32_t bitrate_hint;
    size_t stream_size;
    int valid;
} m2v_info;

int m2v_probe(const uint8_t* data, size_t size, m2v_info* out);

/* Optional: copy a black/clear RGB frame buffer sized to info (placeholder render). */
int m2v_fill_placeholder_rgba(const m2v_info* info, uint8_t* rgba, size_t rgba_bytes);

#ifdef __cplusplus
}
#endif
