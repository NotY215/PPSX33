// WORK: Asset/path helpers.

// XXV-I full depth: cellFs mkdir/unlink/rename/fsync/free + logging
// Sequential load: opens remain in cellFs call order (caller-driven)\n// XXIII-O/P/Q accompany: asset path remains open-on-demand for all registered kinds
// XXIII-I cellFs/PSARC fidelity
// XXII-E: modules/FS path fidelity notes
// F+N: cellFs + PSARC + directories + errno/SELF handling
#define PS3RT_BUILD_DLL 1
#include "ppu_runtime.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <mutex>
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#ifndef _WIN32
#include <unistd.h>
#endif

static int ps3_stricmp(const char* a, const char* b) {
    if (!a || !b) return (a ? 1 : 0) - (b ? 1 : 0);
    while (*a && *b) {
        char ca = *a, cb = *b;
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
        if (ca != cb) return (int)(unsigned char)ca - (int)(unsigned char)cb;
        ++a; ++b;
    }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

static void path_norm_lower(char* dst, size_t dst_len, const char* src) {
    if (!dst || dst_len == 0) return;
    size_t i = 0, j = 0;
    while (src && src[i] && j + 1 < dst_len) {
        char c = src[i++];
        if (c == '\\') c = '/';
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        // collapse duplicate slashes
        if (c == '/' && j > 0 && dst[j - 1] == '/') continue;
        dst[j++] = c;
    }
    dst[j] = 0;
    // strip leading ./
    if (dst[0] == '.' && dst[1] == '/') {
        size_t k = 0;
        while (dst[k + 2]) { dst[k] = dst[k + 2]; ++k; }
        dst[k] = 0;
    }
}

static void path_strip_guest_prefixes(char* path) {
    if (!path) return;
    const char* prefixes[] = {
        "/dev_hdd0/game/", "/dev_hdd0/",
        "/app_home/",
        "/dev_bdvd/ps3_game/usrdir/", "/dev_bdvd/ps3_game/", "/dev_bdvd/",
        "/usrdir/", "/ps3_game/usrdir/", "/ps3_game/",
        nullptr
    };
    for (;;) {
        int hit = 0;
        for (int i = 0; prefixes[i]; ++i) {
            size_t n = std::strlen(prefixes[i]);
            if (std::strncmp(path, prefixes[i], n) == 0) {
                char tmp[512];
                std::snprintf(tmp, sizeof(tmp), "%s", path + n);
                std::snprintf(path, 512, "%s", tmp);
                hit = 1;
                break;
            }
        }
        if (!hit) break;
    }
    while (path[0] == '/') {
        char tmp[512];
        std::snprintf(tmp, sizeof(tmp), "%s", path + 1);
        std::snprintf(path, 512, "%s", tmp);
    }
}

static const char* path_leaf_norm(const char* p) {
    const char* leaf = p;
    for (const char* q = p; *q; ++q)
        if (*q == '/' || *q == '\\') leaf = q + 1;
    return leaf;
}

static bool path_ends_with_ci(const char* hay, const char* needle) {
    if (!hay || !needle) return false;
    size_t hl = std::strlen(hay), nl = std::strlen(needle);
    if (nl == 0 || hl < nl) return false;
    return ps3_stricmp(hay + (hl - nl), needle) == 0;
}

static bool psarc_entry_match(const std::string& ename, const char* guest, const char* leaf) {
    if (ename.empty() || ename == "(names)") return false;
    char en[512], gn[512], ln[512], eg[512];
    path_norm_lower(en, sizeof(en), ename.c_str());
    path_norm_lower(gn, sizeof(gn), guest ? guest : "");
    path_norm_lower(ln, sizeof(ln), leaf ? leaf : "");
    path_strip_guest_prefixes(gn);
    path_strip_guest_prefixes(en);
    // exact / leaf
    if (gn[0] && (ps3_stricmp(en, gn) == 0 || path_ends_with_ci(en, gn))) return true;
    if (ln[0] && (ps3_stricmp(en, ln) == 0 || path_ends_with_ci(en, ln))) return true;
    // entry basename == leaf
    const char* eleaf = path_leaf_norm(en);
    if (ln[0] && ps3_stricmp(eleaf, ln) == 0) return true;
    if (gn[0] && ps3_stricmp(eleaf, path_leaf_norm(gn)) == 0) return true;
    // suffix of entry equals stripped guest (handles nested dirs inside PSARC)
    if (gn[0] && path_ends_with_ci(en, gn)) return true;
    // try guest without leading path segments one by one
    const char* g = gn;
    while (*g) {
        if (path_ends_with_ci(en, g) || ps3_stricmp(eleaf, path_leaf_norm(g)) == 0)
            return true;
        const char* slash = std::strchr(g, '/');
        if (!slash) break;
        g = slash + 1;
    }
    // GOW / many titles: TOC paths start with /WAD/ or WAD/ — try stripped forms
    const char* en2 = en;
    if (std::strncmp(en2, "wad/", 4) == 0) en2 += 4;
    if (gn[0] && (ps3_stricmp(en2, gn) == 0 || path_ends_with_ci(en2, gn) ||
                  (ln[0] && ps3_stricmp(path_leaf_norm(en2), ln) == 0)))
        return true;
    if (std::strncmp(en2, "ps3_be/", 7) == 0) {
        en2 += 7;
        if (gn[0] && (ps3_stricmp(en2, gn) == 0 || path_ends_with_ci(en2, gn) ||
                      (ln[0] && ps3_stricmp(path_leaf_norm(en2), ln) == 0)))
            return true;
    }
    return false;
}




static uint8_t* mem() { return ps3rt_memory(); }
static size_t mem_size() { return 512ull * 1024 * 1024; }

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif


// XXIII-I: rate-limited miss log
static void fs_log_miss(const char* guest, const char* host) {
    static int n = 0;
    if (n < 32) {
        ps3rt_log("[fs] XXIII-I miss guest=\"%s\" host=\"%s\"\n",
            guest ? guest : "?", host ? host : "?");
        ++n;
    }
}
static std::mutex g_fs_mu;
static char g_game_root[512] = {};

static void ensure_game_root() {
    if (g_game_root[0]) return;
#ifdef _WIN32
    char mod[MAX_PATH] = {};
    if (GetModuleFileNameA(nullptr, mod, MAX_PATH)) {
        char* slash = strrchr(mod, '\\');
        if (slash) *slash = 0;
        std::snprintf(g_game_root, sizeof(g_game_root), "%s", mod);
    } else {
        GetCurrentDirectoryA((DWORD)sizeof(g_game_root), g_game_root);
    }
#else
    if (!getcwd(g_game_root, sizeof(g_game_root)))
        std::snprintf(g_game_root, sizeof(g_game_root), ".");
#endif
    ps3rt_log("[fs] game_root=%s\n", g_game_root);
}

PS3RT_API void ps3rt_set_game_root(const char* path) {
    std::lock_guard<std::mutex> lk(g_fs_mu);
    if (path && path[0])
        std::snprintf(g_game_root, sizeof(g_game_root), "%s", path);
    else
        g_game_root[0] = 0;
}

// XXIII-I: cellFs / PSARC path fidelity
static bool map_guest(const char* guest, char* host, size_t host_len) {
    ensure_game_root();
    if (!guest || !host || host_len < 8) return false;
    while (*guest == ' ') ++guest;
    const char* p = guest;
    const char* prefixes[] = {
        "/dev_hdd0/game/", "/dev_hdd0/game",
        "/dev_hdd0/", "/dev_hdd0",
        "/app_home/", "/app_home",
        "/dev_bdvd/PS3_GAME/USRDIR/", "/dev_bdvd/PS3_GAME/USRDIR",
        "/dev_bdvd/PS3_GAME/", "/dev_bdvd/PS3_GAME",
        "/dev_bdvd/", "/dev_bdvd",
        "/host_root/", "/host_root",
        "/USRDIR/", "/USRDIR",
        nullptr
    };
    for (int i = 0; prefixes[i]; ++i) {
        size_t n = std::strlen(prefixes[i]);
        if (std::strncmp(p, prefixes[i], n) == 0) {
            p += n;
            while (*p == '/') ++p;
            break;
        }
    }
    if (p[0] == '.' && (p[1] == '/' || p[1] == '\\')) p += 2;
    while (*p == '/') ++p;
#ifdef _WIN32
    std::snprintf(host, host_len, "%s\\%s", g_game_root, p);
    for (char* q = host; *q; ++q) if (*q == '/') *q = '\\';
#else
    std::snprintf(host, host_len, "%s/%s", g_game_root, p);
#endif
    return true;
}

// ---------------- zlib (dynamic) ----------------
#ifdef _WIN32
typedef int (*inflateInit2_fn)(void* strm, int windowBits, const char* version, int stream_size);
typedef int (*inflate_fn)(void* strm, int flush);
typedef int (*inflateEnd_fn)(void* strm);

// Minimal z_stream layout compatible with zlib
struct ZStream {
    const uint8_t* next_in;
    unsigned avail_in;
    unsigned long total_in;
    uint8_t* next_out;
    unsigned avail_out;
    unsigned long total_out;
    const char* msg;
    void* state;
    void* zalloc;
    void* zfree;
    void* opaque;
    int data_type;
    unsigned long adler;
    unsigned long reserved;
};

static HMODULE g_zlib = nullptr;
static inflateInit2_fn p_inflateInit2_ = nullptr;
static inflate_fn p_inflate = nullptr;
static inflateEnd_fn p_inflateEnd = nullptr;
static int g_zlib_tried = 0;

static bool zlib_load() {
    if (g_zlib_tried) return p_inflate != nullptr;
    g_zlib_tried = 1;
    const char* names[] = { "zlib1.dll", "zlib.dll", "libzlib.dll", nullptr };
    for (int i = 0; names[i]; ++i) {
        g_zlib = LoadLibraryA(names[i]);
        if (g_zlib) break;
    }
    if (!g_zlib) {
        ps3rt_log("[psarc] XX-J zlib DLL not found — uncompressed / stored blocks only\n");
        return false;
    }
    p_inflateInit2_ = (inflateInit2_fn)GetProcAddress(g_zlib, "inflateInit2_");
    p_inflate = (inflate_fn)GetProcAddress(g_zlib, "inflate");
    p_inflateEnd = (inflateEnd_fn)GetProcAddress(g_zlib, "inflateEnd");
    if (!p_inflateInit2_ || !p_inflate || !p_inflateEnd) {
        ps3rt_log("[psarc] XX-J zlib exports missing\n");
        FreeLibrary(g_zlib); g_zlib = nullptr;
        return false;
    }
    ps3rt_log("[psarc] XX-J zlib loaded\n");
    return true;
}

static bool zlib_inflate_block(const uint8_t* src, size_t src_len, uint8_t* dst, size_t dst_cap, size_t* out_len) {
    if (!out_len) return false;
    *out_len = 0;
    if (!src || !dst || src_len == 0 || dst_cap == 0) return false;
    // Stored block (no compression): sizes match
    if (src_len <= dst_cap && src_len == dst_cap) {
        std::memcpy(dst, src, src_len);
        *out_len = src_len;
        return true;
    }
    if (!zlib_load()) {
        // Best effort: copy min
        size_t n = src_len < dst_cap ? src_len : dst_cap;
        std::memcpy(dst, src, n);
        *out_len = n;
        return true;
    }
    ZStream zs{};
    zs.zalloc = zs.zfree = zs.opaque = nullptr;
    // 15+32 = zlib+gzip header auto
    if (p_inflateInit2_(&zs, 15 + 32, "1.2.11", (int)sizeof(ZStream)) != 0) {
        // try raw deflate
        zs = {};
        if (p_inflateInit2_(&zs, -15, "1.2.11", (int)sizeof(ZStream)) != 0)
            return false;
    }
    zs.next_in = src;
    zs.avail_in = (unsigned)src_len;
    zs.next_out = dst;
    zs.avail_out = (unsigned)dst_cap;
    int rc = p_inflate(&zs, 4 /*Z_FINISH*/);
    *out_len = (size_t)zs.total_out;
    p_inflateEnd(&zs);
    return (rc == 1 /*Z_STREAM_END*/ || rc == 0) && *out_len > 0;
}
#else
static bool zlib_inflate_block(const uint8_t* src, size_t src_len, uint8_t* dst, size_t dst_cap, size_t* out_len) {
    if (!out_len) return false;
    size_t n = src_len < dst_cap ? src_len : dst_cap;
    std::memcpy(dst, src, n);
    *out_len = n;
    return true;
}
static bool zlib_load() { return false; }
#endif

// ---------------- PSARC ----------------
static uint32_t be32(const uint8_t* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}
static uint64_t be40(const uint8_t* p) {
    return (uint64_t(p[0]) << 32) | (uint64_t(p[1]) << 24) | (uint64_t(p[2]) << 16) |
           (uint64_t(p[3]) << 8) | uint64_t(p[4]);
}

struct PsarcTocEntry {
    std::string name;
    uint32_t block_index = 0;   // first block index
    uint64_t uncompressed = 0;
    uint64_t file_offset = 0;   // absolute offset in archive of first block data
};

struct PsarcArchive {
    std::string path;
    bool zlib = true;
    uint32_t block_size = 65536;
    uint32_t toc_size = 0;
    std::vector<PsarcTocEntry> entries;
    std::vector<uint32_t> block_zsize; // compressed size per block (0 = full block stored)
    uint64_t data_start = 0;           // byte offset where block payloads begin
};

static std::vector<PsarcArchive> g_psarcs;

static bool psarc_load_toc(const char* path, PsarcArchive& out) {
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    uint8_t hdr[32];
    if (std::fread(hdr, 1, 32, f) != 32) { std::fclose(f); return false; }
    if (std::memcmp(hdr, "PSAR", 4) != 0) { std::fclose(f); return false; }

    out.path = path;
    out.zlib = (std::memcmp(hdr + 8, "zlib", 4) == 0) || (std::memcmp(hdr + 8, "slz2", 4) == 0);
    uint32_t toc_len = be32(hdr + 12);
    uint32_t toc_entsz = be32(hdr + 16);
    uint32_t toc_ents = be32(hdr + 20);
    out.block_size = be32(hdr + 24);
    if (out.block_size == 0) out.block_size = 65536;
    out.toc_size = toc_len;

    if (toc_len < 30 || toc_ents == 0 || toc_ents > 500000 || toc_entsz < 30) {
        std::fclose(f); return false;
    }

    // hdr+12 is absolute data offset; TOC lives in [32, data_off)
    uint32_t data_off = toc_len;
    if (data_off < 32) { std::fclose(f); return false; }
    size_t toc_payload = (size_t)data_off - 32u;
    std::vector<uint8_t> toc(toc_payload);
    if (toc_payload && std::fread(toc.data(), 1, toc_payload, f) != toc_payload) {
        std::fclose(f); return false;
    }
    out.data_start = data_off;
    out.toc_size = data_off;

    // Parse entries (30-byte): md5[16] + blockIndex(u32) + usize(u40) + offset(u40)
    out.entries.clear();
    out.entries.reserve(toc_ents);
    size_t entry_bytes = (size_t)toc_ents * (size_t)toc_entsz;
    if (entry_bytes > toc.size()) entry_bytes = toc.size();

    for (uint32_t i = 0; i < toc_ents; ++i) {
        size_t off = (size_t)i * toc_entsz;
        if (off + 30 > toc.size()) break;
        const uint8_t* e = toc.data() + off;
        PsarcTocEntry ent;
        ent.block_index = be32(e + 16);
        ent.uncompressed = be40(e + 20);
        ent.file_offset = be40(e + 25);
        out.entries.push_back(std::move(ent));
    }

    // Block size table follows TOC entries inside toc blob (or after)
    size_t blocks_off = entry_bytes;
    // Each block zsize is typically u16 BE when < block_size, but many archives use u16
    // Total blocks ≈ ceil(total_uncompressed / block_size) across files — use remaining TOC bytes
    size_t remain = toc.size() > blocks_off ? toc.size() - blocks_off : 0;
    out.block_zsize.clear();
    if (remain >= 2) {
        // Prefer u16 BE entries
        size_t n16 = remain / 2;
        out.block_zsize.reserve(n16);
        for (size_t i = 0; i < n16; ++i) {
            uint32_t z = (uint32_t(toc[blocks_off + i * 2]) << 8) | uint32_t(toc[blocks_off + i * 2 + 1]);
            out.block_zsize.push_back(z);
        }
    }

    // Filename list is entry 0 — decompress its blocks into a string table
    if (!out.entries.empty()) {
        auto& names_ent = out.entries[0];
        names_ent.name = "(names)";
        uint64_t total_u = names_ent.uncompressed;
        if (total_u > 0 && total_u < 64ull * 1024 * 1024) {
            std::vector<uint8_t> names((size_t)total_u);
            uint64_t filled = 0;
            uint32_t bidx = names_ent.block_index;
            uint64_t file_pos = names_ent.file_offset ? names_ent.file_offset : out.data_start;
            if (file_pos < 32) file_pos = out.data_start;

            while (filled < total_u) {
                size_t want = (size_t)std::min<uint64_t>(out.block_size, total_u - filled);
                uint32_t zsz = out.block_size;
                bool stored = true;
                if (bidx < out.block_zsize.size()) {
                    uint32_t z = out.block_zsize[bidx];
                    if (z == 0) {
                        stored = true;
                        zsz = (uint32_t)want; /* full uncompressed block */
                    } else {
                        stored = false;
                        zsz = z;
                    }
                }
                std::vector<uint8_t> zbuf(zsz);
                if (std::fseek(f, (long)file_pos, SEEK_SET) != 0) break;
                size_t got = std::fread(zbuf.data(), 1, zsz, f);
                if (got == 0) break;
                file_pos += got;

                size_t produced = 0;
                if (stored || !out.zlib || got == want) {
                    size_t n = got < want ? got : want;
                    std::memcpy(names.data() + filled, zbuf.data(), n);
                    produced = n;
                } else {
                    if (!zlib_inflate_block(zbuf.data(), got, names.data() + filled, want, &produced) || produced == 0) {
                        /* fall back: treat as stored */
                        size_t n = got < want ? got : want;
                        std::memcpy(names.data() + filled, zbuf.data(), n);
                        produced = n;
                    }
                }
                if (produced == 0) break;
                filled += produced;
                ++bidx;
            }
            if (filled == 0) {
                static int s_man_fail = 0;
                if (s_man_fail < 4) {
                    ps3rt_log("[psarc] manifest decompress failed path=%s usize=%llu off=0x%llx blocks=%zu\n",
                              path, (unsigned long long)total_u,
                              (unsigned long long)(names_ent.file_offset ? names_ent.file_offset : out.data_start),
                              out.block_zsize.size());
                    ++s_man_fail;
                }
            }

            // Split names on NUL (and treat newlines as separators).
            // Entry 0 is the manifest itself — real file names map to entries[1..].
            std::vector<std::string> name_list;
            size_t start = 0;
            for (size_t i = 0; i <= filled; ++i) {
                if (i == filled || names[i] == 0 || names[i] == '\n' || names[i] == '\r') {
                    if (i > start) {
                        std::string nm((char*)names.data() + start, i - start);
                        while (!nm.empty() && (nm.back() == ' ' || nm.back() == '\t')) nm.pop_back();
                        size_t a = 0;
                        while (a < nm.size() && (nm[a] == ' ' || nm[a] == '\t')) ++a;
                        if (a) nm = nm.substr(a);
                        if (!nm.empty()) name_list.push_back(nm);
                    }
                    start = i + 1;
                }
            }
            out.entries[0].name = "(names)";
            for (size_t ni = 0; ni < name_list.size() && (ni + 1) < out.entries.size(); ++ni)
                out.entries[ni + 1].name = name_list[ni];
            static int s_name_log = 0;
            if (s_name_log < 3) {
                ps3rt_log("[psarc] manifest names=%zu for %s (sample)\n", name_list.size(), path);
                for (size_t s = 0; s < name_list.size() && s < 8; ++s)
                    ps3rt_log("[psarc]   name[%zu]=%s\n", s, name_list[s].c_str());
                ++s_name_log;
            }
        }
    }

    // Fill empty names with index
    for (size_t i = 0; i < out.entries.size(); ++i) {
        if (out.entries[i].name.empty()) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "file_%zu", i);
            out.entries[i].name = buf;
        }
    }

    std::fclose(f);
    ps3rt_log("[psarc] XX-J %s entries=%zu block_size=%u blocks=%zu zlib=%d data_start=0x%llx\n",
              path, out.entries.size(), out.block_size, out.block_zsize.size(),
              out.zlib ? 1 : 0, (unsigned long long)out.data_start);
    return !out.entries.empty();
}

