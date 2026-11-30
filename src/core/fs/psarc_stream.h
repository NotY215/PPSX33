// PPSX33 streaming PSARC reader (C++).
// Format: PSARC 1.4 as used by God of War III and other PS3 titles.
// Design: open archive once, stream any entry by path/leaf without extracting
// the whole archive to disk. Suitable for cellFs virtual open + host tools.
//
// Based on the offline extractor logic (manifest, 30-byte TOC, block table,
// zlib/stored blocks) rewritten for in-memory streaming.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ppsx33 {
namespace psarc {

struct Entry {
    uint32_t index = 0;
    uint32_t first_block = 0;
    uint32_t block_count = 0;
    uint64_t uncompressed = 0;
    uint64_t data_offset = 0;   // absolute byte offset of first block payload
    std::string name;           // from manifest (may be empty until resolved)
};

struct ArchiveInfo {
    std::string path;
    uint32_t version = 0;
    std::string compression;    // "zlib", "lzma", or empty
    uint32_t block_size = 65536;
    uint32_t flags = 0;
    uint32_t toc_length = 0;
    uint64_t data_start = 0;
    bool zlib_available = false;
};

// Opaque handle to an open archive (TOC + block table held in memory).
struct Handle;

// Open archive at path. Loads header, TOC, block-size table, and manifest names.
// Returns nullptr on failure.
Handle* open(const char* path);

// Close and free.
void close(Handle* h);

// Archive summary (valid while handle is open).
bool info(const Handle* h, ArchiveInfo* out);

// Number of file entries (excludes the manifest entry itself when present).
uint32_t entry_count(const Handle* h);

// Get entry by index [0 .. entry_count). Returns false if out of range.
bool entry_at(const Handle* h, uint32_t index, Entry* out);

// Find first entry whose name matches path, leaf, or suffix (case/slash insensitive).
// Returns index or UINT32_MAX if not found.
uint32_t find(const Handle* h, const char* guest_path);

// Stream-read [offset, offset+size) of entry into dst.
// Returns bytes written, or 0 on error / EOF.
// offset is logical (uncompressed) offset inside the entry.
size_t read(Handle* h, uint32_t entry_index, uint64_t offset, void* dst, size_t size);

// Convenience: read entire entry into out (cleared first). Returns false on error.
// Rejects entries larger than max_bytes (default 256 MiB).
bool read_all(Handle* h, uint32_t entry_index, std::vector<uint8_t>& out,
              size_t max_bytes = 256u * 1024u * 1024u);

// List all entry names (manifest order). Empty names omitted or replaced with file_N.
const std::vector<std::string>& list(const Handle* h);

// Optional: set external inflate callback if host does not use the DLL loader.
// signature: inflate(src, src_len, dst, dst_cap, produced_out) -> true on success.
using InflateFn = bool (*)(const uint8_t* src, size_t src_len,
                           uint8_t* dst, size_t dst_cap, size_t* produced);
void set_inflate(InflateFn fn);

} // namespace psarc
} // namespace ppsx33
