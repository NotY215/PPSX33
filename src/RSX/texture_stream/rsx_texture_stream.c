#include "rsx_texture_stream.h"

extern void ps3rt_log(const char* fmt, ...);

void rsx_tex_stream_init(rsx_tex_stream* t) {
    if (!t) return;
    t->offset = 0;
    t->pitch = 0;
    t->width = 256;
    t->height = 256;
    t->format = 0;
    t->last_nonzero = 0;
    t->bind_count = 0;
}

void rsx_tex_stream_set_offset(rsx_tex_stream* t, uint32_t offset) {
    if (!t) return;
    /* bit31: 1 = MAIN/IO, 0 = LOCAL — strip so host VA is clean */
    uint32_t host = offset & 0x7FFFFFFFu;
    t->offset = host;
    if (host) {
        t->last_nonzero = host;
        t->bind_count++;
        if (t->bind_count <= 12u)
            ps3rt_log("[rsx] tex_stream bind offset=0x%x (raw=0x%x) n=%u\n",
                      (unsigned)host, (unsigned)offset, (unsigned)t->bind_count);
    }
}

void rsx_tex_stream_set_format(rsx_tex_stream* t, uint32_t format, uint32_t w, uint32_t h, uint32_t pitch) {
    if (!t) return;
    t->format = format;
    if (w) t->width = w;
    if (h) t->height = h;
    if (pitch) t->pitch = pitch;
}

uint32_t rsx_tex_stream_host_offset(const rsx_tex_stream* t) {
    if (!t) return 0;
    return t->offset ? t->offset : t->last_nonzero;
}
