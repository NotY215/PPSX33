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
    uint32_t payload_offset; /* within the WAD window that was scanned */
    uint32_t approx_floats;  /* payload_size/4 heuristic */
} MeshCandidate;

int mesh_stream_scan_wad(const uint8_t* wad, size_t wad_size);
int mesh_stream_note_payload(const char* name, uint16_t file_type, size_t size);
/* Copy up to max_out candidates from last scan. Returns count. */
int mesh_stream_get_candidates(MeshCandidate* out, int max_out);
/* Log + mark ready for host path when guest starts real draws. */
void mesh_stream_bind_host_preview(void);

#ifdef __cplusplus
}
#endif
