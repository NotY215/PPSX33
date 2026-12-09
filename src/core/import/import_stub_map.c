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
static uint64_t g_first_gcm_stub_ea;
static uint32_t g_first_gcm_stub_nid;
static int g_force_gcm_entry; /* set after inject OFF */

/* Known high-value GCM NIDs (prefer as first_stub / force entry). */
static int nid_is_gcm_priority(uint32_t nid) {
    switch (nid) {
    case 0x15BAE46Bu: /* InitBody */
    case 0x21397818u: /* SetDisplayBuffer */
    case 0xD81D0D2Du: /* SetFlip */
    case 0x21AC3697u: /* AddressToOffset */
    case 0x55A14C05u: /* GetControlRegister */
    case 0x0F9BB8AAu: /* SetDefaultCommandBuffer */
    case 0xBD945825u: /* Flush */
    case 0x51C9D62Bu: /* SetVertexProgramLoad */
        return 1;
    default:
        return 0;
    }
}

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
    g_first_gcm_stub_ea = 0;
    g_first_gcm_stub_nid = 0;
    g_force_gcm_entry = 0;
}

PS3RT_API int ps3rt_import_bind_count(void) { return g_n; }

PS3RT_API uint32_t ps3rt_import_bind_at(int idx, uint64_t* ea_out) {
    if (idx < 0 || idx >= g_n) return 0;
    if (ea_out) *ea_out = g_binds[idx].ea;
    return g_binds[idx].nid;
}

PS3RT_API int ps3rt_import_is_stub_ea(uint64_t ea) {
    if (!ea) return 0;
    if (ea == 0x39800000ull || (ea & 0xFFFF0000ull) == 0x39800000ull)
        return 1;
    if (ea >= STUB_ISLAND_BASE && ea < STUB_ISLAND_BASE + (uint64_t)STUB_ISLAND_MAX * STUB_ISLAND_STRIDE)
        return 1;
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
    if (nid_is_gcm_priority(nid) && !g_first_gcm_stub_ea) {
        g_first_gcm_stub_ea = stub;
        g_first_gcm_stub_nid = nid;
        /* Promote GCM to global first_stub so steer always hits GCM */
        g_first_stub_ea = stub;
        g_first_stub_nid = nid;
    }
    return stub;
}

PS3RT_API uint64_t ps3rt_import_first_stub(uint32_t* nid_out) {
    if (g_first_gcm_stub_ea) {
        if (nid_out) *nid_out = g_first_gcm_stub_nid;
        return g_first_gcm_stub_ea;
    }
    if (nid_out) *nid_out = g_first_stub_nid;
    return g_first_stub_ea;
}

PS3RT_API void ps3rt_import_request_gcm_entry(void) {
    g_force_gcm_entry = 1;
}

PS3RT_API int ps3rt_import_consume_gcm_entry(void) {
    if (!g_force_gcm_entry) return 0;
    g_force_gcm_entry = 0;
    return 1;
}
