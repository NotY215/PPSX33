/* Lightweight mesh / model stream hooks for porter path (WAD non-tex records). */
#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Scan WAD window for non-texture records; log counts by file_type. Returns record count. */
int mesh_stream_scan_wad(const uint8_t* wad, size_t wad_size);
/* Reserve API: bind a named payload blob for future host draw (size only for now). */
int mesh_stream_note_payload(const char* name, uint16_t file_type, size_t size);
#ifdef __cplusplus
}
#endif
