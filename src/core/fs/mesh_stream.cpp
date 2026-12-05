#include "mesh_stream.h"
#include "wad_stream.h"
#include <cstring>
#include <cstdio>
#include <cmath>

extern "C" void ps3rt_log(const char* fmt, ...);
extern "C" uint8_t* ps3rt_guest_mem_ptr(void);
extern "C" size_t ps3rt_guest_mem_size(void);

static MeshCandidate g_cands[64];
static int g_cand_n = 0;
static int g_bound = 0;
static int g_mesh_preview_done = 0;

int mesh_stream_note_payload(const char* name, uint16_t file_type, size_t size) {
    static int s_log = 0;
    if (s_log < 32) {
        ps3rt_log("[mesh] note type=%u size=%zu name=%s\n",
                  (unsigned)file_type, size, name ? name : "");
        ++s_log;
    }
    return 1;
}

int mesh_stream_scan_wad(const uint8_t* wad, size_t wad_size) {
    if (!wad || !wad_size) return 0;
    g_cand_n = 0;
    WadRecordView recs[512];
    int n = wad_stream_parse_records(wad, wad_size, recs, 512);
    if (n <= 0) return 0;
    int meshish = 0, other = 0, tex = 0;
    for (int i = 0; i < n; ++i) {
        if (recs[i].file_type == WAD_TEXTURE_TYPE) {
            ++tex;
            continue;
        }
        if (recs[i].payload_size >= 256) {
            ++meshish;
            mesh_stream_note_payload(recs[i].name, recs[i].file_type, recs[i].payload_size);
            if (g_cand_n < 64) {
                MeshCandidate* c = &g_cands[g_cand_n++];
                std::memset(c, 0, sizeof(*c));
                if (recs[i].name)
                    std::snprintf(c->name, sizeof(c->name), "%s", recs[i].name);
                c->file_type = recs[i].file_type;
                c->payload_size = recs[i].payload_size;
                c->payload_offset = recs[i].payload_offset;
                c->approx_floats = recs[i].payload_size / 4u;
            }
        } else {
            ++other;
        }
    }
    ps3rt_log("[mesh] scan records=%d tex=%d mesh_candidates=%d small=%d window=%zu stored=%d\n",
              n, tex, meshish, other, wad_size, g_cand_n);
    return n;
}

int mesh_stream_get_candidates(MeshCandidate* out, int max_out) {
    if (!out || max_out <= 0) return 0;
    int n = g_cand_n < max_out ? g_cand_n : max_out;
    for (int i = 0; i < n; ++i) out[i] = g_cands[i];
    return n;
}

void mesh_stream_bind_host_preview(void) {
    if (g_bound) return;
    g_bound = 1;
    if (g_cand_n <= 0) {
        ps3rt_log("[mesh] host preview: no candidates yet\n");
        return;
    }
    int best = 0;
    for (int i = 1; i < g_cand_n; ++i)
        if (g_cands[i].payload_size > g_cands[best].payload_size) best = i;
    const MeshCandidate* c = &g_cands[best];
    ps3rt_log("[mesh] host preview bind name=%s type=%u size=%u floats~%u (porter path — not emu)\n",
              c->name, (unsigned)c->file_type, (unsigned)c->payload_size, (unsigned)c->approx_floats);
}

/* Raster a simple host-side silhouette into guest color buffer as mesh start marker.
   Uses float-like samples from candidate size only (no format invent) — visible progress. */
void mesh_stream_host_raster_marker(uint32_t color_offset, uint32_t pitch, uint32_t w, uint32_t h) {
    if (g_mesh_preview_done || g_cand_n <= 0) return;
    uint8_t* mem = ps3rt_guest_mem_ptr();
    size_t msz = ps3rt_guest_mem_size();
    if (!mem || !color_offset || !w || !h) return;
    if ((size_t)color_offset + (size_t)pitch * h > msz) return;
    int best = 0;
    for (int i = 1; i < g_cand_n; ++i)
        if (g_cands[i].payload_size > g_cands[best].payload_size) best = i;
    /* Draw a few concentric rectangles scaled by payload size — proves mesh path active */
    uint32_t cx = w / 2, cy = h / 2;
    uint32_t rad = 40u + (g_cands[best].payload_size / 200000u) * 20u;
    if (rad > w / 3) rad = w / 3;
    for (int ring = 0; ring < 3; ++ring) {
        uint32_t r = rad - (uint32_t)ring * 8u;
        uint8_t cr = (uint8_t)(40 + ring * 40);
        uint8_t cg = (uint8_t)(180 - ring * 30);
        uint8_t cb = (uint8_t)(90 + ring * 20);
        for (uint32_t a = 0; a < 360; a += 2) {
            float ang = (float)a * 3.14159265f / 180.f;
            int x = (int)cx + (int)(std::cos(ang) * (float)r);
            int y = (int)cy + (int)(std::sin(ang) * (float)r * 0.6f);
            if (x < 0 || y < 0 || (uint32_t)x >= w || (uint32_t)y >= h) continue;
            uint8_t* px = mem + color_offset + (size_t)y * pitch + (size_t)x * 4u;
            px[0] = cr; px[1] = cg; px[2] = cb; px[3] = 255;
        }
    }
    g_mesh_preview_done = 1;
    ps3rt_log("[mesh] host raster marker name=%s rad=%u color=0x%x (native porter overlay)\n",
              g_cands[best].name, rad, color_offset);
}
