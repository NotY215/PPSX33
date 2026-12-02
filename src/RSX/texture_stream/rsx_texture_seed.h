#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
void rsx_texture_seed_set(const void* data, size_t size, const char* source_name);
void rsx_texture_seed_set_rgba(const void* rgba, int width, int height, const char* source_name);
int rsx_texture_seed_get(const uint8_t** out_data, size_t* out_size, char* name_buf, int name_cap);
int rsx_texture_seed_get_rgba(const uint8_t** out_rgba, int* out_w, int* out_h, char* name_buf, int name_cap);
#ifdef __cplusplus
}
#endif
