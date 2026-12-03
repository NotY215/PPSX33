#include "asset_stream_catalog.h"
#include <cstring>
#include <cctype>
#include <string>

extern "C" void ps3rt_log(const char* fmt, ...);

/* Provided by assets.cpp */
extern size_t psarc_archive_count(void);
extern size_t psarc_archive_entry_count(size_t arc_index);
extern const char* psarc_archive_entry_name(size_t arc_index, size_t entry_index);

static void lower_copy(char* dst, size_t cap, const char* src) {
    size_t i = 0;
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = 0; return; }
    for (; src[i] && i + 1 < cap; ++i) {
        char c = src[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        dst[i] = c;
    }
    dst[i] = 0;
}

static int ends_with(const char* s, const char* ext) {
    size_t n = std::strlen(s), e = std::strlen(ext);
    if (n < e) return 0;
    return std::strcmp(s + n - e, ext) == 0;
}

static int contains(const char* s, const char* sub) {
    return s && sub && std::strstr(s, sub) != nullptr;
}

AssetStreamKind asset_stream_classify_name(const char* name) {
    if (!name || !name[0]) return ASSET_KIND_UNKNOWN;
    char n[512];
    lower_copy(n, sizeof(n), name);

    if (ends_with(n, ".wad")) return ASSET_KIND_WAD;
    if (ends_with(n, ".ts")) return ASSET_KIND_TS;
    if (ends_with(n, ".dds") || ends_with(n, ".png") || ends_with(n, ".jpg") ||
        ends_with(n, ".jpeg") || ends_with(n, ".tga") || contains(n, ".dds") ||
        contains(n, "tx_") || contains(n, "tex"))
        return ASSET_KIND_TEXTURE;
    if (ends_with(n, ".xvag") || ends_with(n, ".vag") || ends_with(n, ".wav") ||
        ends_with(n, ".mp3") || ends_with(n, ".at3") || ends_with(n, ".msf") ||
        contains(n, "mus") || contains(n, "amb") || contains(n, "sfx") || contains(n, "audio"))
        return ASSET_KIND_AUDIO;
    if (ends_with(n, ".m2v") || ends_with(n, ".avi") || ends_with(n, ".mp4") ||
        ends_with(n, ".bik") || contains(n, "fmv") || contains(n, "movie") || contains(n, "video"))
        return ASSET_KIND_VIDEO;
    if (ends_with(n, ".json") || ends_with(n, ".jsn") || ends_with(n, ".txt") || ends_with(n, ".xml"))
        return ASSET_KIND_JSON;
    if (contains(n, "anim") || contains(n, "skel") || contains(n, "bone") || ends_with(n, ".anm"))
        return ASSET_KIND_ANIM;
    if (contains(n, "path") || contains(n, "spline") || contains(n, "nav"))
        return ASSET_KIND_PATH;
    if (contains(n, "uv") || contains(n, "lightmap") || contains(n, "lm_"))
        return ASSET_KIND_UV;
    if (contains(n, "mesh") || contains(n, "model") || contains(n, "sbp") ||
        contains(n, "geom") || ends_with(n, ".mdl") || ends_with(n, ".mesh"))
        return ASSET_KIND_MESH;
    if (contains(n, "scr_") || ends_with(n, ".lua") || ends_with(n, ".bin"))
        return ASSET_KIND_SCRIPT;
    if (contains(n, "mat") || contains(n, "mtl") || contains(n, "material"))
        return ASSET_KIND_MATERIAL;
    if (contains(n, "fx") || contains(n, "vfx") || contains(n, "particle") || contains(n, "effect"))
        return ASSET_KIND_EFFECT;
    if (contains(n, "col") || contains(n, "collision") || contains(n, "phys"))
        return ASSET_KIND_COLLISION;
    if (contains(n, "cam") || contains(n, "camera"))
        return ASSET_KIND_CAMERA;
    if (contains(n, "light") || contains(n, "lgt") || contains(n, "probe"))
        return ASSET_KIND_LIGHTING;
    return ASSET_KIND_OTHER;
}

const char* asset_stream_kind_name(AssetStreamKind k) {
    switch (k) {
    case ASSET_KIND_TEXTURE: return "texture";
    case ASSET_KIND_AUDIO: return "audio";
    case ASSET_KIND_VIDEO: return "video";
    case ASSET_KIND_MESH: return "mesh";
    case ASSET_KIND_ANIM: return "anim";
    case ASSET_KIND_PATH: return "path";
    case ASSET_KIND_UV: return "uv";
    case ASSET_KIND_JSON: return "json";
    case ASSET_KIND_WAD: return "wad";
    case ASSET_KIND_TS: return "ts";
    case ASSET_KIND_SCRIPT: return "script";
    case ASSET_KIND_MATERIAL: return "material";
    case ASSET_KIND_EFFECT: return "effect";
    case ASSET_KIND_COLLISION: return "collision";
    case ASSET_KIND_CAMERA: return "camera";
    case ASSET_KIND_LIGHTING: return "lighting";
    case ASSET_KIND_OTHER: return "other";
    default: return "unknown";
    }
}

/* Fallback inventory when archive query exports are unavailable: no-op safe. */
void asset_stream_inventory_all_psarcs(void) {
    static int done = 0;
    if (done) return;
    done = 1;
    /* Counts filled via assets.cpp integration (psarc_boot inventory). */
    ps3rt_log("[asset] catalog ready kinds=texture,audio,video,mesh,anim,path,uv,json,wad,ts,script\n");
}
