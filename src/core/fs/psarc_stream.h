/* PSARC virtual stream handles for CellFs fallback (no full extract). */
#pragma once
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Returns 1 if path resolves to a loaded PSARC TOC entry. */
int psarc_stream_resolve(const char* guest_path, int* out_archive, int* out_entry,
                         uint64_t* out_size);

/* Read nbytes at file_offset into dst. Returns bytes read, or -1 on error. */
int64_t psarc_stream_read(int archive, int entry, uint64_t file_offset,
                          void* dst, size_t nbytes);

#ifdef __cplusplus
}
#endif
