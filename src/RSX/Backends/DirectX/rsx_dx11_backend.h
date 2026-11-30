/* DirectX 11 present path for PPSX33 (secondary to OpenGL 4.5). */
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef PPSX33_DX11_API
#if defined(_WIN32) && defined(PS3RT_BUILD_DLL)
#define PPSX33_DX11_API __declspec(dllexport)
#else
#define PPSX33_DX11_API
#endif
#endif

PPSX33_DX11_API int  rsx_dx11_init(void* hwnd, uint32_t w, uint32_t h);
PPSX33_DX11_API void rsx_dx11_shutdown(void);
PPSX33_DX11_API int  rsx_dx11_ready(void);
PPSX33_DX11_API int  rsx_dx11_resize(uint32_t w, uint32_t h);
PPSX33_DX11_API int  rsx_dx11_present_clear(float r, float g, float b, float a);
PPSX33_DX11_API int  rsx_dx11_present_guest_rgba(const void* pixels, uint32_t w, uint32_t h, uint32_t pitch_bytes);
PPSX33_DX11_API void rsx_dx11_poll_window(void);

#ifdef __cplusplus
}
#endif