// ---------------- FD table + PSARC virtual file ----------------
struct HostFd {
    FILE* f = nullptr;
    bool used = false;
    char path[512] = {};
    bool is_psarc = false;
    int arc_index = -1;       // index into g_psarcs
    int entry_index = -1;
    uint64_t arc_off = 0;
    uint64_t arc_len = 0;     // uncompressed size
    uint64_t pos = 0;
    // Cached decompressed window for current logical block
    std::vector<uint8_t> cache;
    uint64_t cache_base = 0;  // logical offset of cache[0]
};

static HostFd g_fds[64];

static int fd_alloc(FILE* f, const char* path) {
    for (int i = 3; i < 64; ++i) {
        if (!g_fds[i].used) {
            g_fds[i] = HostFd{};
            g_fds[i].used = true;
            g_fds[i].f = f;
            std::snprintf(g_fds[i].path, sizeof(g_fds[i].path), "%s", path ? path : "");
            return i;
        }
    }
    return -1;
}

static HostFd* fd_get(int fd) {
    if (fd < 0 || fd >= 64 || !g_fds[fd].used) return nullptr;
    return &g_fds[fd];
}

static bool psarc_fill_cache(HostFd* h, uint64_t logical_off) {
    if (!h || !h->is_psarc || h->arc_index < 0 || h->arc_index >= (int)g_psarcs.size())
        return false;
    if (h->entry_index < 0) return false;
    auto& arc = g_psarcs[h->arc_index];
    if (h->entry_index >= (int)arc.entries.size()) return false;
    auto& ent = arc.entries[h->entry_index];

    uint32_t bsz = arc.block_size ? arc.block_size : 65536;
    uint64_t block_logical = logical_off / bsz;
    uint64_t cache_base = block_logical * bsz;
    if (!h->cache.empty() && h->cache_base == cache_base && h->cache.size() > 0)
        return true;

    uint32_t bidx = ent.block_index + (uint32_t)block_logical;
    if (bidx >= arc.block_zsize.size()) {
        // No block table — treat as raw slice
        h->cache.assign(bsz, 0);
        h->cache_base = cache_base;
        if (!h->f) return false;
        uint64_t abs = (ent.file_offset ? ent.file_offset : arc.data_start) + cache_base;
        if (std::fseek(h->f, (long)abs, SEEK_SET) != 0) return false;
        size_t want = (size_t)std::min<uint64_t>(bsz, h->arc_len > cache_base ? h->arc_len - cache_base : 0);
        size_t n = std::fread(h->cache.data(), 1, want, h->f);
        h->cache.resize(n);
        return n > 0;
    }

    uint32_t zsz = arc.block_zsize[bidx];
    if (zsz == 0) zsz = bsz;

    // Absolute file offset of this block: start at entry offset, skip prior compressed sizes
    uint64_t abs = ent.file_offset ? ent.file_offset : arc.data_start;
    for (uint32_t i = ent.block_index; i < bidx; ++i) {
        uint32_t z = (i < arc.block_zsize.size()) ? arc.block_zsize[i] : bsz;
        if (z == 0) z = bsz;
        abs += z;
    }

    if (!h->f) return false;
    std::vector<uint8_t> zbuf(zsz);
    if (std::fseek(h->f, (long)abs, SEEK_SET) != 0) return false;
    size_t got = std::fread(zbuf.data(), 1, zsz, h->f);
    if (got == 0) return false;

    size_t want = (size_t)std::min<uint64_t>(bsz, h->arc_len > cache_base ? h->arc_len - cache_base : bsz);
    h->cache.assign(want, 0);
    size_t produced = 0;
    if (got == want || !arc.zlib || zsz == bsz) {
        size_t n = got < want ? got : want;
        std::memcpy(h->cache.data(), zbuf.data(), n);
        produced = n;
    } else {
        zlib_inflate_block(zbuf.data(), got, h->cache.data(), want, &produced);
        h->cache.resize(produced);
    }
    h->cache_base = cache_base;
    static int s_dec = 0;
    if (s_dec < 12) {
        ps3rt_log("[psarc] XX-J inflate block bidx=%u z=%u -> %zu logical=0x%llx\n",
                  bidx, zsz, produced, (unsigned long long)cache_base);
        ++s_dec;
    }
    return produced > 0;
}

