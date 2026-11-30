// Optional host CLI for psarc_stream (list / probe / stream-one).
// Build: cl /EHsc /std:c++17 psarc_stream.cpp psarc_stream_cli.cpp
//    or add to CMake as a small tool target.
// Does not unpack whole archives — only lists and can stream one entry to a file
// when explicitly asked (-o).
#include "psarc_stream.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static void usage(const char* argv0) {
    std::printf("Usage:\n");
    std::printf("  %s <archive.psarc>              list entries\n", argv0);
    std::printf("  %s <archive.psarc> <path>       probe one entry (size)\n", argv0);
    std::printf("  %s <archive.psarc> <path> -o F  stream that entry to file F\n", argv0);
}

int main(int argc, char** argv) {
    if (argc < 2) {
        usage(argv[0]);
        return 1;
    }
    const char* arc_path = argv[1];
    const char* want = argc >= 3 ? argv[2] : nullptr;
    const char* out_path = nullptr;
    for (int i = 3; i < argc; ++i) {
        if (std::strcmp(argv[i], "-o") == 0 && i + 1 < argc)
            out_path = argv[++i];
    }

    ppsx33::psarc::Handle* h = ppsx33::psarc::open(arc_path);
    if (!h) {
        std::fprintf(stderr, "Failed to open PSARC: %s\n", arc_path);
        return 2;
    }

    ppsx33::psarc::ArchiveInfo ai{};
    ppsx33::psarc::info(h, &ai);
    std::printf("PSARC %s\n  version=%u.%u compression=%s block=%u entries=%u zlib=%d\n",
                ai.path.c_str(),
                (ai.version >> 16) & 0xffff, ai.version & 0xffff,
                ai.compression.c_str(), ai.block_size,
                ppsx33::psarc::entry_count(h),
                ai.zlib_available ? 1 : 0);

    if (!want) {
        const auto& names = ppsx33::psarc::list(h);
        for (size_t i = 0; i < names.size(); ++i) {
            ppsx33::psarc::Entry e{};
            if (ppsx33::psarc::entry_at(h, (uint32_t)i, &e))
                std::printf("  [%u] %s  (%llu bytes)\n",
                            e.index, e.name.c_str(),
                            (unsigned long long)e.uncompressed);
            else
                std::printf("  [%zu] %s\n", i, names[i].c_str());
        }
        ppsx33::psarc::close(h);
        return 0;
    }

    uint32_t idx = ppsx33::psarc::find(h, want);
    if (idx == UINT32_MAX) {
        std::fprintf(stderr, "Entry not found: %s\n", want);
        ppsx33::psarc::close(h);
        return 3;
    }
    ppsx33::psarc::Entry e{};
    ppsx33::psarc::entry_at(h, idx, &e);
    std::printf("Found [%u] %s  size=%llu offset=0x%llx blocks=%u\n",
                e.index, e.name.c_str(),
                (unsigned long long)e.uncompressed,
                (unsigned long long)e.data_offset,
                e.block_count);

    if (!out_path) {
        ppsx33::psarc::close(h);
        return 0;
    }

    std::vector<uint8_t> buf;
    if (!ppsx33::psarc::read_all(h, idx, buf)) {
        std::fprintf(stderr, "Stream read failed\n");
        ppsx33::psarc::close(h);
        return 4;
    }
    FILE* out = std::fopen(out_path, "wb");
    if (!out) {
        std::fprintf(stderr, "Cannot write %s\n", out_path);
        ppsx33::psarc::close(h);
        return 5;
    }
    std::fwrite(buf.data(), 1, buf.size(), out);
    std::fclose(out);
    std::printf("Streamed %zu bytes -> %s\n", buf.size(), out_path);
    ppsx33::psarc::close(h);
    return 0;
}
