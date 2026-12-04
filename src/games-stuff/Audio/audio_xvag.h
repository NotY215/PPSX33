/* PS3 XVAG (VAG-in-container) stream helper — files often live inside PSARC. */
#pragma once
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xvag_info {
    uint32_t sample_rate;
    uint32_t channels;
    uint32_t data_offset;
    uint32_t data_size;
    uint32_t block_size;
    int valid;
} xvag_info;

/* Probe buffer starting with "XVAG" magic (or offset into PSARC-extracted blob). */
int xvag_parse(const uint8_t* data, size_t size, xvag_info* out);

/* Decode up to max_frames stereo s16 frames into pcm (interleaved L,R).
 * Returns frames written; uses simple VAG nibble expand (baseline). */
size_t xvag_decode_s16(const uint8_t* data, size_t size, const xvag_info* info,
                       int16_t* pcm, size_t max_frames);

/* Host play: decode up to max_frames and push to XAudio/waveOut (implemented in audio_device). */
int xvag_play_host(const uint8_t* data, size_t size, size_t max_frames);

#ifdef __cplusplus
}
#endif
