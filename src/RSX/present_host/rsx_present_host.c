#include "rsx_present_host.h"
#include <stddef.h>

/* Declarations from backend headers (linked in ps3rt). */
int rsx_gl_ready(void);
int rsx_gl_present_guest_rgba(const void* pixels, uint32_t w, uint32_t h, uint32_t pitch_bytes);
int rsx_gl_present_clear(float r, float g, float b, float a);
int rsx_vk_ready(void);
int rsx_vk_present_guest_rgba(const void* pixels, uint32_t w, uint32_t h, uint32_t pitch_bytes);
int rsx_vk_present_clear(float r, float g, float b, float a);

extern void ps3rt_log(const char* fmt, ...);

int rsx_present_host_guest_rgba(int backend, const void* pixels,
                                uint32_t w, uint32_t h, uint32_t pitch_bytes) {
    if (!pixels || !w || !h) return 0;
    if (backend == 1) {
        if (!rsx_gl_ready()) return 0;
        return rsx_gl_present_guest_rgba(pixels, w, h, pitch_bytes) ? 1 : 0;
    }
    if (!rsx_vk_ready()) return 0;
    return rsx_vk_present_guest_rgba(pixels, w, h, pitch_bytes) ? 1 : 0;
}

int rsx_present_host_clear(int backend, float r, float g, float b, float a) {
    if (backend == 1) {
        if (!rsx_gl_ready()) return 0;
        return rsx_gl_present_clear(r, g, b, a) ? 1 : 0;
    }
    if (!rsx_vk_ready()) return 0;
    return rsx_vk_present_clear(r, g, b, a) ? 1 : 0;
}

int rsx_present_host_color_surface(int backend, const uint8_t* mem, size_t mem_size,
                                   uint32_t color_offset, uint32_t pitch,
                                   uint32_t w, uint32_t h) {
    if (!mem || !w || !h || !color_offset) return 0;
    uint32_t pitchb = pitch ? pitch : (w * 4u);
    size_t need = (size_t)color_offset + (size_t)pitchb * (size_t)h;
    if (need > mem_size || color_offset >= mem_size) return 0;
    int ok = rsx_present_host_guest_rgba(backend, mem + color_offset, w, h, pitchb);
    static int s_log = 0;
    if (ok && s_log < 8) {
        ps3rt_log("[rsx] present_host backend=%d color=0x%x %ux%u pitch=%u\n",
                  backend, (unsigned)color_offset, (unsigned)w, (unsigned)h, (unsigned)pitchb);
        ++s_log;
    }
    return ok;
}
