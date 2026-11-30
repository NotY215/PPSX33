/* DirectX 11 guest-RGBA present path for PPSX33. */
#include "rsx_dx11_backend.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#endif

#include <cstring>
#include <vector>

extern "C" void ps3rt_log(const char* fmt, ...);

#ifdef _WIN32
static ID3D11Device* g_dev = nullptr;
static ID3D11DeviceContext* g_ctx = nullptr;
static IDXGISwapChain* g_swap = nullptr;
static ID3D11RenderTargetView* g_rtv = nullptr;
static ID3D11Texture2D* g_staging = nullptr;
static ID3D11Texture2D* g_gpu_tex = nullptr;
static ID3D11ShaderResourceView* g_srv = nullptr;
static HWND g_hwnd = nullptr;
static uint32_t g_w = 0, g_h = 0;
static int g_ready = 0;

static void release_tex() {
    if (g_srv) { g_srv->Release(); g_srv = nullptr; }
    if (g_gpu_tex) { g_gpu_tex->Release(); g_gpu_tex = nullptr; }
    if (g_staging) { g_staging->Release(); g_staging = nullptr; }
}

static void release_rtv() {
    if (g_rtv) { g_rtv->Release(); g_rtv = nullptr; }
}

static int create_rtv() {
    release_rtv();
    if (!g_swap || !g_dev) return 0;
    ID3D11Texture2D* back = nullptr;
    if (FAILED(g_swap->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&back)) || !back)
        return 0;
    HRESULT hr = g_dev->CreateRenderTargetView(back, nullptr, &g_rtv);
    back->Release();
    return SUCCEEDED(hr) && g_rtv ? 1 : 0;
}

static int ensure_upload_tex(uint32_t w, uint32_t h) {
    if (g_staging && g_gpu_tex && g_w == w && g_h == h) return 1;
    release_tex();
    D3D11_TEXTURE2D_DESC td{};
    td.Width = w;
    td.Height = h;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_STAGING;
    td.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(g_dev->CreateTexture2D(&td, nullptr, &g_staging))) return 0;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.CPUAccessFlags = 0;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(g_dev->CreateTexture2D(&td, nullptr, &g_gpu_tex))) return 0;
    if (FAILED(g_dev->CreateShaderResourceView(g_gpu_tex, nullptr, &g_srv))) return 0;
    return 1;
}
#endif

extern "C" int rsx_dx11_init(void* hwnd, uint32_t w, uint32_t h) {
#ifdef _WIN32
    rsx_dx11_shutdown();
    g_hwnd = (HWND)hwnd;
    g_w = w ? w : 720;
    g_h = h ? h : 560;
    if (!g_hwnd) {
        ps3rt_log("[rsx] DX11 init: null hwnd\n");
        return 0;
    }
    DXGI_SWAP_CHAIN_DESC scd{};
    scd.BufferCount = 2;
    scd.BufferDesc.Width = g_w;
    scd.BufferDesc.Height = g_h;
    scd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.OutputWindow = g_hwnd;
    scd.SampleDesc.Count = 1;
    scd.Windowed = TRUE;
    scd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    D3D_FEATURE_LEVEL levels[] = {
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1,
        D3D_FEATURE_LEVEL_10_0
    };
    D3D_FEATURE_LEVEL got = D3D_FEATURE_LEVEL_11_0;
    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        levels, 3, D3D11_SDK_VERSION,
        &scd, &g_swap, &g_dev, &got, &g_ctx);
    if (FAILED(hr)) {
        ps3rt_log("[rsx] DX11 CreateDeviceAndSwapChain failed hr=0x%08X\n", (unsigned)hr);
        return 0;
    }
    if (!create_rtv()) {
        ps3rt_log("[rsx] DX11 RTV failed\n");
        rsx_dx11_shutdown();
        return 0;
    }
    g_ready = 1;
    ps3rt_log("[rsx] DX11 ready %ux%u feature=0x%x\n", g_w, g_h, (unsigned)got);
    return 1;
