/* Unified host present for guest color surfaces (OpenGL 4.5 + DirectX 11). */
#pragma once
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* backend: 0 = OpenGL 4.5, 1 = DirectX 11 */
int rsx_present_host_guest_rgba(int backend, const void* pixels,
                                uint32_t w, uint32_t h, uint32_t pitch_bytes);
int rsx_present_host_clear(int backend, float r, float g, float b, float a);
int rsx_present_host_color_surface(int backend, const uint8_t* mem, size_t mem_size,
                                   uint32_t color_offset, uint32_t pitch,
                                   uint32_t w, uint32_t h);

#ifdef __cplusplus
}
#endif
