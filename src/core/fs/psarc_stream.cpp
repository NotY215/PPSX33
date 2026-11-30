// Streaming PSARC reader — C++ port of the offline extractor logic.
// No disk extract: TOC + block table stay in memory; entry data is read and
// inflated on demand for cellFs / host tooling.
#include "psarc_stream.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cctype>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace ppsx33 {
namespace psarc {
namespace {

constexpr uint32_t kHeaderSize = 0x20;
constexpr uint32_t kDefaultEntrySize = 30;
constexpr uint32_t kMaxFiles = 2'000'000;
constexpr uint32_t kMaxBlockSize = 16u * 1024u * 1024u;

static uint32_t be32(const uint8_t* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) |
           (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}
static uint64_t be40(const uint8_t* p) {
    return (uint64_t(p[0]) << 32) | (uint64_t(p[1]) << 24) |
           (uint64_t(p[2]) << 16) | (uint64_t(p[3]) << 8) | uint64_t(p[4]);
}

// --- optional dynamic zlib (same approach as assets.cpp) ---
#if defined(_WIN32)
struct ZStreamMin {
    const uint8_t* next_in;
    unsigned avail_in;
    unsigned long total_in;
    uint8_t* next_out;
    unsigned avail_out;
    unsigned long total_out;
    void* msg;
    void* state;
    void* zalloc;
    void* zfree;
    void* opaque;
    int data_type;
    unsigned long adler;
    unsigned long reserved;
};
using InflateInit2Fn = int (*)(void*, int, const char*, int);
using InflateFnDll = int (*)(void*, int);
using InflateEndFn = int (*)(void*);

static HMODULE g_zlib = nullptr;
static InflateInit2Fn p_inflateInit2_ = nullptr;
static InflateFnDll p_inflate = nullptr;
static InflateEndFn p_inflateEnd = nullptr;
static int g_zlib_tried = 0;

static bool zlib_load() {
    if (g_zlib_tried) return p_inflate != nullptr;
    g_zlib_tried = 1;
    const char* names[] = {"zlib1.dll", "zlib.dll", "libzlib.dll", nullptr};
    for (int i = 0; names[i]; ++i) {
        g_zlib = LoadLibraryA(names[i]);
        if (!g_zlib) continue;
        p_inflateInit2_ = (InflateInit2Fn)GetProcAddress(g_zlib, "inflateInit2_");
        p_inflate = (InflateFnDll)GetProcAddress(g_zlib, "inflate");
        p_inflateEnd = (InflateEndFn)GetProcAddress(g_zlib, "inflateEnd");
        if (p_inflateInit2_ && p_inflate && p_inflateEnd) return true;
        FreeLibrary(g_zlib);
        g_zlib = nullptr;
        p_inflateInit2_ = nullptr;
        p_inflate = nullptr;
        p_inflateEnd = nullptr;
    }
    return false;
}

static bool zlib_inflate_block(const uint8_t* src, size_t src_len,
                               uint8_t* dst, size_t dst_cap, size_t* produced) {
    if (!produced) return false;
    *produced = 0;
    if (!zlib_load() || !src || !dst || dst_cap == 0) return false;
    ZStreamMin zs{};
    zs.next_in = src;
    zs.avail_in = (unsigned)src_len;
    zs.next_out = dst;
    zs.avail_out = (unsigned)dst_cap;
    // 15+32 = autodetect zlib/gzip header
    if (p_inflateInit2_(&zs, 15 + 32, "1.2.11", (int)sizeof(ZStreamMin)) != 0)
        return false;
    int rc = p_inflate(&zs, 4 /* Z_FINISH */);
    p_inflateEnd(&zs);
    if (rc != 1 /* Z_STREAM_END */ && rc != 0 /* Z_OK */) return false;
    *produced = (size_t)zs.total_out;
    return *produced > 0;
}
#else
static bool zlib_inflate_block(const uint8_t*, size_t, uint8_t*, size_t, size_t* produced) {
    if (produced) *produced = 0;
    return false;
}
static bool zlib_load() { return false; }
#endif

static InflateFn g_user_inflate = nullptr;

static bool do_inflate(const uint8_t* src, size_t src_len,
                       uint8_t* dst, size_t dst_cap, size_t* produced) {
    if (g_user_inflate)
        return g_user_inflate(src, src_len, dst, dst_cap, produced);
    return zlib_inflate_block(src, src_len, dst, dst_cap, produced);
}

// --- path matching (case / slash insensitive) ---
static void norm_lower(char* out, size_t cap, const char* in) {
    if (!out || cap == 0) return;
    size_t n = 0;
    for (const char* p = in ? in : ""; *p && n + 1 < cap; ++p) {
        char c = *p;
        if (c == '\\') c = '/';
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        out[n++] = c;
    }
    out[n] = 0;
}

static const char* leaf_of(const char* p) {
    const char* leaf = p ? p : "";
    for (const char* q = leaf; *q; ++q)
        if (*q == '/' || *q == '\\') leaf = q + 1;
    return leaf;
}

static bool path_match(const std::string& ename, const char* guest) {
    if (ename.empty() || !guest || !*guest) return false;
    char en[512], gn[512], ln[512];
    norm_lower(en, sizeof(en), ename.c_str());
    norm_lower(gn, sizeof(gn), guest);
    norm_lower(ln, sizeof(ln), leaf_of(guest));

    // strip leading /
    const char* e = en;
    while (*e == '/') ++e;
    const char* g = gn;
    while (*g == '/') ++g;

    if (std::strcmp(e, g) == 0) return true;
    if (ln[0] && std::strcmp(leaf_of(e), ln) == 0) return true;

    // suffix match
    size_t el = std::strlen(e), gl = std::strlen(g);
    if (gl > 0 && el >= gl && std::strcmp(e + (el - gl), g) == 0) return true;

    // GOW-style /WAD/PS3_BE/... vs guest without WAD
    if (std::strncmp(e, "wad/", 4) == 0) {
        const char* e2 = e + 4;
        if (std::strcmp(e2, g) == 0) return true;
        size_t e2l = std::strlen(e2);
        if (gl > 0 && e2l >= gl && std::strcmp(e2 + (e2l - gl), g) == 0) return true;
    }
    return false;
}

} // namespace

struct Handle {
    std::string path;
    FILE* file = nullptr;
    uint32_t version = 0;
    std::string compression;
    uint32_t block_size = 65536;
    uint32_t flags = 0;
    uint32_t toc_length = 0;
    uint64_t data_start = 0;
    std::vector<Entry> entries;          // includes manifest at [0] if present
    std::vector<uint16_t> block_sizes;   // stored size per block (0 = uncompressed full block)
    std::vector<std::string> names;      // file names only (no manifest slot)
    bool has_manifest = false;
};

void set_inflate(InflateFn fn) { g_user_inflate = fn; }

// Forward decls used during open() (manifest load)
static bool read_block(Handle* h, uint32_t block_index, uint64_t file_pos,
                       size_t expected_uncomp, uint8_t* dst, size_t* produced);
static bool read_all_abs(Handle* h, uint32_t abs_index, std::vector<uint8_t>& out, size_t max_bytes);

Handle* open(const char* path) {
    if (!path || !*path) return nullptr;
    FILE* f = std::fopen(path, "rb");
    if (!f) return nullptr;

    uint8_t hdr[kHeaderSize];
    if (std::fread(hdr, 1, kHeaderSize, f) != kHeaderSize) {
        std::fclose(f);
        return nullptr;
    }
    if (std::memcmp(hdr, "PSAR", 4) != 0) {
        std::fclose(f);
        return nullptr;
    }

    auto* h = new Handle();
    h->path = path;
    h->file = f;
    h->version = be32(hdr + 4);
    h->compression.assign(reinterpret_cast<const char*>(hdr + 8), 4);
    while (!h->compression.empty() && h->compression.back() == '\0')
        h->compression.pop_back();
    h->toc_length = be32(hdr + 12);
    uint32_t entry_size = be32(hdr + 16);
    uint32_t entry_count = be32(hdr + 20);
    h->block_size = be32(hdr + 24);
    h->flags = be32(hdr + 28);

    if (h->block_size == 0) h->block_size = 65536;
    if (h->toc_length < kHeaderSize || h->toc_length > 64u * 1024u * 1024u ||
        entry_size < kDefaultEntrySize || entry_count == 0 ||
        entry_count > kMaxFiles || h->block_size > kMaxBlockSize) {
        close(h);
        return nullptr;
    }

    // TOC bytes after the 32-byte header (file already consumed header)
    const uint32_t toc_payload = h->toc_length > kHeaderSize
                                     ? h->toc_length - kHeaderSize
                                     : 0;
    std::vector<uint8_t> toc(toc_payload);
    if (toc_payload) {
        if (std::fread(toc.data(), 1, toc_payload, f) != toc_payload) {
            close(h);
            return nullptr;
        }
    }
    h->data_start = h->toc_length;

    // Entries
    const size_t entry_bytes = (size_t)entry_count * (size_t)entry_size;
    if (entry_bytes > toc.size()) {
        close(h);
        return nullptr;
    }
    h->entries.reserve(entry_count);
    for (uint32_t i = 0; i < entry_count; ++i) {
        const uint8_t* e = toc.data() + (size_t)i * entry_size;
        Entry ent;
        ent.index = i;
        ent.first_block = be32(e + 16);
        ent.uncompressed = be40(e + 20);
        ent.data_offset = be40(e + 25);
        h->entries.push_back(std::move(ent));
    }

    // Block-size table (u16 BE) after entry rows
    const size_t table_off = entry_bytes;
    const size_t table_bytes = toc.size() > table_off ? toc.size() - table_off : 0;
    if (table_bytes % 2) {
        close(h);
        return nullptr;
    }
    h->block_sizes.resize(table_bytes / 2);
    for (size_t i = 0; i < h->block_sizes.size(); ++i) {
        const uint8_t* p = toc.data() + table_off + i * 2;
        h->block_sizes[i] = (uint16_t)((p[0] << 8) | p[1]);
    }

    for (auto& ent : h->entries) {
        if (ent.uncompressed == 0) {
            ent.block_count = 0;
            continue;
        }
        ent.block_count =
            (uint32_t)((ent.uncompressed + h->block_size - 1) / h->block_size);
        if (ent.block_count &&
            ent.first_block + ent.block_count > h->block_sizes.size()) {
            // tolerate; clamp later on read
        }
    }

    // Manifest = first entry when present
    if (!h->entries.empty() && h->entries[0].uncompressed > 0 &&
        h->entries[0].uncompressed < 16u * 1024u * 1024u) {
        std::vector<uint8_t> man;
        if (read_all_abs(h, 0, man, 16u * 1024u * 1024u) && !man.empty()) {
            h->has_manifest = true;
            // NUL or line delimited
            std::string text(reinterpret_cast<char*>(man.data()), man.size());
            for (char& c : text)
                if (c == '\0') c = '\n';
            std::vector<std::string> names;
            size_t start = 0;
            for (size_t i = 0; i <= text.size(); ++i) {
                if (i == text.size() || text[i] == '\n' || text[i] == '\r') {
                    if (i > start) {
                        std::string nm = text.substr(start, i - start);
                        // trim
                        while (!nm.empty() &&
                               (nm.back() == ' ' || nm.back() == '\t'))
                            nm.pop_back();
                        size_t a = 0;
                        while (a < nm.size() &&
                               (nm[a] == ' ' || nm[a] == '\t' || nm[a] == '\ufeff'))
                            ++a;
                        if (a) nm = nm.substr(a);
                        if (!nm.empty()) names.push_back(nm);
                    }
                    start = i + 1;
                }
            }
            // Assign names to entries[1..]
            for (size_t i = 0; i < names.size() && i + 1 < h->entries.size(); ++i) {
                h->entries[i + 1].name = names[i];
                h->names.push_back(names[i]);
            }
        }
    }

    // Fallback names
    for (size_t i = 0; i < h->entries.size(); ++i) {
        if (h->entries[i].name.empty()) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "file_%zu", i);
            h->entries[i].name = buf;
            if (!(h->has_manifest && i == 0))
                h->names.push_back(h->entries[i].name);
        }
    }

    return h;
}