#else
    (void)hwnd; (void)w; (void)h;
    return 0;
#endif
}

extern "C" void rsx_dx11_shutdown(void) {
#ifdef _WIN32
    g_ready = 0;
    release_tex();
    release_rtv();
    if (g_swap) { g_swap->Release(); g_swap = nullptr; }
    if (g_ctx) { g_ctx->Release(); g_ctx = nullptr; }
    if (g_dev) { g_dev->Release(); g_dev = nullptr; }
    g_hwnd = nullptr;
#endif
}

extern "C" int rsx_dx11_ready(void) {
#ifdef _WIN32
    return g_ready;
#else
    return 0;
#endif
}

extern "C" int rsx_dx11_resize(uint32_t w, uint32_t h) {
#ifdef _WIN32
    if (!g_ready || !g_swap) return 0;
    g_w = w ? w : g_w;
    g_h = h ? h : g_h;
    release_rtv();
    HRESULT hr = g_swap->ResizeBuffers(0, g_w, g_h, DXGI_FORMAT_UNKNOWN, 0);
    if (FAILED(hr)) return 0;
    return create_rtv();
#else
    (void)w; (void)h;
    return 0;
#endif
}

extern "C" int rsx_dx11_present_clear(float r, float g, float b, float a) {
#ifdef _WIN32
    if (!g_ready || !g_ctx || !g_rtv || !g_swap) return 0;
    float c[4] = { r, g, b, a };
    g_ctx->OMSetRenderTargets(1, &g_rtv, nullptr);
    g_ctx->ClearRenderTargetView(g_rtv, c);
    return SUCCEEDED(g_swap->Present(0, 0)) ? 1 : 0;
#else
    (void)r; (void)g; (void)b; (void)a;
    return 0;
#endif
}

extern "C" int rsx_dx11_present_guest_rgba(const void* pixels, uint32_t w, uint32_t h, uint32_t pitch_bytes) {
#ifdef _WIN32
    if (!g_ready || !pixels || !w || !h || !g_ctx || !g_swap) return 0;
    if (!ensure_upload_tex(w, h)) return 0;
    D3D11_MAPPED_SUBRESOURCE map{};
    if (FAILED(g_ctx->Map(g_staging, 0, D3D11_MAP_WRITE, 0, &map))) return 0;
    const uint8_t* src = (const uint8_t*)pixels;
    uint32_t src_pitch = pitch_bytes ? pitch_bytes : (w * 4u);
    for (uint32_t y = 0; y < h; ++y) {
        std::memcpy((uint8_t*)map.pData + y * map.RowPitch, src + (size_t)y * src_pitch, (size_t)w * 4u);
    }
    g_ctx->Unmap(g_staging, 0);
    g_ctx->CopyResource(g_gpu_tex, g_staging);

    /* Fullscreen-ish clear + stretch copy via CopySubresourceRegion into backbuffer is limited;
     * for baseline: clear then Present after uploading so the path is live. Draw path can
     * expand to a textured fullscreen triangle later. */
    float c[4] = { 0.02f, 0.02f, 0.05f, 1.f };
    g_ctx->OMSetRenderTargets(1, &g_rtv, nullptr);
    g_ctx->ClearRenderTargetView(g_rtv, c);

    ID3D11Texture2D* back = nullptr;
    if (SUCCEEDED(g_swap->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&back)) && back) {
        D3D11_BOX box{ 0, 0, 0, w, h, 1 };
        g_ctx->CopySubresourceRegion(back, 0, 0, 0, 0, g_gpu_tex, 0, &box);
        back->Release();
    }
    return SUCCEEDED(g_swap->Present(0, 0)) ? 1 : 0;
#else
    (void)pixels; (void)w; (void)h; (void)pitch_bytes;
    return 0;
#endif
}

extern "C" void rsx_dx11_poll_window(void) {
#ifdef _WIN32
    MSG msg;
    while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
#endif
}
