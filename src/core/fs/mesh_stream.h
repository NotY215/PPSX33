/* Lightweight mesh / model stream hooks for porter path (WAD non-tex records). */
#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct MeshCandidate {
    char name[64];
    uint16_t file_type;
    uint32_t payload_size;
    uint32_t payload_offset;
    uint32_t approx_floats;
} MeshCandidate;

int mesh_stream_scan_wad(const uint8_t* wad, size_t wad_size);
int mesh_stream_note_payload(const char* name, uint16_t file_type, size_t size);
int mesh_stream_get_candidates(MeshCandidate* out, int max_out);
void mesh_stream_bind_host_preview(void);
/* Host-side mesh path marker into guest color (porter, not full emu). */
void mesh_stream_host_raster_marker(uint32_t color_offset, uint32_t pitch, uint32_t w, uint32_t h);

#ifdef __cplusplus
}
#endif
