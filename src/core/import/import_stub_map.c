#include "import_stub_map.h"

#define IMPORT_BIND_CAP 4096
#define STUB_ISLAND_BASE 0x39810000ull
#define STUB_ISLAND_STRIDE 16u
#define STUB_ISLAND_MAX 512u

typedef struct { uint64_t ea; uint32_t nid; } bind_t;
static bind_t g_binds[IMPORT_BIND_CAP];
static int g_n;
static uint32_t g_stub_count;
static uint64_t g_first_stub_ea;
static uint32_t g_first_stub_nid;

PS3RT_API void ps3rt_import_bind(uint64_t ea, uint32_t nid) {
    int i;
    if (!ea || !nid) return;
    ea &= ~(uint64_t)3;
    for (i = 0; i < g_n; ++i) {
        if (g_binds[i].ea == ea) { g_binds[i].nid = nid; return; }
    }
    if (g_n < IMPORT_BIND_CAP) {
        g_binds[g_n].ea = ea;
        g_binds[g_n].nid = nid;
        ++g_n;
    }
}

PS3RT_API uint32_t ps3rt_import_lookup(uint64_t ea) {
    int i;
    uint64_t ea4;
    ea &= ~(uint64_t)3;
    for (i = 0; i < g_n; ++i)
        if (g_binds[i].ea == ea) return g_binds[i].nid;
    ea4 = (ea > 4) ? ((ea - 4) & ~(uint64_t)3) : 0;
    for (i = 0; i < g_n; ++i)
        if (g_binds[i].ea == ea4) return g_binds[i].nid;
    return 0;
}

PS3RT_API void ps3rt_import_clear(void) {
    g_n = 0;
    g_stub_count = 0;
    g_first_stub_ea = 0;
    g_first_stub_nid = 0;
}

PS3RT_API int ps3rt_import_bind_count(void) { return g_n; }

PS3RT_API uint32_t ps3rt_import_bind_at(int idx, uint64_t* ea_out) {
    if (idx < 0 || idx >= g_n) return 0;
    if (ea_out) *ea_out = g_binds[idx].ea;
    return g_binds[idx].nid;
}

PS3RT_API int ps3rt_import_is_stub_ea(uint64_t ea) {
    if (!ea) return 0;
    /* Classic HLE island + synthetic FNID island */
    if (ea == 0x39800000ull || (ea & 0xFFFF0000ull) == 0x39800000ull)
        return 1;
    if (ea >= STUB_ISLAND_BASE && ea < STUB_ISLAND_BASE + (uint64_t)STUB_ISLAND_MAX * STUB_ISLAND_STRIDE)
        return 1;
    /* Bound EA that is not pure data-only: any lookup hit in island-ish range */
    if (ps3rt_import_lookup(ea) != 0) {
        if (ea >= 0x39800000ull && ea < 0x39900000ull) return 1;
        /* Bound synthetic only — data FNID addresses stay non-stub */
        if (ea >= STUB_ISLAND_BASE && ea < 0x39900000ull) return 1;
    }
    return 0;
}

PS3RT_API uint64_t ps3rt_import_install_stub(uint32_t nid) {
    uint64_t stub;
    if (!nid || g_stub_count >= STUB_ISLAND_MAX) return 0;
    stub = STUB_ISLAND_BASE + (uint64_t)g_stub_count * STUB_ISLAND_STRIDE;
    ++g_stub_count;
    ps3rt_import_bind(stub, nid);
    if (!g_first_stub_ea) {
        g_first_stub_ea = stub;
        g_first_stub_nid = nid;
    }
    return stub;
}

PS3RT_API uint64_t ps3rt_import_first_stub(uint32_t* nid_out) {
    if (nid_out) *nid_out = g_first_stub_nid;
    return g_first_stub_ea;
}