void close(Handle* h) {
    if (!h) return;
    if (h->file) std::fclose(h->file);
    delete h;
}

bool info(const Handle* h, ArchiveInfo* out) {
    if (!h || !out) return false;
    out->path = h->path;
    out->version = h->version;
    out->compression = h->compression;
    out->block_size = h->block_size;
    out->flags = h->flags;
    out->toc_length = h->toc_length;
    out->data_start = h->data_start;
    out->zlib_available = zlib_load() || g_user_inflate != nullptr;
    return true;
}

uint32_t entry_count(const Handle* h) {
    if (!h) return 0;
    if (h->has_manifest && h->entries.size() > 0)
        return (uint32_t)(h->entries.size() - 1);
    return (uint32_t)h->entries.size();
}

bool entry_at(const Handle* h, uint32_t index, Entry* out) {
    if (!h || !out) return false;
    uint32_t real = h->has_manifest ? index + 1 : index;
    if (real >= h->entries.size()) return false;
    *out = h->entries[real];
    return true;
}

uint32_t find(const Handle* h, const char* guest_path) {
    if (!h || !guest_path) return UINT32_MAX;
    for (uint32_t i = 0; i < entry_count(h); ++i) {
        Entry e;
        if (!entry_at(h, i, &e)) continue;
        if (path_match(e.name, guest_path)) return i;
    }
    return UINT32_MAX;
}

