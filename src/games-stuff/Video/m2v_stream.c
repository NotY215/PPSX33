#include "m2v_stream.h"
#include <string.h>

extern void ps3rt_log(const char* fmt, ...);

int m2v_probe(const uint8_t* data, size_t size, m2v_info* out) {
    if (!out) return 0;
    memset(out, 0, sizeof(*out));
    if (!data || size < 16) return 0;
    /* MPEG-2 start codes: 00 00 01 Bx */
    int found = 0;
    for (size_t i = 0; i + 4 < size && i < 4096; ++i) {
        if (data[i] == 0 && data[i+1] == 0 && data[i+2] == 1) {
            uint8_t sc = data[i+3];
            if (sc == 0xB3 && i + 7 < size) {
                /* sequence header */
                out->width = ((uint32_t)data[i+4] << 4) | (data[i+5] >> 4);
                out->height = (((uint32_t)data[i+5] & 0xF) << 8) | data[i+6];
                found = 1;
                break;
            }
            if (sc == 0xBA || sc == 0xB3 || sc == 0x00)
                found = 1;
        }
    }
    if (!found && !(data[0] == 0 && data[1] == 0 && data[2] == 1))
        return 0;
    out->stream_size = size;
    if (!out->width) out->width = 720;
    if (!out->height) out->height = 480;
    out->valid = 1;
    static int s_log;
    if (s_log < 4) {
        ps3rt_log("[video] M2V probe %ux%u size=%zu\n",
                  out->width, out->height, size);
        ++s_log;
    }
    return 1;
}

int m2v_fill_placeholder_rgba(const m2v_info* info, uint8_t* rgba, size_t rgba_bytes) {
    if (!info || !info->valid || !rgba) return 0;
    size_t need = (size_t)info->width * (size_t)info->height * 4u;
    if (rgba_bytes < need) return 0;
    for (size_t i = 0; i < need; i += 4) {
        rgba[i] = 16; rgba[i+1] = 16; rgba[i+2] = 32; rgba[i+3] = 255;
    }
    return 1;
}
