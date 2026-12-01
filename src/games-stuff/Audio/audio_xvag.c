#include "audio_xvag.h"
#include <string.h>

extern void ps3rt_log(const char* fmt, ...);

static uint32_t le32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint32_t be32(const uint8_t* p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

int xvag_parse(const uint8_t* data, size_t size, xvag_info* out) {
    if (!out) return 0;
    memset(out, 0, sizeof(*out));
    if (!data || size < 64) return 0;
    if (memcmp(data, "XVAG", 4) != 0 && memcmp(data, "VAGp", 4) != 0)
        return 0;

    /* Common XVAG layout variants: rate/channels near start; data follows header. */
    if (memcmp(data, "XVAG", 4) == 0) {
        out->sample_rate = le32(data + 0x10);
        if (out->sample_rate < 8000 || out->sample_rate > 96000)
            out->sample_rate = be32(data + 0x10);
        out->channels = data[0x14] ? data[0x14] : (data[0x15] ? data[0x15] : 2);
        if (out->channels < 1 || out->channels > 8) out->channels = 2;
        out->data_offset = le32(data + 0x1C);
        if (out->data_offset < 0x20 || out->data_offset >= size)
            out->data_offset = 0x40;
        out->data_size = (uint32_t)(size - out->data_offset);
        out->block_size = 16;
        out->valid = 1;
    } else {
        /* VAGp */
        out->data_size = be32(data + 0x0C);
        out->sample_rate = be32(data + 0x10);
        out->channels = 1;
        out->data_offset = 0x30;
        out->block_size = 16;
        out->valid = 1;
    }
    static int s_log;
    if (s_log < 6) {
        ps3rt_log("[audio] XVAG/VAG parse rate=%u ch=%u data_off=0x%x size=%u\n",
                  out->sample_rate, out->channels, out->data_offset, out->data_size);
        ++s_log;
    }
    return out->valid;
}

/* Minimal VAG ADPCM expand (Sony 4-bit) — enough to keep stream path alive. */
static const double f[5][2] = {
    {0.0, 0.0}, {60.0/64.0, 0.0}, {115.0/64.0, -52.0/64.0},
    {98.0/64.0, -55.0/64.0}, {122.0/64.0, -60.0/64.0}
};

size_t xvag_decode_s16(const uint8_t* data, size_t size, const xvag_info* info,
                       int16_t* pcm, size_t max_frames) {
    if (!data || !info || !info->valid || !pcm || !max_frames) return 0;
    size_t off = info->data_offset;
    if (off >= size) return 0;
    size_t frames = 0;
    double s0 = 0, s1 = 0;
    while (frames + 28 <= max_frames && off + 16 <= size) {
        const uint8_t* blk = data + off;
        int predict = blk[0] >> 4;
        int shift = blk[0] & 0xF;
        if (predict > 4) predict = 0;
        off += 16;
        for (int i = 0; i < 14; ++i) {
            int byte = blk[2 + i];
            for (int n = 0; n < 2; ++n) {
                int nib = (n == 0) ? (byte & 0xF) : ((byte >> 4) & 0xF);
                if (nib >= 8) nib -= 16;
                double sample = (nib << 12) >> shift;
                sample += s0 * f[predict][0] + s1 * f[predict][1];
                s1 = s0; s0 = sample;
                int v = (int)sample;
                if (v > 32767) v = 32767;
                if (v < -32768) v = -32768;
                /* expand mono to stereo if needed */
                if (info->channels <= 1) {
                    pcm[frames * 2] = (int16_t)v;
                    pcm[frames * 2 + 1] = (int16_t)v;
                } else {
                    pcm[frames * 2] = (int16_t)v;
                    pcm[frames * 2 + 1] = (int16_t)v;
                }
                ++frames;
                if (frames >= max_frames) return frames;
            }
        }
    }
    return frames;
}