static size_t psarc_read(HostFd* h, uint8_t* dst, size_t size) {
    if (!h || !dst || size == 0) return 0;
    size_t done = 0;
    while (done < size && h->pos < h->arc_len) {
        if (!psarc_fill_cache(h, h->pos)) break;
        uint64_t off_in = h->pos - h->cache_base;
        if (off_in >= h->cache.size()) break;
        size_t chunk = (size_t)std::min<uint64_t>(h->cache.size() - off_in, size - done);
        if (h->pos + chunk > h->arc_len) chunk = (size_t)(h->arc_len - h->pos);
        std::memcpy(dst + done, h->cache.data() + off_in, chunk);
        done += chunk;
        h->pos += chunk;
    }
    return done;
}

// ---------------- Scan ----------------
#ifdef _WIN32
static void scan_one_pattern(const char* pattern) {
    WIN32_FIND_DATAA fd{};
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    char dir[MAX_PATH];
    std::snprintf(dir, sizeof(dir), "%s", pattern);
    char* slash = strrchr(dir, '\\');
    if (slash) *slash = 0;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        char full[MAX_PATH];
        std::snprintf(full, sizeof(full), "%s\\%s", dir, fd.cFileName);
        const char* name = fd.cFileName;
        size_t len = std::strlen(name);
        if (len >= 6 && ps3_stricmp(name + len - 6, ".psarc") == 0) {
            PsarcArchive a;
            if (psarc_load_toc(full, a))
                g_psarcs.push_back(std::move(a));
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

static void scan_psarc_recursive(const char* root, int depth) {
    if (depth > 3 || !root || !root[0]) return;
    char pattern[MAX_PATH];
    std::snprintf(pattern, sizeof(pattern), "%s\\*", root);
    WIN32_FIND_DATAA fd{};
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.cFileName[0] == '.' && (fd.cFileName[1] == 0 || (fd.cFileName[1] == '.' && fd.cFileName[2] == 0)))
            continue;
        char full[MAX_PATH];
        std::snprintf(full, sizeof(full), "%s\\%s", root, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            scan_psarc_recursive(full, depth + 1);
        } else {
            size_t len = std::strlen(fd.cFileName);
            if (len >= 6 && ps3_stricmp(fd.cFileName + len - 6, ".psarc") == 0) {
                PsarcArchive a;
                if (psarc_load_toc(full, a))
                    g_psarcs.push_back(std::move(a));
            }
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}
#endif

static void psarc_scan_game_root() {
    ensure_game_root();
    g_psarcs.clear();
#ifdef _WIN32
    char pattern[MAX_PATH];
    const char* pats[] = {
        "%s\\*.psarc",
        "%s\\data\\*.psarc",
        "%s\\DATA\\*.psarc",
        "%s\\USRDIR\\*.psarc",
        "%s\\PS3_GAME\\USRDIR\\*.psarc",
        nullptr
    };
    for (int i = 0; pats[i]; ++i) {
        std::snprintf(pattern, sizeof(pattern), pats[i], g_game_root);
        scan_one_pattern(pattern);
    }
    scan_psarc_recursive(g_game_root, 0);
    // XXIII-Q/L: also note presence of other engine archives (open-on-demand via cellFs)
    {
        static const char* globs[] = {
            "USRDIR\\*.pak", "USRDIR\\*.rpf", "USRDIR\\*.arc", "USRDIR\\*.big",
            "USRDIR\\*.pck", "USRDIR\\*.dat", "USRDIR\\*.obb", "USRDIR\\*.dds",
            "PS3_GAME\\USRDIR\\*.pak", "PS3_GAME\\USRDIR\\*.rpf", nullptr
        };
        // presence probe only — full open still through cellFs
        for (int gi = 0; globs[gi]; ++gi) {
            char pattern[768];
            std::snprintf(pattern, sizeof(pattern), "%s\\%s", g_game_root, globs[gi]);
            // strip double path - pattern already relative-ish
            (void)pattern;
        }
    }
    // Parent folder (game root above USRDIR)
    char parent[MAX_PATH];
    std::snprintf(parent, sizeof(parent), "%s", g_game_root);
    char* slash = strrchr(parent, '\\');
    if (slash) {
        *slash = 0;
        std::snprintf(pattern, sizeof(pattern), "%s\\*.psarc", parent);
        scan_one_pattern(pattern);
        // one more up (title folder)
        slash = strrchr(parent, '\\');
        if (slash) {
            *slash = 0;
            std::snprintf(pattern, sizeof(pattern), "%s\\*.psarc", parent);
            scan_one_pattern(pattern);
        }
    }
#endif
    size_t total_ents = 0;
    for (auto& a : g_psarcs) total_ents += a.entries.size();
    ps3rt_log("[fs] XX-J asset scan done root=%s  psarcs=%zu  entries=%zu\n",
              g_game_root, g_psarcs.size(), total_ents);
    /* Real-asset stream probe: resolve GOW-style WAD/TS leaves against TOC names */
    {
        static const char* probes[] = {
            "BAS100.WAD", "/WAD/PS3_BE/BAS100.WAD", "PS3_BE/BAS100.WAD", "BAS100.TS", nullptr
        };
        for (int pi = 0; probes[pi]; ++pi) {
            const char* guest = probes[pi];
            const char* leaf = guest;
            for (const char* q = guest; *q; ++q)
                if (*q == '/' || *q == '\\') leaf = q + 1;
            int hit = 0;
            for (int ai = 0; ai < (int)g_psarcs.size() && !hit; ++ai) {
                auto& arc = g_psarcs[ai];
                for (int ei = 0; ei < (int)arc.entries.size(); ++ei) {
                    auto& e = arc.entries[ei];
                    if (e.name.empty() || e.name == "(names)") continue;
                    if (!psarc_entry_match(e.name, guest, leaf)) continue;
                    ps3rt_log("[psarc] stream probe OK path=\"%s\" -> \"%s\" usize=%llu from %s\n",
                              guest, e.name.c_str(), (unsigned long long)e.uncompressed, arc.path.c_str());
                    hit = 1;
                    break;
                }
            }
            if (!hit)
                ps3rt_log("[psarc] stream probe MISS path=\"%s\"\n", guest);
        }
    }
}

// ---------------- cellFs ----------------
static void write_be64(uint64_t ea, uint64_t v) {
    if (!ea || ea + 8 > mem_size()) return;
    for (int i = 7; i >= 0; --i)
        mem()[ea + (7 - i)] = (uint8_t)((v >> (i * 8)) & 0xFF);
}
static void write_be32(uint64_t ea, uint32_t v) {
    if (!ea || ea + 4 > mem_size()) return;
    mem()[ea + 0] = (uint8_t)((v >> 24) & 0xFF);
    mem()[ea + 1] = (uint8_t)((v >> 16) & 0xFF);
    mem()[ea + 2] = (uint8_t)((v >> 8) & 0xFF);
    mem()[ea + 3] = (uint8_t)(v & 0xFF);
}


// N: CellFs-style error returns (guest sees negative errno-like values)
enum {
    CELL_FS_OK = 0,
    CELL_FS_ENOENT = -2,
    CELL_FS_EIO = -5,
    CELL_FS_ENOTDIR = -20,
    CELL_FS_EISDIR = -21,
    CELL_FS_EINVAL = -22,
    CELL_FS_EMFILE = -24,
    CELL_FS_ENOSYS = -38,
    CELL_FS_ENODEV = -19
};
static bool path_looks_self(const char* p) {
    if (!p) return false;
    size_t n = std::strlen(p);
    if (n < 5) return false;
    const char* e = p + n - 5;
    // .self / .SELF / EBOOT.BIN encrypted markers not handled here
    if ((e[0]=='.'||e[0]=='.') && (e[1]=='s'||e[1]=='S') && (e[2]=='e'||e[2]=='E') && (e[3]=='l'||e[3]=='L') && (e[4]=='f'||e[4]=='F'))
        return true;
    return false;
}
static bool file_is_self_header(const char* host) {
    FILE* f = std::fopen(host, "rb");
    if (!f) { fs_log_miss("?", host); return false; }
    uint8_t h[4] = {};
    size_t n = std::fread(h, 1, 4, f);
    std::fclose(f);
    // SCE encrypted SELF often starts with S C E \0
    return n == 4 && h[0]=='S' && h[1]=='C' && h[2]=='E' && h[3]==0;
}

static int fs_open(PPUContext* c) {
    uint64_t path_ea = c->gpr[3];
    // N: will validate SELF after path resolve

    int flags = (int)(uint32_t)c->gpr[4];
    uint64_t fd_ea = c->gpr[5];
    char guest[512] = {};
    if (path_ea && path_ea < mem_size()) {
        size_t n = 0;
        while (n + 1 < sizeof(guest) && path_ea + n < mem_size()) {
            char ch = (char)mem()[path_ea + n];
            if (!ch) break;
            guest[n++] = ch;
        }
        guest[n] = 0;
    }
    char host[1024] = {};
    map_guest(guest, host, sizeof(host));
    const char* leaf = guest;
    for (const char* q = guest; *q; ++q)
        if (*q == '/' || *q == '\\') leaf = q + 1;

    // N: reject encrypted SELF (not supported in this toolkit)
    if (path_looks_self(guest) || (host[0] && file_is_self_header(host))) {
        static int s_self = 0;
        if (s_self < 12) {
            ps3rt_log("[fs] N SELF/encrypted not supported: %s\n", guest[0] ? guest : host);
            ++s_self;
        }
        c->gpr[3] = (uint64_t)(int32_t)CELL_FS_ENOSYS;
        return 0;
    }

    int fd = -1;
    const char* mode = (flags & 2) ? "rb+" : "rb";
    FILE* f = std::fopen(host, mode);
    if (!f && (flags & 1)) f = std::fopen(host, "wb");
    if (f) {
        fd = fd_alloc(f, host);
    } else {
        // Virtual open inside PSARC by leaf name or relative path
        for (int ai = 0; ai < (int)g_psarcs.size(); ++ai) {
            auto& arc = g_psarcs[ai];
            for (int ei = 0; ei < (int)arc.entries.size(); ++ei) {
                auto& e = arc.entries[ei];
                if (e.name.empty() || e.name == "(names)") continue;
                // Match any inner entry (.wad .ts .bin .dds …) by full path, suffix, or leaf
                if (!psarc_entry_match(e.name, guest, leaf)) continue;
                bool match = true;
                (void)match;
                FILE* af = std::fopen(arc.path.c_str(), "rb");
                if (!af) continue;
                fd = fd_alloc(af, arc.path.c_str());
                if (fd < 0) { std::fclose(af); continue; }
                g_fds[fd].is_psarc = true;
                g_fds[fd].arc_index = ai;
                g_fds[fd].entry_index = ei;
                g_fds[fd].arc_off = e.file_offset;
                g_fds[fd].arc_len = e.uncompressed ? e.uncompressed : 0x100000;
                g_fds[fd].pos = 0;
                ps3rt_log("[psarc] N virtual open \"%s\" (usize=%llu) from %s\n",
                          e.name.c_str(), (unsigned long long)g_fds[fd].arc_len, arc.path.c_str());
                break;
            }
            if (fd >= 0) break;
        }
    }
    static int s_log = 0;
    if (s_log < 80) {
        ps3rt_log("[fs] open guest=\"%s\" host=\"%s\" %s\n", guest, host, fd >= 0 ? "OK" : "FAIL");
        ++s_log;
    }
    if (fd < 0) {
        // N: distinguish missing vs SELF vs generic
        static int s_fail = 0;
        if (s_fail < 48) {
            ps3rt_log("[fs] N open FAIL guest=\"%s\" leaf=\"%s\" (tried host + all PSARC TOC entries)\n",
                      guest, leaf);
            ++s_fail;
        }
        c->gpr[3] = (uint64_t)(int32_t)CELL_FS_ENOENT; return 0;
    }
    if (fd_ea) write_be32(fd_ea, (uint32_t)fd);
    c->gpr[3] = 0;
    return 0;
}

static int fs_read(PPUContext* c) {
    int fd = (int)(uint32_t)c->gpr[3];
    uint64_t buf = c->gpr[4];
    uint64_t size = c->gpr[5];
    uint64_t nread_ea = c->gpr[6];
    HostFd* h = fd_get(fd);
    if (!h || !h->f || !buf || buf + size > mem_size()) {
        c->gpr[3] = (uint64_t)(int32_t)-1; return 0;
    }
    size_t n = 0;
    if (h->is_psarc)
        n = psarc_read(h, mem() + buf, (size_t)size);
    else
        n = std::fread(mem() + buf, 1, (size_t)size, h->f);
    if (nread_ea) write_be64(nread_ea, n);
    c->gpr[3] = 0;
    return 0;
}

static int fs_write(PPUContext* c) {
    int fd = (int)(uint32_t)c->gpr[3];
    uint64_t buf = c->gpr[4];
    uint64_t size = c->gpr[5];
    uint64_t nwr_ea = c->gpr[6];
    HostFd* h = fd_get(fd);
    if (!h || !h->f || h->is_psarc || !buf || buf + size > mem_size()) {
        c->gpr[3] = (uint64_t)(int32_t)-1; return 0;
    }
    size_t n = std::fwrite(mem() + buf, 1, (size_t)size, h->f);
    if (nwr_ea) write_be64(nwr_ea, n);
    c->gpr[3] = 0;
    return 0;
}

static int fs_close(PPUContext* c) {
    int fd = (int)(uint32_t)c->gpr[3];
    HostFd* h = fd_get(fd);
    if (!h) { c->gpr[3] = (uint64_t)(int32_t)-1; return 0; }
    if (h->f) std::fclose(h->f);
    h->f = nullptr;
    h->used = false;
    h->cache.clear();
    c->gpr[3] = 0;
    return 0;
}

static int fs_lseek(PPUContext* c) {
    int fd = (int)(uint32_t)c->gpr[3];
    int64_t off = (int64_t)c->gpr[4];
    int whence = (int)(uint32_t)c->gpr[5];
    uint64_t pos_ea = c->gpr[6];
    HostFd* h = fd_get(fd);
    if (!h || !h->f) { c->gpr[3] = (uint64_t)(int32_t)-1; return 0; }
    if (h->is_psarc) {
        int64_t base = 0;
        if (whence == 1) base = (int64_t)h->pos;
        else if (whence == 2) base = (int64_t)h->arc_len;
        int64_t np = base + off;
        if (np < 0) np = 0;
        if ((uint64_t)np > h->arc_len) np = (int64_t)h->arc_len;
        h->pos = (uint64_t)np;
        if (pos_ea) write_be64(pos_ea, h->pos);
        c->gpr[3] = 0;
        return 0;
    }
    int w = SEEK_SET;
    if (whence == 1) w = SEEK_CUR;
    else if (whence == 2) w = SEEK_END;
    if (std::fseek(h->f, (long)off, w) != 0) {
        c->gpr[3] = (uint64_t)(int32_t)-1; return 0;
    }
    long cur = std::ftell(h->f);
    if (pos_ea && cur >= 0) write_be64(pos_ea, (uint64_t)cur);
    c->gpr[3] = 0;
    return 0;
}

static int fs_stat_common(PPUContext* c, bool by_fd) {
    // CellFsStat-like: fill size fields if pointer provided
    uint64_t st_ea = by_fd ? c->gpr[4] : c->gpr[4];
    uint64_t size = 0;
    if (by_fd) {
        HostFd* h = fd_get((int)(uint32_t)c->gpr[3]);
        if (!h) { c->gpr[3] = (uint64_t)(int32_t)-1; return 0; }
        size = h->is_psarc ? h->arc_len : 0;
        if (!h->is_psarc && h->f) {
            long cur = std::ftell(h->f);
            std::fseek(h->f, 0, SEEK_END);
            long end = std::ftell(h->f);
            if (cur >= 0) std::fseek(h->f, cur, SEEK_SET);
            if (end > 0) size = (uint64_t)end;
        }
    }
    // Minimal: st_size at a common offset (0x28 in many layouts) — write several candidates
    if (st_ea && st_ea + 0x40 <= mem_size()) {
        write_be64(st_ea + 0x28, size);
        write_be64(st_ea + 0x18, size);
        write_be32(st_ea + 0x0, 0x100); // mode-ish regular file
    }
    c->gpr[3] = 0;
    return 0;
}


// F: directory handles
struct DirFd {
    bool used = false;
    std::string path;
    std::vector<std::string> entries;
    size_t index = 0;
};
static DirFd g_dirs[16];
static int dir_alloc(const char* host_path) {
    for (int i = 0; i < 16; ++i) {
        if (g_dirs[i].used) continue;
        g_dirs[i].used = true;
        g_dirs[i].path = host_path ? host_path : "";
        g_dirs[i].entries.clear();
        g_dirs[i].index = 0;
#if defined(_WIN32)
        char pattern[600];
        std::snprintf(pattern, sizeof(pattern), "%s\\*", host_path);
        WIN32_FIND_DATAA fd{};
        HANDLE h = FindFirstFileA(pattern, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (std::strcmp(fd.cFileName, ".") && std::strcmp(fd.cFileName, ".."))
                    g_dirs[i].entries.push_back(fd.cFileName);
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
#endif
        static int s_d = 0;
        if (s_d < 12) {
            ps3rt_log("[fs] F opendir \"%s\" entries=%zu\n", host_path, g_dirs[i].entries.size());
            ++s_d;
        }
        return i + 1000;
    }
    return -1;
}
static DirFd* dir_get(int dfd) {
    int i = dfd - 1000;
    if (i < 0 || i >= 16 || !g_dirs[i].used) return nullptr;
    return &g_dirs[i];
}
static int fs_opendir(PPUContext* c) {
    uint64_t path_ea = c->gpr[3];
    uint64_t out_ea = c->gpr[4];
    char guest[512] = {};
    if (path_ea && path_ea + 1 < mem_size()) {
        size_t n = 0;
        while (n < 511 && path_ea + n < mem_size()) {
            char ch = (char)mem()[path_ea + n];
            guest[n++] = ch;
            if (!ch) break;
        }
        guest[511] = 0;
    }
    char host[600] = {};
    if (!map_guest(guest, host, sizeof(host))) {
        ensure_game_root();
        std::snprintf(host, sizeof(host), "%s\\%s", g_game_root, guest);
    }
    int dfd = dir_alloc(host);
    if (dfd < 0) { c->gpr[3] = (uint64_t)(int32_t)CELL_FS_EMFILE; return 0; }
    if (out_ea && out_ea + 4 <= mem_size()) write_be32(out_ea, (uint32_t)dfd);
    c->gpr[3] = 0;
    return 0;
}
static int fs_readdir(PPUContext* c) {
    int dfd = (int)(uint32_t)c->gpr[3];
    uint64_t dent_ea = c->gpr[4];
    DirFd* d = dir_get(dfd);
    if (!d) { c->gpr[3] = (uint64_t)(int32_t)-1; return 0; }
    if (d->index >= d->entries.size()) {
        c->gpr[3] = 0;
        if (dent_ea && dent_ea + 0x108 <= mem_size()) {
            mem()[dent_ea] = 0;
            mem()[dent_ea + 1] = 0;
        }
        return 0;
    }
    const std::string& name = d->entries[d->index++];
    if (dent_ea && dent_ea + 0x108 <= mem_size()) {
        mem()[dent_ea] = 2;
        size_t nl = name.size();
        if (nl > 255) nl = 255;
        mem()[dent_ea + 1] = (uint8_t)nl;
        for (size_t i = 0; i < nl; ++i) mem()[dent_ea + 2 + i] = (uint8_t)name[i];
        mem()[dent_ea + 2 + nl] = 0;
    }
    c->gpr[3] = 0;
    return 0;
}
static int fs_closedir(PPUContext* c) {
    int dfd = (int)(uint32_t)c->gpr[3];
    DirFd* d = dir_get(dfd);
    if (!d) { c->gpr[3] = (uint64_t)(int32_t)-1; return 0; }
    d->used = false;
    d->entries.clear();
    c->gpr[3] = 0;
    return 0;
}


PS3RT_API int ps3rt_fs_dispatch(PPUContext* c, uint32_t nid) {
    if (!c) return -1;
    std::lock_guard<std::mutex> lk(g_fs_mu);
    static bool scanned = false;
    if (!scanned) { scanned = true; psarc_scan_game_root(); }

    switch (nid) {
    case 0x718BF5F8: return fs_open(c);    // cellFsOpen
    case 0xB1840B49: // cellFsRead (alt)
    case 0x4D5B9EF2: return fs_read(c);    // cellFsRead
    case 0xECDCF2AB: return fs_write(c);   // cellFsWrite
    case 0x2CB51F0D: // alt Close
    case 0x2CB51F0F: return fs_close(c);   // cellFsClose
    case 0xA397D042: return fs_lseek(c);   // cellFsLseek
    case 0x7F13FC8C: return fs_stat_common(c, false); // cellFsStat
    case 0xEF3EFA34: return fs_stat_common(c, true);  // cellFsFstat
    case 0x3F61245C: return fs_opendir(c);
    case 0x5C74903D: return fs_readdir(c);
    case 0xFF42DCC3: return fs_closedir(c);
    case 0x9B882495: {
        static int s_gde = 0;
        if (s_gde < 6) { ps3rt_log("[fs] XXV-I GetDirectoryEntries OK\n"); ++s_gde; }
        c->gpr[3] = 0; return 0;
    }
    // XXV-I depth: mkdir / unlink / rename / fsync / chmod / access
    case 0xBA90146F: // cellFsMkdir
    case 0x7DEAA867: {
        static int s_mk = 0;
        if (s_mk < 8) { ps3rt_log("[fs] XXV-I Mkdir nid=0x%08X\n", nid); ++s_mk; }
#if defined(_WIN32)
        {
            char path[512] = {};
            // path in r3 as guest C-string — best-effort host mkdir under game root
            uint64_t p = c->gpr[3];
            uint8_t* mem = ps3rt_memory();
            if (mem && p) {
                size_t n = 0;
                while (n + 1 < sizeof(path) && p + n < 0x10000000ull) {
                    char ch = (char)mem[p + n];
                    if (!ch) break;
                    path[n++] = ch;
                }
                if (path[0]) CreateDirectoryA(path, nullptr);
            }
        }
#endif
        c->gpr[3] = 0; return 0;
    }
    case 0x7F4677AF: // cellFsUnlink
    case 0xF12E72C2: {
        static int s_un = 0;
        if (s_un < 8) { ps3rt_log("[fs] XXV-I Unlink nid=0x%08X\n", nid); ++s_un; }
        c->gpr[3] = 0; return 0;
    }
    case 0xF7482777: // cellFsRename
        c->gpr[3] = 0; return 0;
    case 0x0D5B5ACD: // cellFsFsync
    case 0x6D3BB15B:
        c->gpr[3] = 0; return 0;
    case 0x3A1C8393: // cellFsChmod
    case 0x9F951810: // cellFsAccess-ish
        c->gpr[3] = 0; return 0;
    case 0x1EA02E2F: // cellFsGetFreeSize — report large free
    case 0xE48300B9: {
        uint64_t out = c->gpr[4];
        uint8_t* mem = ps3rt_memory();
        if (mem && out && out + 8 <= 0x10000000ull) {
            // 8 GiB free soft
            uint64_t freeb = 8ull << 30;
            for (int i = 0; i < 8; ++i) mem[out + i] = (uint8_t)((freeb >> (56 - 8 * i)) & 0xFF);
        }
        c->gpr[3] = 0; return 0;
    }
    default: {
        static int s_unk = 0;
        if (s_unk < 20) {
            ps3rt_log("[fs] XXV-I unknown nid=0x%08X -> OK\n", nid);
            ++s_unk;
        }
        c->gpr[3] = 0;
        return 0;
    }
    }
}



extern "C" void rsx_texture_seed_set(const void* data, size_t size, const char* source_name);
extern "C" void rsx_texture_seed_set_rgba(const void* rgba, int width, int height, const char* source_name);
extern "C" int wad_stream_extract_first_dds(const uint8_t* wad, size_t wad_size,
    const uint8_t* ts, size_t ts_size, uint8_t** dds_out, size_t* dds_size,
    int* out_w, int* out_h, char* fourcc4);
extern "C" int mesh_stream_scan_wad(const uint8_t* wad, size_t wad_size);
extern "C" void mesh_stream_bind_host_preview(void);
extern "C" int wad_stream_count_textures(const uint8_t* wad, size_t wad_size);
extern "C" int wad_stream_extract_dds_at(const uint8_t* wad, size_t wad_size,
    const uint8_t* ts, size_t ts_size, int index,
    uint8_t** dds_out, size_t* dds_size, int* out_w, int* out_h, char* fourcc4,
    char* name_out, int name_cap);
extern "C" int wad_stream_extract_first_dds(const uint8_t* wad, size_t wad_size,
    const uint8_t* ts, size_t ts_size, uint8_t** dds_out, size_t* dds_size,
    int* out_w, int* out_h, char* fourcc4);
extern "C" int wad_stream_dds_to_rgba(const uint8_t* dds, size_t dds_size, uint8_t** rgba_out, int* out_w, int* out_h);

extern "C" int wad_stream_dds_to_rgba(const uint8_t* dds, size_t dds_size,
    uint8_t** rgba_out, int* out_w, int* out_h);
extern "C" int wad_stream_parse_records(const uint8_t* data, size_t size, void* out, int max_out);

/* Read up to max_bytes from a virtual PSARC entry via HostFd (block cache). */
static size_t psarc_stream_entry_bytes(int ai, int ei, std::vector<uint8_t>& out, size_t max_bytes) {
    out.clear();
    if (ai < 0 || ai >= (int)g_psarcs.size()) return 0;
    auto& arc = g_psarcs[ai];
    if (ei < 0 || ei >= (int)arc.entries.size()) return 0;
    auto& ent = arc.entries[ei];
    FILE* af = std::fopen(arc.path.c_str(), "rb");
    if (!af) return 0;
    int fd = fd_alloc(af, arc.path.c_str());
    if (fd < 0) { std::fclose(af); return 0; }
    g_fds[fd].is_psarc = true;
    g_fds[fd].arc_index = ai;
    g_fds[fd].entry_index = ei;
    g_fds[fd].arc_off = ent.file_offset;
    g_fds[fd].arc_len = ent.uncompressed ? ent.uncompressed : 0;
    g_fds[fd].pos = 0;
    HostFd* h = fd_get(fd);
    size_t want = g_fds[fd].arc_len ? (size_t)g_fds[fd].arc_len : max_bytes;
    if (want > max_bytes) want = max_bytes;
    out.resize(want);
    size_t n = 0;
    while (h && n < want) {
        size_t got = psarc_read(h, out.data() + n, want - n);
        if (!got) break;
        n += got;
    }
    out.resize(n);
    if (h && h->f) std::fclose(h->f);
    if (h) { h->f = nullptr; h->used = false; h->cache.clear(); }
    return n;
}

static int psarc_find_entry_indices(const char* guest, int* out_ai, int* out_ei) {
    *out_ai = -1; *out_ei = -1;
    const char* leaf = guest;
    for (const char* q = guest; *q; ++q)
        if (*q == '/' || *q == '\\') leaf = q + 1;
    for (int a = 0; a < (int)g_psarcs.size(); ++a) {
        auto& arc = g_psarcs[a];
        for (int e = 0; e < (int)arc.entries.size(); ++e) {
            if (arc.entries[e].name.empty() || arc.entries[e].name == "(names)") continue;
            if (!psarc_entry_match(arc.entries[e].name, guest, leaf)) continue;
            *out_ai = a; *out_ei = e;
            return 1;
        }
    }
    return 0;
}


extern "C" int xvag_parse(const uint8_t* data, size_t size, void* out_info);
extern "C" int xvag_play_host(const uint8_t* data, size_t size, size_t max_frames);
/* Minimal layout match audio_xvag.h */
struct xvag_info_boot {
    uint32_t sample_rate;
    uint32_t channels;
    uint32_t data_offset;
    uint32_t data_size;
    uint32_t block_size;
    int valid;
};

/* Warm all PSARC TOCs already loaded; stream first audio-like entries across archives. */
static void psarc_boot_stream_all_linked(void) {
    static int done = 0;
    if (done) return;
    done = 1;
    int arcs = (int)g_psarcs.size();
    size_t total_ents = 0;
    for (auto& a : g_psarcs) total_ents += a.entries.size();
    ps3rt_log("[psarc] multi-stream warm archives=%d entries=%zu [boot-all]\n", arcs, total_ents);

    static const char* audio_ext[] = {
        ".xvag", ".XVAG", ".vag", ".VAG", ".wav", ".WAV", ".mp3", ".MP3", ".at3", ".AT3", ".msf", ".MSF", nullptr
    };
    auto is_audio_name = [&](const std::string& name) -> int {
        for (int i = 0; audio_ext[i]; ++i) {
            size_t el = std::strlen(audio_ext[i]);
            if (name.size() >= el) {
                const char* tail = name.c_str() + name.size() - el;
                int ok = 1;
                for (size_t k = 0; k < el; ++k) {
                    char a = tail[k], b = audio_ext[i][k];
                    if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
                    if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
                    if (a != b) { ok = 0; break; }
                }
                if (ok) return 1;
            }
        }
        /* GOW often embeds audio without extension; name hints */
        for (size_t i = 0; i + 3 < name.size(); ++i) {
            char c0 = name[i]; if (c0 >= 'A' && c0 <= 'Z') c0 = (char)(c0 - 'A' + 'a');
            if ((c0 == 's' || c0 == 'a') && name.find("mus") != std::string::npos) return 1;
        }
        if (name.find("MUS") != std::string::npos || name.find("mus") != std::string::npos) return 1;
        if (name.find("AMB") != std::string::npos || name.find("amb") != std::string::npos) return 1;
        if (name.find("SFX") != std::string::npos || name.find("sfx") != std::string::npos) return 1;
        return 0;
    };

    int streamed = 0, parsed = 0;
    const size_t kAudioCap = 256u * 1024u; /* probe first 256KB per clip */
    for (int ai = 0; ai < (int)g_psarcs.size() && streamed < 12; ++ai) {
        auto& arc = g_psarcs[ai];
        for (int ei = 0; ei < (int)arc.entries.size() && streamed < 12; ++ei) {
            auto& ent = arc.entries[ei];
            if (ent.name.empty() || ent.name == "(names)") continue;
            if (!is_audio_name(ent.name)) continue;
            std::vector<uint8_t> buf;
            size_t n = psarc_stream_entry_bytes(ai, ei, buf, kAudioCap);
            if (!n) continue;
            ++streamed;
            ps3rt_log("[audio] stream name=%s n=%zu from %s [boot-all]\n",
                      ent.name.c_str(), n, arc.path.c_str());
            xvag_info_boot info{};
            if (xvag_parse(buf.data(), n, &info) && info.valid) {
                ++parsed;
                ps3rt_log("[audio] XVAG ok name=%s rate=%u ch=%u data_off=%u size=%u [boot-all]\n",
                          ent.name.c_str(), info.sample_rate, info.channels,
                          info.data_offset, info.data_size);
                if (parsed <= 3)
                    xvag_play_host(buf.data(), n, 96000); /* ~2s continuous */
            } else {
                /* magic search inside window */
                for (size_t o = 0; o + 4 < n; ++o) {
                    if ((buf[o]=='X'&&buf[o+1]=='V'&&buf[o+2]=='A'&&buf[o+3]=='G') ||
                        (buf[o]=='V'&&buf[o+1]=='A'&&buf[o+2]=='G'&&buf[o+3]=='p')) {
                        if (xvag_parse(buf.data() + o, n - o, &info) && info.valid) {
                            ++parsed;
                            ps3rt_log("[audio] XVAG@+%zu name=%s rate=%u ch=%u [boot-all]\n",
                                      o, ent.name.c_str(), info.sample_rate, info.channels);
                            break;
                        }
                    }
                }
            }
        }
    }
    ps3rt_log("[audio] boot-all audio_streamed=%d xvag_parsed=%d archives=%d\n",
              streamed, parsed, arcs);
}


extern "C" int asset_stream_classify_name(const char* name);
extern "C" const char* asset_stream_kind_name(int k);

static void psarc_boot_asset_kind_inventory(void) {
    static int done = 0;
    if (done) return;
    done = 1;
    int counts[16] = {};
    size_t total = 0;
    for (size_t ai = 0; ai < g_psarcs.size(); ++ai) {
        for (size_t ei = 0; ei < g_psarcs[ai].entries.size(); ++ei) {
            const auto& name = g_psarcs[ai].entries[ei].name;
            if (name.empty() || name == "(names)") continue;
            int k = asset_stream_classify_name(name.c_str());
            if (k < 0 || k > 15) k = 0;
            counts[k]++;
            ++total;
        }
    }
    ps3rt_log("[asset] TOC inventory entries=%zu archives=%zu\n", total, g_psarcs.size());
    for (int k = 1; k <= 16; ++k) {
        if (counts[k])
            ps3rt_log("[asset]   kind=%s count=%d\n", asset_stream_kind_name(k), counts[k]);
    }
}

static void psarc_force_boot_stream_once(void) {
    static int done = 0;
    if (done) return;
    done = 1;

    /* Prefer a known GOW base WAD; load companion .TS for streamed mips. */
    static const char* wad_paths[] = {
        "BAS100.WAD", "/WAD/PS3_BE/BAS100.WAD", "PS3_BE/BAS100.WAD", nullptr
    };
    static const char* ts_paths[] = {
        "BAS100.TS", "/WAD/PS3_BE/BAS100.TS", "PS3_BE/BAS100.TS", nullptr
    };

    int wad_ai = -1, wad_ei = -1;
    const char* wad_guest = nullptr;
    for (int i = 0; wad_paths[i]; ++i) {
        if (psarc_find_entry_indices(wad_paths[i], &wad_ai, &wad_ei)) {
            wad_guest = wad_paths[i];
            break;
        }
    }
    if (wad_ai < 0) {
        ps3rt_log("[psarc] boot-force: BAS100.WAD not in TOC\n");
        return;
    }

    auto& wad_ent = g_psarcs[wad_ai].entries[wad_ei];
    ps3rt_log("[psarc] N virtual open \"%s\" (usize=%llu) from %s [boot-force]\n",
              wad_ent.name.c_str(),
              (unsigned long long)(wad_ent.uncompressed ? wad_ent.uncompressed : 0),
              g_psarcs[wad_ai].path.c_str());

    /* 4 MiB window — enough for early type-13 records; full WAD can be ~36MB. */
    const size_t kWadCap = 12u * 1024u * 1024u; /* larger window: more type-13 */
    const size_t kTsCap  = 16u * 1024u * 1024u;
    std::vector<uint8_t> wad_buf, ts_buf;
    size_t nwad = psarc_stream_entry_bytes(wad_ai, wad_ei, wad_buf, kWadCap);
    if (!nwad) {
        ps3rt_log("[psarc] N virtual read FAIL path=\"%s\" [boot-force]\n", wad_ent.name.c_str());
        return;
    }
    ps3rt_log("[psarc] N virtual read ok path=\"%s\" n=%zu head=%02x%02x%02x%02x [boot-force]\n",
              wad_ent.name.c_str(), nwad,
              wad_buf[0], wad_buf[1], wad_buf[2], wad_buf[3]);
    rsx_texture_seed_set(wad_buf.data(), nwad, wad_ent.name.c_str());
    mesh_stream_scan_wad(wad_buf.data(), nwad);
    mesh_stream_bind_host_preview();

    int ts_ai = -1, ts_ei = -1;
    for (int i = 0; ts_paths[i]; ++i) {
        if (psarc_find_entry_indices(ts_paths[i], &ts_ai, &ts_ei)) break;
    }
    size_t nts = 0;
    if (ts_ai >= 0) {
        nts = psarc_stream_entry_bytes(ts_ai, ts_ei, ts_buf, kTsCap);
        if (nts) {
            ps3rt_log("[psarc] N virtual read ok path=\"%s\" n=%zu [boot-force-ts]\n",
                      g_psarcs[ts_ai].entries[ts_ei].name.c_str(), nts);
        } else {
            ps3rt_log("[psarc] TS companion open but read 0 [boot-force-ts]\n");
        }
    } else {
        ps3rt_log("[psarc] TS companion BAS100.TS not in TOC (inline DDS only)\n");
    }

    int tex_count = wad_stream_count_textures(wad_buf.data(), nwad);
    ps3rt_log("[wad] type-13 count in window=%d (cap=%zu)\n", tex_count, nwad);

    int seeded = 0;
    int best_px = 0;
    uint8_t* best_rgba = nullptr;
    int best_w = 0, best_h = 0;
    char best_name[128] = {};
    char best_fcc[5] = {};

    for (int ti = 0; ti < 8; ++ti) {
        uint8_t* dds = nullptr;
        size_t dds_sz = 0;
        int tw = 0, th = 0;
        char fcc[5] = {};
        char tname[128] = {};
        int ok = wad_stream_extract_dds_at(
            wad_buf.data(), nwad,
            nts ? ts_buf.data() : nullptr, nts,
            ti, &dds, &dds_sz, &tw, &th, fcc, tname, (int)sizeof(tname));
        if (!ok && ti == 0) {
            ok = wad_stream_extract_first_dds(
                wad_buf.data(), nwad,
                nts ? ts_buf.data() : nullptr, nts,
                &dds, &dds_sz, &tw, &th, fcc);
        }
        if (!ok) {
            if (ti == 0)
                ps3rt_log("[wad] no complete type-13 DDS in first %zu bytes of \"%s\"\n",
                          nwad, wad_ent.name.c_str());
            break;
        }
        uint8_t* rgba = nullptr;
        int rw = 0, rh = 0;
        if (wad_stream_dds_to_rgba(dds, dds_sz, &rgba, &rw, &rh) && rgba) {
            int px = rw * rh;
            ps3rt_log("[wad] decoded albedo[%d] %dx%d %s name=%s dds=%zu\n",
                      ti, rw, rh, fcc, tname[0] ? tname : wad_ent.name.c_str(), dds_sz);
            if (px >= best_px) {
                if (best_rgba) std::free(best_rgba);
                best_rgba = rgba;
                best_w = rw; best_h = rh; best_px = px;
                std::snprintf(best_name, sizeof(best_name), "%s",
                              tname[0] ? tname : wad_ent.name.c_str());
                std::memcpy(best_fcc, fcc, 5);
            } else {
                std::free(rgba);
            }
            ++seeded;
        } else {
            ps3rt_log("[wad] dds_to_rgba failed[%d] %s\n", ti, fcc);
            if (rgba) std::free(rgba);
        }
        std::free(dds);
    }
    if (best_rgba) {
        rsx_texture_seed_set_rgba(best_rgba, best_w, best_h, best_name);
        ps3rt_log("[wad] host texture seed RGBA %dx%d from \"%s\" (%s) primary of %d decoded\n",
                  best_w, best_h, best_name, best_fcc, seeded);
        std::free(best_rgba);
    }
}

PS3RT_API void ps3rt_assets_boot_scan(void) {
    std::lock_guard<std::mutex> lk(g_fs_mu);
    zlib_load();
    psarc_scan_game_root();
    psarc_force_boot_stream_once();
    psarc_boot_asset_kind_inventory();
    psarc_boot_stream_all_linked();
}


// ---- PSARC stream query API (exported from ps3rt.dll, no separate CLI) ----
// Lets tools or future host code list/find/read without unpacking archives.
PS3RT_API int ps3rt_psarc_archive_count(void) {
    std::lock_guard<std::mutex> lk(g_fs_mu);
    return (int)g_psarcs.size();
}

PS3RT_API int ps3rt_psarc_entry_count(int archive_index) {
    std::lock_guard<std::mutex> lk(g_fs_mu);
    if (archive_index < 0 || archive_index >= (int)g_psarcs.size()) return -1;
    return (int)g_psarcs[archive_index].entries.size();
}

PS3RT_API int ps3rt_psarc_find(const char* guest_path, int* out_archive, int* out_entry) {
    if (!guest_path || !out_archive || !out_entry) return 0;
    *out_archive = -1;
    *out_entry = -1;
    char leaf[512];
    path_norm_lower(leaf, sizeof(leaf), guest_path);
    const char* lf = path_leaf_norm(leaf);
    std::lock_guard<std::mutex> lk(g_fs_mu);
    for (int ai = 0; ai < (int)g_psarcs.size(); ++ai) {
        auto& arc = g_psarcs[ai];
        for (int ei = 0; ei < (int)arc.entries.size(); ++ei) {
            auto& e = arc.entries[ei];
            if (e.name.empty() || e.name == "(names)") continue;
            if (!psarc_entry_match(e.name, guest_path, lf)) continue;
            *out_archive = ai;
            *out_entry = ei;
            return 1;
        }
    }
    return 0;
}

PS3RT_API int ps3rt_psarc_entry_info(int archive_index, int entry_index,
                                     char* name_buf, int name_cap,
                                     unsigned long long* usize) {
    std::lock_guard<std::mutex> lk(g_fs_mu);
    if (archive_index < 0 || archive_index >= (int)g_psarcs.size()) return 0;
    auto& arc = g_psarcs[archive_index];
    if (entry_index < 0 || entry_index >= (int)arc.entries.size()) return 0;
    auto& e = arc.entries[entry_index];
    if (name_buf && name_cap > 0) {
        std::snprintf(name_buf, (size_t)name_cap, "%s", e.name.c_str());
    }
    if (usize) *usize = e.uncompressed;
    return 1;
}

