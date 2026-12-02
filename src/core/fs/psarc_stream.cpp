/* CellFs / host-facing PSARC stream helpers (porter path — no full extract). */
#include "psarc_stream.h"
#include <cstring>

extern "C" int ps3rt_psarc_find(const char* guest_path, int* out_archive, int* out_entry);
extern "C" int ps3rt_psarc_entry_info(int archive, int entry, char* name_buf, int name_cap,
                                      unsigned long long* out_usize);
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
    if (!ps3rt_psarc_entry_info(*out_archive, *out_entry, name, (int)sizeof(name), &us))
        return 0;
    if (out_size) *out_size = (uint64_t)us;
    static int s_log = 0;
    if (s_log < 8) {
        ps3rt_log("[psarc-stream] resolve \"%s\" -> arc=%d ent=%d size=%llu name=%s\n",
                  guest_path, *out_archive, *out_entry, (unsigned long long)us, name);
        ++s_log;
    }
    return 1;
}

/* Full byte read stays in assets.cpp (HostFd + block inflate). This module
 * is the stable resolve surface for tools and future WAD/texture stages. */
extern "C" int64_t psarc_stream_read(int archive, int entry, uint64_t file_offset,
                                     void* dst, size_t nbytes) {
    (void)archive;
    (void)entry;
    (void)file_offset;
    (void)dst;
    (void)nbytes;
    static int s_warn = 0;
    if (s_warn < 2) {
        ps3rt_log("[psarc-stream] read: use cellFs / assets HostFd path (boot-force or guest open)\n");
        ++s_warn;
    }
    return -1;
}
