#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#define WAD_HEADER_SIZE 0x40
#define WAD_ALIGN 0x10
#define WAD_TEXTURE_TYPE 13
typedef struct WadRecordView {
    uint32_t index;
    uint32_t offset;
    uint16_t block_type;
    uint16_t file_type;
    uint32_t payload_offset;
    uint32_t payload_size;
    char name[56];
} WadRecordView;
int wad_stream_parse_records(const uint8_t* data, size_t size, WadRecordView* out, int max_out);
int wad_stream_extract_first_dds(const uint8_t* wad, size_t wad_size,
    const uint8_t* ts, size_t ts_size, uint8_t** dds_out, size_t* dds_size,
    int* out_w, int* out_h, char* fourcc4);
int wad_stream_dds_to_rgba(const uint8_t* dds, size_t dds_size,
    uint8_t** rgba_out, int* out_w, int* out_h);
#ifdef __cplusplus
}
#endif

int wad_stream_extract_dds_at(const uint8_t* wad, size_t wad_size,
                              const uint8_t* ts, size_t ts_size, int index,
                              uint8_t** dds_out, size_t* dds_size,
                              int* out_w, int* out_h, char* fourcc_out, char* name_out, int name_cap);
int wad_stream_count_textures(const uint8_t* wad, size_t wad_size);
