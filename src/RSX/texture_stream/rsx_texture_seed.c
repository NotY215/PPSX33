#include "rsx_texture_seed.h"
#include <string.h>
#include <stdlib.h>

static uint8_t* g_seed = NULL;
static size_t g_seed_size = 0;
static char g_seed_name[256];

void rsx_texture_seed_set(const void* data, size_t size, const char* source_name) {
    if (g_seed) {
        free(g_seed);
        g_seed = NULL;
        g_seed_size = 0;
    }
    if (!data || !size) return;
    /* Cap seed window — full WAD can be tens of MB; RSX binds need targeted decode later. */
    size_t cap = size > (256u * 1024u) ? (256u * 1024u) : size;
    g_seed = (uint8_t*)malloc(cap);
    if (!g_seed) return;
    memcpy(g_seed, data, cap);
    g_seed_size = cap;
    if (source_name) {
        strncpy(g_seed_name, source_name, sizeof(g_seed_name) - 1);
        g_seed_name[sizeof(g_seed_name) - 1] = '\0';
    } else {
        g_seed_name[0] = '\0';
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
