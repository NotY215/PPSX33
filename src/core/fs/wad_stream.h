/* GOW WAD streaming parse (porter) — oracle: GOW3_WAD_Extractor parse_wad / type-13 DDS.
 * Incomplete for unknown .bin families; textures (type 13) + alignment are the priority. */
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
    uint16_t file_type; /* raw_file_type & 0x1FFF */
    uint32_t payload_offset;
    uint32_t payload_size;
    char name[56];
} WadRecordView;

/* Parse records into out[] (max_out). Returns count or -1 on hard error. */
int wad_stream_parse_records(const uint8_t* data, size_t size,
                             WadRecordView* out, int max_out);

/* Find first type-13 with DDS magic; rebuild inline DDS if complete.
 * Returns 1 and fills *dds_out/*dds_size (malloc'd) on success. */
int wad_stream_extract_first_dds(const uint8_t* wad, size_t wad_size,
                                 const uint8_t* ts, size_t ts_size,
                                 uint8_t** dds_out, size_t* dds_size,
                                 int* out_w, int* out_h, char* fourcc4);

/* Decode DDS top mip to RGBA8 (malloc). Supports DXT1/DXT5 and simple RGB32. */
int wad_stream_dds_to_rgba(const uint8_t* dds, size_t dds_size,
                           uint8_t** rgba_out, int* out_w, int* out_h);

#ifdef __cplusplus
}
#endif
