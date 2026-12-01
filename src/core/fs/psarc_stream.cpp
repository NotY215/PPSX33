/* CellFs-facing PSARC stream helpers — uses ps3rt_psarc_* from assets.cpp. */
#include "psarc_stream.h"
#include <cstring>

extern "C" int ps3rt_psarc_find(const char* guest_path, int* out_archive, int* out_entry);
extern "C" int ps3rt_psarc_entry_info(int archive, int entry, char* name_buf, int name_cap,
                                      unsigned long long* out_usize);
extern "C" int ps3rt_psarc_read_entry(int archive, int entry, unsigned long long offset,
                                     void* dst, unsigned long long nbytes,
                                     unsigned long long* out_read);
extern "C" void ps3rt_log(const char* fmt, ...);

extern "C" int psarc_stream_resolve(const char* guest_path, int* out_archive, int* out_entry,
                                    uint64_t* out_size) {
    if (!guest_path || !out_archive || !out_entry) return 0;
    *out_archive = -1;
    *out_entry = -1;
    if (out_size) *out_size = 0;
    if (!ps3rt_psarc_find(guest_path, out_archive, out_entry)) return 0;
    unsigned long long us = 0;
    char name[512];
    if (ps3rt_psarc_entry_info(*out_archive, *out_entry, name, (int)sizeof(name), &us) < 0)
        return 0;
    if (out_size) *out_size = (uint64_t)us;
    static int s_log;
    if (s_log < 8) {
        ps3rt_log("[psarc-stream] resolve \"%s\" -> arc=%d ent=%d size=%llu name=%s\n",
                  guest_path, *out_archive, *out_entry, (unsigned long long)us, name);
        ++s_log;
    }
    return 1;
}

extern "C" int64_t psarc_stream_read(int archive, int entry, uint64_t file_offset,
                                     void* dst, size_t nbytes) {
    if (!dst || !nbytes) return 0;
    unsigned long long got = 0;
    /* Prefer dedicated read API if present; otherwise 0 until assets exports it. */
#if defined(PS3RT_HAS_PSARC_READ)
    if (ps3rt_psarc_read_entry(archive, entry, file_offset, dst, (unsigned long long)nbytes, &got) == 0)
        return (int64_t)got;
#endif
    (void)archive; (void)entry; (void)file_offset;
    /* Placeholder until ps3rt_psarc_read_entry is fully wired in assets.cpp */
    static int s_warn;
    if (s_warn < 3) {
        ps3rt_log("[psarc-stream] read not fully wired yet arc=%d ent=%d off=%llu n=%zu\n",
                  archive, entry, (unsigned long long)file_offset, nbytes);
        ++s_warn;
    }
    return -1;
}