const std::vector<std::string>& list(const Handle* h) {
    static const std::vector<std::string> empty;
    if (!h) return empty;
    return h->names;
}

// Read one compressed/stored block into dst_uncompressed.
static bool read_block(Handle* h, uint32_t block_index, uint64_t file_pos,
                       size_t expected_uncomp, uint8_t* dst, size_t* produced) {
    if (produced) *produced = 0;
    if (!h || !h->file || !dst || expected_uncomp == 0) return false;

    uint32_t stored = h->block_size;
    if (block_index < h->block_sizes.size()) {
        uint16_t z = h->block_sizes[block_index];
        if (z != 0) stored = z;
    }
    // stored==0 in table means full uncompressed block
    if (block_index < h->block_sizes.size() && h->block_sizes[block_index] == 0)
        stored = (uint32_t)expected_uncomp;

    std::vector<uint8_t> zbuf(stored);
    if (std::fseek(h->file, (long)file_pos, SEEK_SET) != 0) return false;
    size_t got = std::fread(zbuf.data(), 1, stored, h->file);
    if (got == 0) return false;

    bool want_inflate = (h->compression == "zlib" || h->compression == "slz2") &&
                        !(block_index < h->block_sizes.size() &&
                          h->block_sizes[block_index] == 0) &&
                        got != expected_uncomp;

    if (!want_inflate) {
        size_t n = got < expected_uncomp ? got : expected_uncomp;
        std::memcpy(dst, zbuf.data(), n);
        if (produced) *produced = n;
        return n > 0;
    }

    size_t prod = 0;
    if (!do_inflate(zbuf.data(), got, dst, expected_uncomp, &prod) || prod == 0) {
        // fallback: treat as stored
        size_t n = got < expected_uncomp ? got : expected_uncomp;
        std::memcpy(dst, zbuf.data(), n);
        if (produced) *produced = n;
        return n > 0;
    }
    if (produced) *produced = prod;
    return true;
}

