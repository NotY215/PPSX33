#include "mesh_stream.h"
#include "wad_stream.h"
#include <cstring>
#include <cstdio>

extern "C" void ps3rt_log(const char* fmt, ...);

static MeshCandidate g_cands[64];
static int g_cand_n = 0;
static int g_bound = 0;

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
    /* Largest candidate first — typically model/collision blob */
    int best = 0;
    for (int i = 1; i < g_cand_n; ++i)
        if (g_cands[i].payload_size > g_cands[best].payload_size) best = i;
    const MeshCandidate* c = &g_cands[best];
    ps3rt_log("[mesh] host preview bind name=%s type=%u size=%u floats~%u (guest draws still drive topology)\n",
              c->name, (unsigned)c->file_type, (unsigned)c->payload_size, (unsigned)c->approx_floats);
}
