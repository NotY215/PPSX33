#include "rsx_texture_seed.h"
#include <string.h>
#include <stdlib.h>

static uint8_t* g_seed = NULL;
static size_t g_seed_size = 0;
static char g_seed_name[256];
static uint8_t* g_rgba = NULL;
static int g_rw = 0, g_rh = 0;

void rsx_texture_seed_set(const void* data, size_t size, const char* source_name) {
    if (g_seed) { free(g_seed); g_seed = NULL; g_seed_size = 0; }
    if (!data || !size) return;
    size_t cap = size > (512u * 1024u) ? (512u * 1024u) : size;
    g_seed = (uint8_t*)malloc(cap);
    if (!g_seed) return;
    memcpy(g_seed, data, cap);
    g_seed_size = cap;
    if (source_name) {
        strncpy(g_seed_name, source_name, sizeof(g_seed_name) - 1);
        g_seed_name[sizeof(g_seed_name) - 1] = '\0';
    } else g_seed_name[0] = '\0';
}

void rsx_texture_seed_set_rgba(const void* rgba, int width, int height, const char* source_name) {
    if (g_rgba) { free(g_rgba); g_rgba = NULL; g_rw = g_rh = 0; }
    if (!rgba || width <= 0 || height <= 0) return;
    size_t n = (size_t)width * (size_t)height * 4u;
    g_rgba = (uint8_t*)malloc(n);
    if (!g_rgba) return;
    memcpy(g_rgba, rgba, n);
    g_rw = width;
    g_rh = height;
    if (source_name) {
        strncpy(g_seed_name, source_name, sizeof(g_seed_name) - 1);
        g_seed_name[sizeof(g_seed_name) - 1] = '\0';
    }
}

int rsx_texture_seed_get(const uint8_t** out_data, size_t* out_size, char* name_buf, int name_cap) {
    if (!g_seed || !g_seed_size) return 0;
    if (out_data) *out_data = g_seed;
    if (out_size) *out_size = g_seed_size;
    if (name_buf && name_cap > 0) {
        strncpy(name_buf, g_seed_name, (size_t)name_cap - 1);
        name_buf[name_cap - 1] = '\0';
    }
    return 1;
}

int rsx_texture_seed_get_rgba(const uint8_t** out_rgba, int* out_w, int* out_h, char* name_buf, int name_cap) {
    if (!g_rgba || g_rw <= 0 || g_rh <= 0) return 0;
    if (out_rgba) *out_rgba = g_rgba;
    if (out_w) *out_w = g_rw;
    if (out_h) *out_h = g_rh;
    if (name_buf && name_cap > 0) {
        strncpy(name_buf, g_seed_name, (size_t)name_cap - 1);
        name_buf[name_cap - 1] = '\0';
    }
    return 1;
}
