/* Guest texture stream state shared by SW, OpenGL, and DirectX 11 paths.
 * Tracks NV4097-style offset/format so both backends can present real samples
 * when the FIFO supplies non-zero offsets. */
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct rsx_tex_stream {
    uint32_t offset;      /* guest VA; bit31 may mark MAIN vs LOCAL — strip before use */
    uint32_t pitch;
    uint32_t width;
    uint32_t height;
    uint32_t format;
    uint32_t last_nonzero; /* last non-zero offset seen (debug) */
    uint32_t bind_count;
} rsx_tex_stream;

void rsx_tex_stream_init(rsx_tex_stream* t);
/* Strip LOCAL/MAIN flag from offset; record bind. */
void rsx_tex_stream_set_offset(rsx_tex_stream* t, uint32_t offset);
void rsx_tex_stream_set_format(rsx_tex_stream* t, uint32_t format, uint32_t w, uint32_t h, uint32_t pitch);
uint32_t rsx_tex_stream_host_offset(const rsx_tex_stream* t);

#ifdef __cplusplus
}
#endif
