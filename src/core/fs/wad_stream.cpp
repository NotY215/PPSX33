/* GOW WAD streaming parse (porter). Oracle: GOW3_WAD_Extractor type-13 / DDS. */
#include "wad_stream.h"
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <vector>

static uint16_t u16be(const uint8_t* p) {
    return (uint16_t)((p[0] << 8) | p[1]);
}
static uint32_t u32be(const uint8_t* p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
static uint32_t u32le(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint32_t align16(uint32_t v) { return (v + 15u) & ~15u; }

extern "C" void ps3rt_log(const char* fmt, ...);

int wad_stream_parse_records(const uint8_t* data, size_t size,
                             WadRecordView* out, int max_out) {
    if (!data || !out || max_out <= 0) return -1;
    size_t offset = 0;
    int n = 0;
    while (offset < size && n < max_out) {
        size_t remaining = size - offset;
        if (remaining < WAD_HEADER_SIZE) {
            int nonzero = 0;
            for (size_t i = 0; i < remaining; ++i)
                if (data[offset + i]) nonzero = 1;
            if (!nonzero) break;
            return n > 0 ? n : -1;
        }
        uint16_t block_type = u16be(data + offset);
        uint16_t raw_ft = u16be(data + offset + 2);
        uint32_t value = u32be(data + offset + 4);
        WadRecordView& r = out[n];
        std::memset(&r, 0, sizeof(r));
        r.index = (uint32_t)n;
        r.offset = (uint32_t)offset;
        r.block_type = block_type;
        r.file_type = (uint16_t)(raw_ft & 0x1FFF);
        r.payload_offset = (uint32_t)(offset + WAD_HEADER_SIZE);
        r.payload_size = (block_type == 0) ? 0u : value;
        for (int i = 0; i < 55; ++i) {
            char c = (char)data[offset + 8 + (size_t)i];
            if (!c) break;
            r.name[i] = c;
        }
        size_t payload_end = (size_t)r.payload_offset + (size_t)r.payload_size;
        if (payload_end > size) return n > 0 ? n : -1;
        size_t next = align16((uint32_t)payload_end);
        if (next > size) {
            if (payload_end == size) next = size;
            else return n > 0 ? n : -1;
        }
        ++n;
        offset = next;
    }
    return n;
}

static int dds_mip_size(int width, int height, const char* fourcc) {
    if (std::strncmp(fourcc, "DXT1", 4) == 0 || std::strncmp(fourcc, "ATI1", 4) == 0)
        return ((width + 3) / 4) * ((height + 3) / 4) * 8;
    if (std::strncmp(fourcc, "DXT2", 4) == 0 || std::strncmp(fourcc, "DXT3", 4) == 0 ||
        std::strncmp(fourcc, "DXT4", 4) == 0 || std::strncmp(fourcc, "DXT5", 4) == 0)
        return ((width + 3) / 4) * ((height + 3) / 4) * 16;
    return width * height * 4;
}

int wad_stream_extract_first_dds(const uint8_t* wad, size_t wad_size,
                                 const uint8_t* ts, size_t ts_size,
                                 uint8_t** dds_out, size_t* dds_size,
                                 int* out_w, int* out_h, char* fourcc4) {
    if (dds_out) *dds_out = nullptr;
    if (dds_size) *dds_size = 0;
    WadRecordView recs[256];
    int n = wad_stream_parse_records(wad, wad_size, recs, 256);
    if (n <= 0) {
        ps3rt_log("[wad] parse: no records in window size=%zu\n", wad_size);
        return 0;
    }
    ps3rt_log("[wad] parse: %d records in %zu bytes (first name=%s type=%u)\n",
              n, wad_size, recs[0].name, (unsigned)recs[0].file_type);

    for (int i = 0; i < n; ++i) {
        if (recs[i].file_type != WAD_TEXTURE_TYPE) continue;
        if (recs[i].payload_size < 128) continue;
        const uint8_t* payload = wad + recs[i].payload_offset;
        size_t psz = recs[i].payload_size;

        size_t dds_off = (size_t)-1;
        for (size_t o = 0; o + 4 <= psz; ++o) {
            if (payload[o] == 'D' && payload[o + 1] == 'D' &&
                payload[o + 2] == 'S' && payload[o + 3] == ' ') {
                dds_off = o;
                break;
            }
        }
        if (dds_off == (size_t)-1 || dds_off + 128 > psz) {
            static int s_nodds = 0;
            if (s_nodds < 8) {
                ps3rt_log("[wad] type-13 name=%s payload=%u but no DDS magic in window\n",
                          recs[i].name, (unsigned)recs[i].payload_size);
                ++s_nodds;
            }
            continue;
        }

        const uint8_t* dds = payload + dds_off;
        int height = (int)u32le(dds + 12);
        int width = (int)u32le(dds + 16);
        int mips = (int)u32le(dds + 28);
        if (mips < 1) mips = 1;
        char fcc[5] = {};
        std::memcpy(fcc, dds + 84, 4);
        if (width <= 0 || height <= 0 || width > 8192 || height > 8192) continue;

        uint32_t stream_offset = 0xFFFFFFFFu;
        uint32_t inline_mips = (uint32_t)mips;
        if (dds_off == 0x4C && psz >= 0x44) {
            stream_offset = u32be(payload + 0x3C);
            inline_mips = u32be(payload + 0x40);
        }

        std::vector<int> mip_sizes;
        for (int level = 0; level < mips; ++level) {
            int w = width >> level; if (w < 1) w = 1;
            int h = height >> level; if (h < 1) h = 1;
            mip_sizes.push_back(dds_mip_size(w, h, fcc));
        }
        int expected = 0;
        for (int s : mip_sizes) expected += s;

        const uint8_t* inline_data = dds + 128;
        size_t inline_len = psz - dds_off - 128;
        std::vector<uint8_t> rebuilt;
        rebuilt.insert(rebuilt.end(), dds, dds + 128);

        if (stream_offset == 0xFFFFFFFFu) {
            if (inline_len < (size_t)expected) {
                ps3rt_log("[wad] tex name=%s %dx%d %s inline short %zu need %d\n",
                          recs[i].name, width, height, fcc, inline_len, expected);
                continue;
            }
            rebuilt.insert(rebuilt.end(), inline_data, inline_data + expected);
        } else {
            if (!ts || !ts_size) {
                ps3rt_log("[wad] tex name=%s needs TS stream_off=0x%x (TS not loaded yet)\n",
                          recs[i].name, stream_offset);
                continue;
            }
            int streamed_count = mips - (int)inline_mips;
            if (streamed_count < 0 || streamed_count > mips) continue;
            int streamed = 0;
            for (int level = 0; level < streamed_count; ++level) streamed += mip_sizes[level];
            int inline_need = 0;
            for (int level = streamed_count; level < mips; ++level) inline_need += mip_sizes[level];
            if ((size_t)stream_offset + (size_t)streamed > ts_size) continue;
            if (inline_len < (size_t)inline_need) continue;
            rebuilt.insert(rebuilt.end(), ts + stream_offset, ts + stream_offset + streamed);
            rebuilt.insert(rebuilt.end(), inline_data, inline_data + inline_need);
        }

        uint8_t* out = (uint8_t*)std::malloc(rebuilt.size());
        if (!out) return 0;
        std::memcpy(out, rebuilt.data(), rebuilt.size());
        if (dds_out) *dds_out = out;
        if (dds_size) *dds_size = rebuilt.size();
        if (out_w) *out_w = width;
        if (out_h) *out_h = height;
        if (fourcc4) std::memcpy(fourcc4, fcc, 4);
        ps3rt_log("[wad] tex extracted name=%s %dx%d %s bytes=%zu\n",
                  recs[i].name, width, height, fcc, rebuilt.size());
        return 1;
    }
    ps3rt_log("[wad] no complete type-13 DDS in window (records=%d)\n", n);
    return 0;
}

static void dxt1_decode_block(const uint8_t* blk, uint8_t* out4x4_rgba) {
    uint16_t c0 = (uint16_t)(blk[0] | (blk[1] << 8));
    uint16_t c1 = (uint16_t)(blk[2] | (blk[3] << 8));
    uint8_t r[4], g[4], b[4];
    auto expand = [](uint16_t c, uint8_t* R, uint8_t* G, uint8_t* B) {
        *R = (uint8_t)(((c >> 11) & 31) * 255 / 31);
        *G = (uint8_t)(((c >> 5) & 63) * 255 / 63);
        *B = (uint8_t)((c & 31) * 255 / 31);
    };
    expand(c0, &r[0], &g[0], &b[0]);
    expand(c1, &r[1], &g[1], &b[1]);
    if (c0 > c1) {
        r[2] = (uint8_t)((2 * r[0] + r[1]) / 3);
        g[2] = (uint8_t)((2 * g[0] + g[1]) / 3);
        b[2] = (uint8_t)((2 * b[0] + b[1]) / 3);
        r[3] = (uint8_t)((r[0] + 2 * r[1]) / 3);
        g[3] = (uint8_t)((g[0] + 2 * g[1]) / 3);
        b[3] = (uint8_t)((b[0] + 2 * b[1]) / 3);
    } else {
        r[2] = (uint8_t)((r[0] + r[1]) / 2);
        g[2] = (uint8_t)((g[0] + g[1]) / 2);
        b[2] = (uint8_t)((b[0] + b[1]) / 2);
        r[3] = 0; g[3] = 0; b[3] = 0;
    }
    uint32_t bits = (uint32_t)blk[4] | ((uint32_t)blk[5] << 8) |
                    ((uint32_t)blk[6] << 16) | ((uint32_t)blk[7] << 24);
    for (int i = 0; i < 16; ++i) {
        int idx = (bits >> (i * 2)) & 3;
        out4x4_rgba[i * 4 + 0] = r[idx];
        out4x4_rgba[i * 4 + 1] = g[idx];
        out4x4_rgba[i * 4 + 2] = b[idx];
        out4x4_rgba[i * 4 + 3] = 255;
    }
}


/* DXT3: explicit 4-bit alpha + DXT1-style color */
static void dxt3_decode_block(const uint8_t* blk, uint8_t* out4x4_rgba) {
    uint8_t alpha[16];
    for (int i = 0; i < 8; ++i) {
        uint8_t b = blk[i];
        alpha[i * 2] = (uint8_t)((b & 0x0F) * 17);
        alpha[i * 2 + 1] = (uint8_t)(((b >> 4) & 0x0F) * 17);
    }
    uint16_t c0 = (uint16_t)(blk[8] | (blk[9] << 8));
    uint16_t c1 = (uint16_t)(blk[10] | (blk[11] << 8));
    uint8_t r[4], g[4], b[4];
    auto expand = [](uint16_t c, uint8_t* R, uint8_t* G, uint8_t* B) {
        *R = (uint8_t)(((c >> 11) & 31) * 255 / 31);
        *G = (uint8_t)(((c >> 5) & 63) * 255 / 63);
        *B = (uint8_t)((c & 31) * 255 / 31);
    };
    expand(c0, &r[0], &g[0], &b[0]);
    expand(c1, &r[1], &g[1], &b[1]);
    r[2] = (uint8_t)((2 * r[0] + r[1]) / 3);
    g[2] = (uint8_t)((2 * g[0] + g[1]) / 3);
    b[2] = (uint8_t)((2 * b[0] + b[1]) / 3);
    r[3] = (uint8_t)((r[0] + 2 * r[1]) / 3);
    g[3] = (uint8_t)((g[0] + 2 * g[1]) / 3);
    b[3] = (uint8_t)((b[0] + 2 * b[1]) / 3);
    uint32_t bits = (uint32_t)blk[12] | ((uint32_t)blk[13] << 8) |
                    ((uint32_t)blk[14] << 16) | ((uint32_t)blk[15] << 24);
    for (int i = 0; i < 16; ++i) {
        int idx = (bits >> (i * 2)) & 3;
        out4x4_rgba[i * 4 + 0] = r[idx];
        out4x4_rgba[i * 4 + 1] = g[idx];
        out4x4_rgba[i * 4 + 2] = b[idx];
        out4x4_rgba[i * 4 + 3] = alpha[i];
    }
}

/* DXT5: interpolated 8-alpha + DXT1-style color */
static void dxt5_decode_block(const uint8_t* blk, uint8_t* out4x4_rgba) {
    uint8_t a0 = blk[0], a1 = blk[1];
    uint8_t a[8];
    a[0] = a0; a[1] = a1;
    if (a0 > a1) {
        a[2] = (uint8_t)((6 * a0 + 1 * a1) / 7);
        a[3] = (uint8_t)((5 * a0 + 2 * a1) / 7);
        a[4] = (uint8_t)((4 * a0 + 3 * a1) / 7);
        a[5] = (uint8_t)((3 * a0 + 4 * a1) / 7);
        a[6] = (uint8_t)((2 * a0 + 5 * a1) / 7);
        a[7] = (uint8_t)((1 * a0 + 6 * a1) / 7);
    } else {
        a[2] = (uint8_t)((4 * a0 + 1 * a1) / 5);
        a[3] = (uint8_t)((3 * a0 + 2 * a1) / 5);
        a[4] = (uint8_t)((2 * a0 + 3 * a1) / 5);
        a[5] = (uint8_t)((1 * a0 + 4 * a1) / 5);
        a[6] = 0;
        a[7] = 255;
    }
    uint64_t abits = 0;
    for (int i = 0; i < 6; ++i) abits |= (uint64_t)blk[2 + i] << (8 * i);
    uint8_t alpha[16];
    for (int i = 0; i < 16; ++i)
        alpha[i] = a[(abits >> (i * 3)) & 7];

    uint16_t c0 = (uint16_t)(blk[8] | (blk[9] << 8));
    uint16_t c1 = (uint16_t)(blk[10] | (blk[11] << 8));
    uint8_t r[4], g[4], b[4];
    auto expand = [](uint16_t c, uint8_t* R, uint8_t* G, uint8_t* B) {
        *R = (uint8_t)(((c >> 11) & 31) * 255 / 31);
        *G = (uint8_t)(((c >> 5) & 63) * 255 / 63);
        *B = (uint8_t)((c & 31) * 255 / 31);
    };
    expand(c0, &r[0], &g[0], &b[0]);
    expand(c1, &r[1], &g[1], &b[1]);
    r[2] = (uint8_t)((2 * r[0] + r[1]) / 3);
    g[2] = (uint8_t)((2 * g[0] + g[1]) / 3);
    b[2] = (uint8_t)((2 * b[0] + b[1]) / 3);
    r[3] = (uint8_t)((r[0] + 2 * r[1]) / 3);
    g[3] = (uint8_t)((g[0] + 2 * g[1]) / 3);
    b[3] = (uint8_t)((b[0] + 2 * b[1]) / 3);
    uint32_t bits = (uint32_t)blk[12] | ((uint32_t)blk[13] << 8) |
                    ((uint32_t)blk[14] << 16) | ((uint32_t)blk[15] << 24);
    for (int i = 0; i < 16; ++i) {
        int idx = (bits >> (i * 2)) & 3;
        out4x4_rgba[i * 4 + 0] = r[idx];
        out4x4_rgba[i * 4 + 1] = g[idx];
        out4x4_rgba[i * 4 + 2] = b[idx];
        out4x4_rgba[i * 4 + 3] = alpha[i];
    }
}


extern "C" int wad_stream_count_textures(const uint8_t* wad, size_t wad_size) {
    WadRecordView recs[512];
    int n = wad_stream_parse_records(wad, wad_size, recs, 512);
    int c = 0;
    for (int i = 0; i < n; ++i)
        if (recs[i].file_type == WAD_TEXTURE_TYPE) ++c;
    return c;
}

extern "C" int wad_stream_extract_dds_at(const uint8_t* wad, size_t wad_size,
                              const uint8_t* ts, size_t ts_size, int index,
                              uint8_t** dds_out, size_t* dds_size,
                              int* out_w, int* out_h, char* fourcc4,
                              char* name_out, int name_cap) {
    if (dds_out) *dds_out = nullptr;
    if (dds_size) *dds_size = 0;
    if (index < 0) return 0;
    WadRecordView recs[512];
    int n = wad_stream_parse_records(wad, wad_size, recs, 512);
    int seen = 0;
    for (int i = 0; i < n; ++i) {
        if (recs[i].file_type != WAD_TEXTURE_TYPE) continue;
        if (recs[i].payload_size < 128) continue;
        if (seen++ < index) continue;

        const uint8_t* payload = wad + recs[i].payload_offset;
        size_t psz = recs[i].payload_size;
        size_t dds_off = (size_t)-1;
        for (size_t o = 0; o + 4 <= psz; ++o) {
            if (payload[o]=='D'&&payload[o+1]=='D'&&payload[o+2]=='S'&&payload[o+3]==' ') {
                dds_off = o; break;
            }
        }
        if (dds_off == (size_t)-1 || dds_off + 128 > psz) continue;

        const uint8_t* dds = payload + dds_off;
        int height = (int)u32le(dds + 12);
        int width = (int)u32le(dds + 16);
        int mips = (int)u32le(dds + 28);
        if (mips < 1) mips = 1;
        char fcc[5] = {};
        std::memcpy(fcc, dds + 84, 4);
        if (width <= 0 || height <= 0 || width > 8192 || height > 8192) continue;

        uint32_t stream_offset = 0xFFFFFFFFu;
        uint32_t inline_mips = (uint32_t)mips;
        if (dds_off == 0x4C && psz >= 0x44) {
            stream_offset = u32be(payload + 0x3C);
            inline_mips = u32be(payload + 0x40);
        }

        std::vector<int> mip_sizes;
        for (int level = 0; level < mips; ++level) {
            int w = width >> level; if (w < 1) w = 1;
            int h = height >> level; if (h < 1) h = 1;
            mip_sizes.push_back(dds_mip_size(w, h, fcc));
        }
        int expected = 0;
        for (int s : mip_sizes) expected += s;

        const uint8_t* inline_data = dds + 128;
        size_t inline_len = psz - dds_off - 128;
        std::vector<uint8_t> rebuilt;
        rebuilt.insert(rebuilt.end(), dds, dds + 128);

        if (stream_offset == 0xFFFFFFFFu) {
            if (inline_len < (size_t)expected) continue;
            rebuilt.insert(rebuilt.end(), inline_data, inline_data + expected);
        } else {
            if (!ts || !ts_size) continue;
            int streamed_count = mips - (int)inline_mips;
            if (streamed_count < 0 || streamed_count > mips) continue;
            int streamed = 0;
            for (int level = 0; level < streamed_count; ++level) streamed += mip_sizes[level];
            if ((size_t)stream_offset + (size_t)streamed > ts_size) continue;
            rebuilt.insert(rebuilt.end(), ts + stream_offset, ts + stream_offset + streamed);
            int inline_need = 0;
            for (int level = streamed_count; level < mips; ++level) inline_need += mip_sizes[level];
            if (inline_len < (size_t)inline_need) continue;
            rebuilt.insert(rebuilt.end(), inline_data, inline_data + inline_need);
        }

        uint8_t* out = (uint8_t*)std::malloc(rebuilt.size());
        if (!out) return 0;
        std::memcpy(out, rebuilt.data(), rebuilt.size());
        *dds_out = out;
        if (dds_size) *dds_size = rebuilt.size();
        if (out_w) *out_w = width;
        if (out_h) *out_h = height;
        if (fourcc4) { std::memcpy(fourcc4, fcc, 4); fourcc4[4] = 0; }
        if (name_out && name_cap > 0)
            std::snprintf(name_out, (size_t)name_cap, "%s", recs[i].name);
        ps3rt_log("[wad] tex[%d] extracted name=%s %dx%d %s bytes=%zu\n",
                  index, recs[i].name, width, height, fcc, rebuilt.size());
        return 1;
    }
    return 0;
}

int wad_stream_dds_to_rgba(const uint8_t* dds, size_t dds_size,
                           uint8_t** rgba_out, int* out_w, int* out_h) {
    if (!dds || dds_size < 128 || !rgba_out) return 0;
    *rgba_out = nullptr;
    int height = (int)u32le(dds + 12);
    int width = (int)u32le(dds + 16);
    char fcc[5] = {};
    std::memcpy(fcc, dds + 84, 4);
    if (width <= 0 || height <= 0) return 0;
    const uint8_t* src = dds + 128;
    size_t avail = dds_size - 128;
    size_t need = (size_t)width * (size_t)height * 4u;
    uint8_t* rgba = (uint8_t*)std::malloc(need);
    if (!rgba) return 0;

    if (std::strncmp(fcc, "DXT1", 4) == 0) {
        int bw = (width + 3) / 4, bh = (height + 3) / 4;
        size_t blocks = (size_t)bw * (size_t)bh;
        if (avail < blocks * 8) { std::free(rgba); return 0; }
        for (int by = 0; by < bh; ++by) {
            for (int bx = 0; bx < bw; ++bx) {
                uint8_t block[64];
                dxt1_decode_block(src + ((size_t)by * bw + bx) * 8, block);
                for (int py = 0; py < 4; ++py) {
                    int y = by * 4 + py;
                    if (y >= height) continue;
                    for (int px = 0; px < 4; ++px) {
                        int x = bx * 4 + px;
                        if (x >= width) continue;
                        std::memcpy(rgba + ((size_t)y * width + x) * 4,
                                    block + (py * 4 + px) * 4, 4);
                    }
                }
            }
        }
    } else if (std::strncmp(fcc, "DXT3", 4) == 0 || std::strncmp(fcc, "DXT2", 4) == 0 ||
               std::strncmp(fcc, "DXT5", 4) == 0 || std::strncmp(fcc, "DXT4", 4) == 0) {
        int bw = (width + 3) / 4, bh = (height + 3) / 4;
        size_t blocks = (size_t)bw * (size_t)bh;
        if (avail < blocks * 16) { std::free(rgba); return 0; }
        int is_dxt5 = (std::strncmp(fcc, "DXT5", 4) == 0 || std::strncmp(fcc, "DXT4", 4) == 0);
        for (int by = 0; by < bh; ++by) {
            for (int bx = 0; bx < bw; ++bx) {
                uint8_t block[64];
                const uint8_t* srcb = src + ((size_t)by * bw + bx) * 16;
                if (is_dxt5) dxt5_decode_block(srcb, block);
                else dxt3_decode_block(srcb, block);
                for (int py = 0; py < 4; ++py) {
                    int y = by * 4 + py;
                    if (y >= height) continue;
                    for (int px = 0; px < 4; ++px) {
                        int x = bx * 4 + px;
                        if (x >= width) continue;
                        std::memcpy(rgba + ((size_t)y * width + x) * 4,
                                    block + (py * 4 + px) * 4, 4);
                    }
                }
            }
        }
        ps3rt_log("[wad] dds_to_rgba: decoded %s %dx%d real albedo\n", fcc, width, height);
    } else if (fcc[0] == 0 && fcc[1] == 0 && fcc[2] == 0 && fcc[3] == 0) {
        size_t row = (size_t)width * 4u;
        if (avail < row * (size_t)height) { std::free(rgba); return 0; }
        for (int y = 0; y < height; ++y)
            std::memcpy(rgba + (size_t)y * row, src + (size_t)y * row, row);
    } else {
        for (size_t i = 0; i < need; i += 4) {
            rgba[i] = 200; rgba[i + 1] = 40; rgba[i + 2] = 180; rgba[i + 3] = 255;
        }
        ps3rt_log("[wad] dds_to_rgba: unsupported %s placeholder tint %dx%d\n",
                  fcc, width, height);
    }
    *rgba_out = rgba;
    if (out_w) *out_w = width;
    if (out_h) *out_h = height;
    return 1;
}
