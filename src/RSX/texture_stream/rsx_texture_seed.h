/* Host-side texture seed from streamed WAD/PSARC windows (porter, not full RSX decode). */
#pragma once
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Register a host buffer that may contain DDS or WAD type-13 payload. */
void rsx_texture_seed_set(const void* data, size_t size, const char* source_name);

/* Peek last seed (read-only). Returns 1 if a seed exists. */
int rsx_texture_seed_get(const uint8_t** out_data, size_t* out_size, char* name_buf, int name_cap);

#ifdef __cplusplus
}
#endif
