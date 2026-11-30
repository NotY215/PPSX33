/* Unified host present for guest color surfaces (OpenGL 4.5 + Vulkan 1.1).
 * Call after SW raster or flip so both backends stay in sync with color_offset. */
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* backend: 0 = Vulkan, 1 = OpenGL (matches ps3rt_set_graphics_backend). */
int rsx_present_host_guest_rgba(int backend, const void* pixels,
                                uint32_t w, uint32_t h, uint32_t pitch_bytes);

int rsx_present_host_clear(int backend, float r, float g, float b, float a);

/* Present guest memory at color_offset if in range; returns 1 on success. */
int rsx_present_host_color_surface(int backend, const uint8_t* mem, size_t mem_size,
                                   uint32_t color_offset, uint32_t pitch,
                                   uint32_t w, uint32_t h);

#ifdef __cplusplus
}
#endif
