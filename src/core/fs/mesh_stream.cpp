#include "mesh_stream.h"
#include "wad_stream.h"
#include <cstring>

extern "C" void ps3rt_log(const char* fmt, ...);

int mesh_stream_note_payload(const char* name, uint16_t file_type, size_t size) {
    static int s_log = 0;
    if (s_log < 24) {
        ps3rt_log("[mesh] note type=%u size=%zu name=%s\n",
                  (unsigned)file_type, size, name ? name : "");
        ++s_log;
    }
    return 1;
}

int mesh_stream_scan_wad(const uint8_t* wad, size_t wad_size) {
    if (!wad || !wad_size) return 0;
    WadRecordView recs[256];
    int n = wad_stream_parse_records(wad, wad_size, recs, 256);
    if (n <= 0) return 0;
    int meshish = 0, other = 0, tex = 0;
    for (int i = 0; i < n; ++i) {
        if (recs[i].file_type == WAD_TEXTURE_TYPE) {
            ++tex;
            continue;
        }
        /* Heuristic: large non-tex payloads are model/collision candidates */
        if (recs[i].payload_size >= 256) {
            ++meshish;
            mesh_stream_note_payload(recs[i].name, recs[i].file_type, recs[i].payload_size);
        } else {
            ++other;
        }
    }
    ps3rt_log("[mesh] scan records=%d tex=%d mesh_candidates=%d small=%d window=%zu\n",
              n, tex, meshish, other, wad_size);
    return n;
}