size_t read(Handle* h, uint32_t entry_index, uint64_t offset, void* dst, size_t size) {
    if (!h || !dst || size == 0) return 0;
    Entry e;
    if (!entry_at(h, entry_index, &e)) return 0;
    if (e.uncompressed == 0 || offset >= e.uncompressed) return 0;

    const uint64_t want = std::min<uint64_t>(size, e.uncompressed - offset);
    uint8_t* out = static_cast<uint8_t*>(dst);
    size_t filled = 0;

    const uint32_t bs = h->block_size;
    uint32_t block_rel = (uint32_t)(offset / bs);
    uint32_t block_off = (uint32_t)(offset % bs);

    // Advance file cursor to the block that contains 'offset'
    uint64_t file_pos = e.data_offset ? e.data_offset : h->data_start;
    for (uint32_t i = 0; i < block_rel; ++i) {
        uint32_t bi = e.first_block + i;
        uint32_t stored = bs;
        if (bi < h->block_sizes.size()) {
            uint16_t z = h->block_sizes[bi];
            stored = (z == 0) ? bs : z;
        }
        file_pos += stored;
    }

    while (filled < want && block_rel < e.block_count) {
        uint32_t bi = e.first_block + block_rel;
        uint64_t logical_base = (uint64_t)block_rel * bs;
        size_t expected = (size_t)std::min<uint64_t>(
            bs, e.uncompressed > logical_base ? e.uncompressed - logical_base : 0);
        if (expected == 0) break;

        std::vector<uint8_t> block(expected);
        size_t produced = 0;
        if (!read_block(h, bi, file_pos, expected, block.data(), &produced))
            break;

        // advance file_pos for next block
        uint32_t stored = bs;
        if (bi < h->block_sizes.size()) {
            uint16_t z = h->block_sizes[bi];
            stored = (z == 0) ? (uint32_t)expected : z;
        }
        file_pos += stored;

        size_t from = block_rel == (uint32_t)(offset / bs) ? block_off : 0;
        if (from >= produced) {
            ++block_rel;
            block_off = 0;
            continue;
        }
        size_t n = std::min(produced - from, (size_t)(want - filled));
        std::memcpy(out + filled, block.data() + from, n);
        filled += n;
        ++block_rel;
        block_off = 0;
    }
    return filled;
}

