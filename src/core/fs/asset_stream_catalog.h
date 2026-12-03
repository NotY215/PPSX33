/* Classify PSARC/WAD entry names into porter stream families (tex/audio/video/mesh/anim/path/uv/json/...). */
#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef enum AssetStreamKind {
    ASSET_KIND_UNKNOWN = 0,
    ASSET_KIND_TEXTURE,
    ASSET_KIND_AUDIO,
    ASSET_KIND_VIDEO,
    ASSET_KIND_MESH,
    ASSET_KIND_ANIM,
    ASSET_KIND_PATH,
    ASSET_KIND_UV,
    ASSET_KIND_JSON,
    ASSET_KIND_WAD,
    ASSET_KIND_TS,
    ASSET_KIND_SCRIPT,
    ASSET_KIND_MATERIAL,
    ASSET_KIND_EFFECT,
    ASSET_KIND_COLLISION,
    ASSET_KIND_CAMERA,
    ASSET_KIND_LIGHTING,
    ASSET_KIND_OTHER
} AssetStreamKind;

AssetStreamKind asset_stream_classify_name(const char* name);
const char* asset_stream_kind_name(AssetStreamKind k);

/* Walk all PSARC TOCs and log counts per kind (boot inventory). */
void asset_stream_inventory_all_psarcs(void);

#ifdef __cplusplus
}
#endif