// Read entire entry by absolute TOC index (0 = first TOC row, often manifest).
static bool read_all_abs(Handle* h, uint32_t abs_index, std::vector<uint8_t>& out, size_t max_bytes) {
    out.clear();
    if (!h || abs_index >= h->entries.size()) return false;
    const Entry& e = h->entries[abs_index];
    if (e.uncompressed == 0 || e.uncompressed > max_bytes) return false;
    out.resize((size_t)e.uncompressed);
    const uint32_t bs = h->block_size;
    uint64_t file_pos = e.data_offset ? e.data_offset : h->data_start;
    size_t filled = 0;
    for (uint32_t rel = 0; rel < e.block_count && filled < out.size(); ++rel) {
        uint32_t bi = e.first_block + rel;
        size_t expected = (size_t)std::min<uint64_t>(bs, out.size() - filled);
        size_t produced = 0;
        if (!read_block(h, bi, file_pos, expected, out.data() + filled, &produced))
            break;
        uint32_t stored = bs;
        if (bi < h->block_sizes.size()) {
            uint16_t z = h->block_sizes[bi];
            stored = (z == 0) ? (uint32_t)expected : z;
        }
        file_pos += stored;
        filled += produced;
        if (produced < expected) break;
    }
    if (filled < out.size()) out.resize(filled);
    return !out.empty();
}

bool read_all(Handle* h, uint32_t entry_index, std::vector<uint8_t>& out, size_t max_bytes) {
    if (!h) return false;
    uint32_t abs_index = h->has_manifest ? entry_index + 1 : entry_index;
    return read_all_abs(h, abs_index, out, max_bytes);
}

} // namespace psarc
} // namespace ppsx33
