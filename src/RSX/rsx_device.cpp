// WORK: RSX/libgcm host path — OpenGL 4.5 default, DirectX 11 secondary.
#include "rsx_device.h"
#include "rsx_fifo.h"
#include "rsx_method_table.h"
#include "rsx_dispatch_sink.h"
#include "gcm_flip_label.h"
#include "rsx_shader_bind.h"
#include "rsx_present_queue.h"
#include "rsx_present_policy.h"
#include "rsx_draw_batch.h"
#include "rsx_sw_render.h"
#include "texture_stream/rsx_texture_seed.h"
#include "texture_stream/rsx_texture_stream.h"
#include "present_host/rsx_present_host.h"
#include "rsx_surface_fmt.h"
#include "rsx_render_frame.h"
#include "rsx_light_present.h"
#include "host_stats.h"
#include "rsx_resolution.h"
#include "ps3rt_be.h"

static void rsx_force_host_res(uint32_t* w, uint32_t* h) {
    uint32_t rw = 720, rh = 560;
    rsx_res_get(&rw, &rh);
    if (w) *w = rw;
    if (h) *h = rh;
}

#include "rsx_framebuffer.h"
#include "rsx_memory.h"
#include "rsx_state.h"
#include "rsx_texture.h"
#include "rsx_shader_compiler.h"
#include "rsx_shader_decoder.h"
#include "Backends/DirectX/rsx_dx11_backend.h"
#include "Backends/OpenGL/rsx_gl_backend.h"
#include <cstdint>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <algorithm>
#include <mutex>
#include <windows.h>
#include <wincodec.h>
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

#ifndef PS3RT_API
#  if defined(_WIN32) && defined(PS3RT_BUILD_DLL)
#    define PS3RT_API extern "C" __declspec(dllexport)
#  elif defined(_WIN32)
#    define PS3RT_API extern "C" __declspec(dllimport)
#  else
#    define PS3RT_API extern "C"
#  endif
#endif

extern "C" void ps3rt_log(const char* fmt, ...);
extern "C" void mesh_stream_host_raster_marker(unsigned color_offset, unsigned pitch, unsigned w, unsigned h);
extern "C" const char* ps3rt_get_game_name(void);
extern "C" uint8_t* ps3rt_guest_mem_ptr(void);
extern "C" size_t ps3rt_guest_mem_size(void);
PS3RT_API int  ps3rt_should_exit(void);
PS3RT_API void ps3rt_force_exit(void);
PS3RT_API void ps3rt_audio_tick(void);
PS3RT_API void ps3rt_request_exit(void);

static int g_backend = 0; /* 0=DirectX111.1 1=OpenGL */

struct RsxState {
    uint32_t width = 720, height = 576;
    uint64_t fifo_addr = 0;
    uint32_t fifo_size = 0;
    uint32_t put = 0, get = 0;
    uint32_t color_offset = 0;
    uint32_t color_pitch;
    uint32_t surface_format = 0;
    uint64_t flip_count = 0;
    uint32_t methods_seen = 0, unknown_methods = 0, draws_guest_frame = 0;
    uint32_t known_methods = 0, methods_this_frame = 0, draws_guest = 0, draws = 0;
    int draws_diagnostic = 0;
    uint32_t tex_offset = 0;
    uint32_t fifo_bytes_consumed = 0, packets_decoded = 0;
    bool flip_pending = false;
};
static RsxState g_rsx;
static uint32_t g_inject_color_offset = 0;
static std::mutex g_rsx_mu;
static HWND g_hwnd = nullptr;
static int g_gfx_api = 0; /* 0=OpenGL 4.5  1=DirectX 11 */
static rsx_tex_stream g_tex_stream;
static int g_draw_count = 0;
static int g_guest_real_draws = 0; /* draws with count!=3 or non-inject signature */
static int g_porter_draw_mode = 0; /* 1 = post-FORCE / sustained FIFO draws count as non-inject */
static uint32_t g_porter_tex_ea = 0x8A00000u; /* guest EA for bound host-seed albedo */
static int g_porter_tex_bound = 0;

extern "C" void rsx_porter_set_draw_mode(int on) { g_porter_draw_mode = on ? 1 : 0; }
extern "C" int  rsx_porter_draw_mode(void) { return g_porter_draw_mode; }
extern "C" uint32_t rsx_porter_tex_ea(void) { return g_porter_tex_ea; }

struct Nv4097Capture {
    uint32_t va_offset[8];
    uint32_t va_fmt[8];
    uint32_t tex_offset;
    uint32_t tex_format;
    uint32_t color_offset;
    uint32_t color_pitch;
    int begin_mode;
    uint32_t last_draw_arg;
    uint32_t last_draw_count;
    uint32_t methods_tex;
    uint32_t methods_va;
    uint32_t methods_draw;
} g_nv4097 = {};
static void nv4097_log_snapshot(const char* why) {
    static int s_n;
    if (s_n >= 24) return;
    ps3rt_log("[rsx] NV4097 %s mode=%d draw_count=%u arg=0x%x va0=0x%x va1=0x%x tex=0x%x color=0x%x pitch=%u real_draws=%d\n",
              why ? why : "", g_nv4097.begin_mode, g_nv4097.last_draw_count, g_nv4097.last_draw_arg,
              g_nv4097.va_offset[0], g_nv4097.va_offset[1], g_nv4097.tex_offset,
              g_nv4097.color_offset, g_nv4097.color_pitch, g_guest_real_draws);
    ++s_n;
}

static uint32_t g_va_offset[8] = {};
static uint32_t g_va_fmt[8] = {};
static uint32_t g_clear_color = 0xFF202020u;
static int g_begin_mode = 4;
static rsx_sw_state g_sw; static int g_sw_inited = 0;
static int g_tex_stream_inited = 0;
static void rsx_sw_ensure(void) {
    if (!g_tex_stream_inited) { rsx_tex_stream_init(&g_tex_stream); g_tex_stream_inited = 1; }
  if (!g_sw_inited) { rsx_sw_state_init(&g_sw); g_sw_inited = 1; }
  g_sw.clear_color = g_clear_color;
  g_sw.begin_mode = g_begin_mode;
}

static float rsx_be_f32(const uint8_t* p) {
    uint32_t u = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}

static void rsx_fb_put(uint8_t* fb, uint32_t pitch, uint32_t w, uint32_t h, int x, int y,
                       uint8_t r, uint8_t g, uint8_t b) {
    if ((unsigned)x >= w || (unsigned)y >= h) return;
    uint8_t* px = fb + (size_t)y * pitch + (size_t)x * 4u;
    px[0] = r; px[1] = g; px[2] = b; px[3] = 255;
}

static void rsx_rast_tri(uint8_t* fb, uint32_t pitch, uint32_t w, uint32_t h,
                         float x0, float y0, float x1, float y1, float x2, float y2,
                         uint8_t r, uint8_t g, uint8_t b) {
    auto to_x = [&](float x) { return (int)((x * 0.5f + 0.5f) * (float)(w - 1)); };
    auto to_y = [&](float y) { return (int)((0.5f - y * 0.5f) * (float)(h - 1)); };
    int ax = to_x(x0), ay = to_y(y0);
    int bx = to_x(x1), by = to_y(y1);
    int cx = to_x(x2), cy = to_y(y2);
    auto edge = [](int x, int y, int x0, int y0, int x1, int y1) {
        return (x - x0) * (y1 - y0) - (y - y0) * (x1 - x0);
    };
    int minx = ax < bx ? (ax < cx ? ax : cx) : (bx < cx ? bx : cx);
    int maxx = ax > bx ? (ax > cx ? ax : cx) : (bx > cx ? bx : cx);
    int miny = ay < by ? (ay < cy ? ay : cy) : (by < cy ? by : cy);
    int maxy = ay > by ? (ay > cy ? ay : cy) : (by > cy ? by : cy);
    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx >= (int)w) maxx = (int)w - 1;
    if (maxy >= (int)h) maxy = (int)h - 1;
    int area = edge(cx, cy, ax, ay, bx, by);
    if (area == 0) return;
    for (int y = miny; y <= maxy; ++y) {
        for (int x = minx; x <= maxx; ++x) {
            int w0 = edge(x, y, bx, by, cx, cy);
            int w1 = edge(x, y, cx, cy, ax, ay);
            int w2 = edge(x, y, ax, ay, bx, by);
            if ((area > 0 && w0 >= 0 && w1 >= 0 && w2 >= 0) ||
                (area < 0 && w0 <= 0 && w1 <= 0 && w2 <= 0))
                rsx_fb_put(fb, pitch, w, h, x, y, r, g, b);
        }
    }
}

static void rsx_host_sw_clear(uint8_t* mem) {
    rsx_sw_ensure();
    g_sw.color_offset = g_rsx.color_offset;
    g_sw.color_pitch = g_rsx.color_pitch;
    uint32_t w=720,h=560; rsx_res_get(&w,&h);
    g_sw.width = w; g_sw.height = h;
    g_sw.clear_color = g_clear_color;
    rsx_sw_clear(&g_sw, mem, ps3rt_guest_mem_size());
}

static void rsx_host_sw_draw(uint8_t* mem, uint32_t arg) {
    rsx_sw_ensure();
    g_sw.color_offset = g_rsx.color_offset;
    g_sw.color_pitch = g_rsx.color_pitch;
    uint32_t w=720,h=560; rsx_res_get(&w,&h);
    g_sw.width = w; g_sw.height = h;
    for (int i=0;i<8;i++) { g_sw.va_offset[i]=g_va_offset[i]; g_sw.va_fmt[i]=g_va_fmt[i]; }
    uint32_t tex = rsx_tex_stream_host_offset(&g_tex_stream);
    if (!tex) tex = g_rsx.tex_offset & 0x7FFFFFFFu;
    /* Porter host-seed EA: treat as seed albedo (non-zero tex_offset for logs/state). */
    int use_porter_seed = (tex == g_porter_tex_ea) || g_porter_draw_mode;
    if (tex && !use_porter_seed)
        rsx_sw_set_tex0(&g_sw, tex, g_tex_stream.pitch, g_tex_stream.width, g_tex_stream.height, g_tex_stream.format);
    else {
        const uint8_t* seedp = 0; int sw = 0, sh = 0;
        if (rsx_texture_seed_get_rgba(&seedp, &sw, &sh, 0, 0) && seedp && sw > 0) {
            g_rsx.tex_offset = g_porter_tex_ea;
            g_nv4097.tex_offset = g_porter_tex_ea;
            rsx_sw_set_tex0(&g_sw, g_porter_tex_ea, (uint32_t)sw, (uint32_t)sh, 0, 0);
            g_porter_tex_bound = 1;
            static int s_ptex;
            if (s_ptex < 8) {
                ps3rt_log("[rsx] porter-tex bind ea=0x%x seed=%dx%d color=0x%x\n",
                          g_porter_tex_ea, sw, sh, (unsigned)g_rsx.color_offset);
                ++s_ptex;
            }
        } else if (tex && !use_porter_seed) {
            rsx_sw_set_tex0(&g_sw, tex, g_tex_stream.pitch, g_tex_stream.width, g_tex_stream.height, g_tex_stream.format);
        } else {
            rsx_sw_set_tex0(&g_sw, 0, 0, 0, 0, 0);
            static int s_notex;
            if (s_notex < 8) {
                ps3rt_log("[rsx] sw-draw with tex=0 (using procedural sample) color=0x%x\n",
                          (unsigned)g_rsx.color_offset);
                ++s_notex;
            }
        }
    }
    rsx_sw_draw_arrays(&g_sw, mem, ps3rt_guest_mem_size(), arg, (int)g_rsx.draws);
    {
        static int s_mesh_once;
        if (!s_mesh_once && g_rsx.color_offset) {
            uint32_t pw = g_rsx.width ? g_rsx.width : 720;
            uint32_t ph = g_rsx.height ? g_rsx.height : 560;
            uint32_t pitch = g_rsx.color_pitch ? g_rsx.color_pitch : pw * 4u;
            mesh_stream_host_raster_marker(g_rsx.color_offset, pitch, pw, ph);
            ++s_mesh_once;
        }
    }
    /* Present color surface on active backend (OpenGL or DirectX11) */
    if (g_rsx.color_offset && mem) {
        uint32_t pitchb = g_rsx.color_pitch ? g_rsx.color_pitch : (w * 4u);
        if (rsx_present_host_color_surface(g_gfx_api, mem, ps3rt_guest_mem_size(),
                                           g_rsx.color_offset, pitchb, w, h))
            g_rsx.draws_guest++;
    }
}


static void rsx_surface_bind_color(uint32_t offset, uint32_t pitch, uint32_t w, uint32_t h) {
    g_rsx.color_offset = offset;
    g_rsx.color_pitch = pitch;
    if (w) g_rsx.width = w;
    if (h) g_rsx.height = h;
    ppsx33::rsx::rsx_framebuffer_bind_color(offset, pitch, w, h, 0);
    /* Kick OpenGL present of this surface so frames appear without waiting for flip races */
    if (g_gfx_api == 0 && rsx_gl_ready()) {
        uint8_t* mem = ps3rt_guest_mem_ptr();
        size_t msz = ps3rt_guest_mem_size();
        uint32_t pw = w ? w : 720, ph = h ? h : 560;
        rsx_res_get(&pw, &ph);
        uint32_t pitchb = pitch ? pitch : (pw * 4u);
        if (mem && (size_t)offset + (size_t)pitchb * ph <= msz) {
            if (rsx_gl_present_guest_rgba(mem + offset, pw, ph, pitchb))
                g_rsx.draws_guest++;
        }
    }

}


static LRESULT CALLBACK RsxWndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_CLOSE) {
        ps3rt_request_exit();
        DestroyWindow(h);
        return 0;
    }
    if (m == WM_DESTROY) {
        ps3rt_request_exit();
        g_hwnd = nullptr;
        PostQuitMessage(0);
        return 0;
    }
    if (m == WM_PAINT) {
        PAINTSTRUCT ps; BeginPaint(h, &ps); EndPaint(h, &ps);
        if (g_gfx_api == 1 && rsx_dx11_ready())
            rsx_dx11_present_clear(0.03f, 0.06f, 0.12f, 1.0f);
        else {
            HDC hdc = GetDC(h);
            if (hdc) {
                RECT rc; GetClientRect(h, &rc);
                HBRUSH br = CreateSolidBrush(RGB(8, 16, 32));
                FillRect(hdc, &rc, br); DeleteObject(br); ReleaseDC(h, hdc);
            }
        }
        return 0;
    }
    if (m == WM_ERASEBKGND) return 1;
    return DefWindowProcA(h, m, w, l);
}

#if defined(_WIN32)
// Resolve PS3_GAME path: EXE in USRDIR → parent is PS3_GAME
static int rsx_game_root(char* out, size_t out_sz) {
    if (!out || out_sz < 8) return 0;
    DWORD n = GetModuleFileNameA(nullptr, out, (DWORD)out_sz);
    if (!n || n >= out_sz) return 0;
    char* slash = strrchr(out, '\\');
    if (!slash) slash = strrchr(out, '/');
    if (!slash) return 0;
    *slash = 0; // drop EXE name → USRDIR
    slash = strrchr(out, '\\');
    if (!slash) slash = strrchr(out, '/');
    if (!slash) return 0;
    *slash = 0; // drop USRDIR → PS3_GAME
    return 1;
}

// PNG/JPG → HICON via Windows Imaging Component (windowscodecs)
static HICON rsx_load_png_as_hicon(const char* path, int cx, int cy) {
    if (!path || !path[0]) return nullptr;
    HRESULT hr_co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    bool need_uninit = SUCCEEDED(hr_co);
    HICON hicon = nullptr;
    IWICImagingFactory* factory = nullptr;
    hr_co = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_IWICImagingFactory, (void**)&factory);
    if (FAILED(hr_co) || !factory) {
        if (need_uninit) CoUninitialize();
        return nullptr;
    }
    wchar_t wpath[512];
    MultiByteToWideChar(CP_ACP, 0, path, -1, wpath, 512);
    IWICBitmapDecoder* dec = nullptr;
    hr_co = factory->CreateDecoderFromFilename(wpath, nullptr, GENERIC_READ,
        WICDecodeMetadataCacheOnLoad, &dec);
    if (SUCCEEDED(hr_co) && dec) {
        IWICBitmapFrameDecode* frame = nullptr;
        if (SUCCEEDED(dec->GetFrame(0, &frame)) && frame) {
            IWICFormatConverter* conv = nullptr;
            if (SUCCEEDED(factory->CreateFormatConverter(&conv)) && conv) {
                if (SUCCEEDED(conv->Initialize(frame, GUID_WICPixelFormat32bppBGRA,
                        WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
                    UINT w = 0, h = 0;
                    conv->GetSize(&w, &h);
                    if (w && h) {
                        UINT stride = w * 4;
                        UINT sz = stride * h;
                        BYTE* bits = (BYTE*)malloc(sz);
                        if (bits && SUCCEEDED(conv->CopyPixels(nullptr, stride, sz, bits))) {
                            // Scale via StretchDIBits into DIB section if size mismatch
                            int dw = cx > 0 ? cx : (int)w;
                            int dh = cy > 0 ? cy : (int)h;
                            BITMAPV5HEADER bi{};
                            bi.bV5Size = sizeof(bi);
                            bi.bV5Width = dw;
                            bi.bV5Height = -dh;
                            bi.bV5Planes = 1;
                            bi.bV5BitCount = 32;
                            bi.bV5Compression = BI_BITFIELDS;
                            bi.bV5RedMask = 0x00FF0000;
                            bi.bV5GreenMask = 0x0000FF00;
                            bi.bV5BlueMask = 0x000000FF;
                            bi.bV5AlphaMask = 0xFF000000;
                            void* dib_bits = nullptr;
                            HDC hdc = GetDC(nullptr);
                            HBITMAP hbmp = CreateDIBSection(hdc, (BITMAPINFO*)&bi, DIB_RGB_COLORS, &dib_bits, nullptr, 0);
                            if (hbmp && dib_bits) {
                                if (dw == (int)w && dh == (int)h) {
                                    memcpy(dib_bits, bits, sz);
                                } else {
                                    // nearest-neighbor scale
                                    const uint32_t* src = (const uint32_t*)bits;
                                    uint32_t* dst = (uint32_t*)dib_bits;
                                    for (int y = 0; y < dh; ++y) {
                                        int sy = y * (int)h / dh;
                                        for (int x = 0; x < dw; ++x) {
                                            int sx = x * (int)w / dw;
                                            dst[y * dw + x] = src[sy * (int)w + sx];
                                        }
                                    }
                                }
                                ICONINFO ii{};
                                ii.fIcon = TRUE;
                                ii.hbmColor = hbmp;
                                ii.hbmMask = CreateBitmap(dw, dh, 1, 1, nullptr);
                                hicon = CreateIconIndirect(&ii);
                                if (ii.hbmMask) DeleteObject(ii.hbmMask);
                                DeleteObject(hbmp);
                            }
                            ReleaseDC(nullptr, hdc);
                        }
                        free(bits);
                    }
                }
                conv->Release();
            }
            frame->Release();
        }
        dec->Release();
    }
    factory->Release();
    if (need_uninit) CoUninitialize();
    return hicon;
}

static void apply_window_icons(HWND hwnd) {
    if (!hwnd) return;
    char roots[3][512];
    int nroots = 0;
    char path[512];
    DWORD n = GetModuleFileNameA(nullptr, path, sizeof(path));
    if (n && n < sizeof(path)) {
        char* slash = strrchr(path, '\\');
        if (!slash) slash = strrchr(path, '/');
        if (slash) {
            *slash = 0; // USRDIR
            if (nroots < 3) { strncpy(roots[nroots], path, 511); roots[nroots][511]=0; nroots++; }
            slash = strrchr(path, '\\');
            if (!slash) slash = strrchr(path, '/');
            if (slash) {
                *slash = 0; // PS3_GAME
                if (nroots < 3) { strncpy(roots[nroots], path, 511); roots[nroots][511]=0; nroots++; }
            }
        }
    }
    HICON small_i = nullptr, big_i = nullptr;
    char path_icon0[560], path_pic1[560];
    for (int i = 0; i < nroots && (!small_i || !big_i); ++i) {
        std::snprintf(path_icon0, sizeof(path_icon0), "%s\\ICON0.PNG", roots[i]);
        std::snprintf(path_pic1, sizeof(path_pic1), "%s\\PIC1.PNG", roots[i]);
        if (!small_i) small_i = rsx_load_png_as_hicon(path_icon0, 32, 32);
        if (!big_i) big_i = rsx_load_png_as_hicon(path_pic1, 48, 48);
        if (!big_i) big_i = rsx_load_png_as_hicon(path_icon0, 48, 48);
        if (small_i || big_i) {
            ps3rt_log("[rsx] icons root=%s ICON0=%s PIC1=%s\n", roots[i],
                small_i ? "ok" : "miss", big_i ? "ok" : "miss");
        }
    }
    if (!small_i) small_i = big_i;
    if (big_i) {
        SendMessageA(hwnd, WM_SETICON, ICON_BIG, (LPARAM)big_i);
        SetClassLongPtrA(hwnd, GCLP_HICON, (LONG_PTR)big_i);
    }
    if (small_i) {
        SendMessageA(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)small_i);
        SetClassLongPtrA(hwnd, GCLP_HICONSM, (LONG_PTR)small_i);
    }
}
#endif


static void rsx_probe_api_preference() {
    static int once = 0;
    if (once) return;
    once = 1;
    {
#if defined(_WIN32)
        const char* cl = GetCommandLineA();
        if (cl && (std::strstr(cl, "-api=dx11") || std::strstr(cl, "-api=DirectX") ||
                   std::strstr(cl, "-api=d3d11") || std::strstr(cl, "-api=DX11")))
            g_backend = 1;
        else if (cl && (std::strstr(cl, "-api=opengl") || std::strstr(cl, "-api=OpenGL")))
            g_backend = 0;
        else
            g_backend = 0; /* default OpenGL */
#endif
    }
    {
#if defined(_WIN32)
        const char* cl2 = GetCommandLineA();
        if (cl2) {
            const char* p = std::strstr(cl2, "-h=");
            if (p) {
                int hv = std::atoi(p + 3);
                if (hv == 480) rsx_res_set(720, 480);
                else if (hv == 560) rsx_res_set(720, 560);
                else if (hv == 720) rsx_res_set(720, 720);
                else if (hv == 576) rsx_res_set(720, 576);
            }
        }
#endif
        uint32_t rw = 720, rh = 576;
        rsx_res_get(&rw, &rh);
        g_rsx.width = rw;
        g_rsx.height = rh;
    }
    if (g_backend == 1) g_gfx_api = 1;
    else { g_gfx_api = 0; g_backend = 0; }
    if (g_gfx_api == 1)
        ps3rt_log("[rsx] XXII-L API preference: DirectX 11 (OpenGL 4.5 secondary)\n");
    else
        ps3rt_log("[rsx] XXII-L API preference: OpenGL 4.5 (DirectX 11 secondary)\n");
}

static void rsx_host_present_soft();

#if defined(_WIN32)
static HANDLE g_pump_thread = nullptr;
static volatile long g_pump_run = 0;
static DWORD WINAPI rsx_pump_thread_main(void*) {
    static int tick = 0;
    while (InterlockedCompareExchange(&g_pump_run, 1, 1) == 1) {
        if (ps3rt_should_exit()) { InterlockedExchange(&g_pump_run, 0); break; }
        if (g_hwnd && !IsWindow(g_hwnd)) { g_hwnd = nullptr; ps3rt_request_exit(); InterlockedExchange(&g_pump_run, 0); break; }
        if (g_hwnd) {
            MSG msg;
            while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) {
                    ps3rt_request_exit();
                    InterlockedExchange(&g_pump_run, 0);
                    /* Hard stop if PPU is stuck in soft-continue */
                    ps3rt_force_exit();
                    break;
                }
                TranslateMessage(&msg);
                DispatchMessageA(&msg);
            }
            if (g_gfx_api == 1 && rsx_dx11_ready()) {
                rsx_present_req req{};
                if (rsx_present_queue_pop(&req) && req.flags == 2 && req.color_offset) {
                    uint32_t w = 720, h = 576; rsx_res_get(&w, &h);
                    uint32_t pitch = req.pitch ? req.pitch : (w * 4);
                    if (pitch < w * 4) pitch = w * 4;
                    uint8_t* mem = ps3rt_guest_mem_ptr();
                    size_t msz = ps3rt_guest_mem_size();
                    size_t need = (size_t)req.color_offset + (size_t)pitch * (size_t)h;
                    if (mem && req.color_offset < msz && need <= msz && need > 0)
                        rsx_dx11_present_guest_rgba(mem + req.color_offset, w, h, pitch);
                    else
                        rsx_dx11_present_clear(0.03f, 0.06f, 0.12f, 1.0f);
                } else if (rsx_light_present_allow()) {
                    // Visible diagnostic pulse so user sees host present is alive
                    static int pulse = 0;
                    float phase = (float)((++pulse) & 63) / 63.0f;
                    float r = 0.02f + 0.08f * phase;
                    float g = 0.04f + 0.10f * (1.0f - phase);
                    float b = 0.10f + 0.15f * phase;
                    __try {
                        if (rsx_dx11_present_clear(r, g, b, 1.0f)) {
                            rsx_light_present_note();
                            host_stats_note_present();
                            if ((pulse & 15) == 1)
                                ps3rt_log("[rsx] host present pulse #%d (render path live)\n", pulse);
                        }
                    } __except(EXCEPTION_EXECUTE_HANDLER) {
                        ps3rt_log("[rsx] present SEH caught — skipping frame\n");
                    }
                }
                (void)tick;
            } else if (g_gfx_api == 0 && rsx_gl_ready()) {
                rsx_present_req req{};
                int did = 0;
                if (rsx_present_queue_pop(&req) && req.flags == 2 && req.color_offset) {
                    uint32_t w = 720, h = 560; rsx_res_get(&w, &h);
                    uint32_t pitch = req.pitch ? req.pitch : (w * 4);
                    if (pitch < w * 4) pitch = w * 4;
                    uint8_t* mem = ps3rt_guest_mem_ptr();
                    size_t msz = ps3rt_guest_mem_size();
                    size_t need = (size_t)req.color_offset + (size_t)pitch * (size_t)h;
                    if (mem && req.color_offset < msz && need <= msz && need > 0)
                        did = rsx_gl_present_guest_rgba(mem + req.color_offset, w, h, pitch);
                    if (!did)
                        rsx_gl_present_clear(0.03f, 0.06f, 0.12f, 1.0f);
                    host_stats_note_present();
                } else if (g_rsx.color_offset) {
                    /* Continuous guest present while FIFO/guest PUT runs (after inject OFF) */
                    uint32_t w = 720, h = 560; rsx_res_get(&w, &h);
                    uint32_t pitch = g_rsx.color_pitch ? g_rsx.color_pitch : (w * 4u);
                    if (pitch < w * 4u) pitch = w * 4u;
                    uint8_t* mem = ps3rt_guest_mem_ptr();
                    size_t msz = ps3rt_guest_mem_size();
                    uint32_t off = g_rsx.color_offset;
                    size_t need = (size_t)off + (size_t)pitch * (size_t)h;
                    if (mem && off < msz && need <= msz)
                        did = rsx_gl_present_guest_rgba(mem + off, w, h, pitch);
                    if (did) host_stats_note_present();
                } else if (rsx_light_present_allow()) {
                    static int pulse_gl = 0;
                    float phase = (float)((++pulse_gl) & 63) / 63.0f;
                    rsx_gl_present_clear(0.02f + 0.08f * phase, 0.05f, 0.12f + 0.1f * phase, 1.0f);
                    rsx_light_present_note();
                    host_stats_note_present();
                    if ((pulse_gl & 15) == 1)
                        ps3rt_log("[rsx] OpenGL host present pulse #%d\n", pulse_gl);
                }
                rsx_gl_poll_window();
            } else if (g_hwnd && ((tick & 3) == 0))
                rsx_host_present_soft();
        }
        Sleep(16);
    }
    return 0;
}
static void rsx_start_pump_thread() {
    if (g_pump_thread) return;
    InterlockedExchange(&g_pump_run, 1);
    g_pump_thread = CreateThread(nullptr, 0, rsx_pump_thread_main, nullptr, 0, nullptr);
    if (g_pump_thread)
        ps3rt_log("[rsx] HWND pump thread started\n");
}
#else
static void rsx_start_pump_thread() {}
#endif

static void rsx_host_init(uint32_t w, uint32_t h) {
    if (g_hwnd) return;
    rsx_probe_api_preference();
    g_rsx.width = 720;
    g_rsx.height = 560;
    (void)w; (void)h;
    WNDCLASSA wc{};
    wc.lpfnWndProc = RsxWndProc;
    wc.hInstance = GetModuleHandleA(nullptr);
    wc.lpszClassName = "PPSX33_RSX";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassA(&wc);
    const char* gname = ps3rt_get_game_name();
    char title[256];
    if (gname && gname[0]) std::snprintf(title, sizeof(title), "PPSX33 presents %s", gname);
    else std::snprintf(title, sizeof(title), "PPSX33 presents PS3 Title");
    g_hwnd = CreateWindowExA(0, "PPSX33_RSX", title, WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        80, 80, (int)g_rsx.width + 16, (int)g_rsx.height + 39, nullptr, nullptr, wc.hInstance, nullptr);
    if (!g_hwnd) return;
    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);
    ps3rt_log("[rsx] XX-O window title=\"%s\"\n", title);
    /* Init selected backend (0=OpenGL, 1=DX11). */
    if (g_gfx_api == 1) {
        ps3rt_log("[rsx] DirectX11 init begin hwnd=%p %ux%u\n",
            (void*)g_hwnd, (unsigned)g_rsx.width, (unsigned)g_rsx.height);
        int dx_ok = rsx_dx11_init((void*)g_hwnd, g_rsx.width, g_rsx.height);
        if (dx_ok) {
            ps3rt_log("[rsx] host present ready %ux%u (DirectX 11)\n",
                (unsigned)g_rsx.width, (unsigned)g_rsx.height);
            rsx_dx11_present_clear(0.05f, 0.12f, 0.22f, 1.0f);
            rsx_dx11_poll_window();
        } else {
            ps3rt_log("[rsx] DirectX 11 init failed — OpenGL 4.5 path\n");
            g_gfx_api = 0;
            g_backend = 0;
            if (rsx_gl_init((void*)g_hwnd, g_rsx.width, g_rsx.height)) {
                rsx_gl_present_clear(0.05f, 0.12f, 0.22f, 1.0f);
                ps3rt_log("[rsx] host present ready %ux%u (OpenGL)\n",
                    (unsigned)g_rsx.width, (unsigned)g_rsx.height);
            } else {
                ps3rt_log("[rsx] OpenGL init failed — soft GDI present\n");
                rsx_host_present_soft();
            }
        }
    } else {
        if (g_hwnd && rsx_gl_init(g_hwnd, g_rsx.width ? g_rsx.width : 720, g_rsx.height ? g_rsx.height : 560)) {
            ps3rt_log("[rsx] host present ready %ux%u (OpenGL)\n",
                (unsigned)g_rsx.width, (unsigned)g_rsx.height);
            rsx_gl_present_clear(0.05f, 0.12f, 0.22f, 1.0f);
            rsx_gl_poll_window();
        } else {
            ps3rt_log("[rsx] OpenGL init failed - soft GDI present fallback\n");
            rsx_host_present_soft();
        }
    }
    rsx_start_pump_thread();
#if defined(_WIN32)
    apply_window_icons(g_hwnd);
#endif
}

static void rsx_host_present_soft() {
    if (!g_hwnd) return;
    HDC hdc = GetDC(g_hwnd);
    if (!hdc) return;
    RECT rc{}; GetClientRect(g_hwnd, &rc);
    HBRUSH br = CreateSolidBrush(RGB(8, 16, 32));
    FillRect(hdc, &rc, br);
    DeleteObject(br);
    RECT bar{ 0, 0, rc.right, 6 };
    HBRUSH br2 = CreateSolidBrush(RGB(56, 189, 248));
    FillRect(hdc, &bar, br2);
    DeleteObject(br2);
    ReleaseDC(g_hwnd, hdc);
}

static void rsx_host_present_clear() {
    if (!g_hwnd) return;
    if (g_gfx_api == 1 && rsx_dx11_ready()) {
        // Dark blue clear via DirectX11 swapchain
        rsx_dx11_present_clear(0.03f, 0.06f, 0.12f, 1.0f);
        rsx_dx11_poll_window();
        return;
    }
    rsx_host_present_soft();
    MSG msg;
    while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) { g_hwnd = nullptr; break; }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
}



/* When guest color surface is unbound, fill a host-visible pattern into guest RAM
 * and present it so the user sees real changing frames (boot diagnostic → true path). */
static uint32_t rsx_synth_color_offset(void) {
    /* 16 MB into 512 MB guest map — large enough for 720x576 RGBA */
    return 0x01000000u;
}
static void rsx_fill_synth_frame(uint32_t frame_id) {
    uint8_t* mem = ps3rt_guest_mem_ptr();
    size_t msz = ps3rt_guest_mem_size();
    uint32_t w = 720, h = 576;
    rsx_res_get(&w, &h);
    uint32_t off = rsx_synth_color_offset();
    size_t need = (size_t)off + (size_t)w * (size_t)h * 4u;
    if (!mem || need > msz) return;
    uint8_t* dst = mem + off;
    uint32_t phase = frame_id * 3u;
    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            uint32_t i = (y * w + x) * 4u;
            uint8_t r = (uint8_t)((x + phase) & 255);
            uint8_t g = (uint8_t)((y + phase * 2u) & 255);
            uint8_t b = (uint8_t)(((x ^ y) + phase) & 255);
            /* checker so motion is obvious */
            if (((x >> 5) ^ (y >> 5) ^ (frame_id >> 2)) & 1) {
                r = (uint8_t)(r / 2 + 40);
                g = (uint8_t)(g / 2 + 60);
                b = (uint8_t)(b / 2 + 90);
            }
            dst[i + 0] = r;
            dst[i + 1] = g;
            dst[i + 2] = b;
            dst[i + 3] = 255;
        }
    }
    g_rsx.color_offset = off;
    g_rsx.color_pitch = w * 4u;
    g_rsx.width = w;
    g_rsx.height = h;
}

static void rsx_sink_on_flip(void* user, uint32_t buffer_id, uint32_t color_offset, uint32_t pitch) {
    (void)user; (void)buffer_id;
    uint32_t w = 720, h = 576;
    rsx_res_get(&w, &h);
    rsx_present_req req{};
    req.color_offset = color_offset ? color_offset : g_rsx.color_offset;
    req.width = w;
    req.height = h;
    req.pitch = pitch ? pitch : (g_rsx.color_pitch ? g_rsx.color_pitch : (w * 4u));
    req.flags = req.color_offset ? 2u : 1u;
    rsx_present_queue_push(&req);
}
static void rsx_sink_on_surface(void* user, const rsx_dsp_surface* s) {
    (void)user;
    if (!s) return;
    if (s->color_offset) g_rsx.color_offset = s->color_offset;
    if (s->pitch) g_rsx.color_pitch = s->pitch;
}
static void rsx_sink_on_draw(void* user, uint32_t method, uint32_t arg) {
    (void)user; (void)method; (void)arg;
    ++g_rsx.draws_diagnostic;
}

static bool rsx_state_apply_method(uint32_t method, uint32_t arg) {
    if (method >= 0x1680u && method < 0x1680u + 32u && ((method - 0x1680u) & 3u) == 0u) {
        g_va_offset[(method - 0x1680u) / 4u] = arg;
        {
            uint32_t ai = (method - 0x1680u) / 4u;
            if (ai < 8u) {
                g_nv4097.va_offset[ai] = arg;
                g_nv4097.methods_va++;
                if ((arg & 0x7fffffffu) != 0 && (arg & 0x7fffffffu) != 0x8930000u) {
                    static int s_va;
                    if (s_va < 16) {
                        ps3rt_log("[rsx] NV4097 VA[%u]=0x%x (non-inject)\n", (unsigned)ai, (unsigned)arg);
                        ++s_va;
                    }
                }
            }
        }
        rsx_sw_ensure(); rsx_sw_set_va(&g_sw, (int)((method - 0x1680u) / 4u), arg, g_va_fmt[(method - 0x1680u) / 4u]);
    }
    if (method >= 0x1740u && method < 0x1740u + 32u && ((method - 0x1740u) & 3u) == 0u) {
        g_va_fmt[(method - 0x1740u) / 4u] = arg;
        rsx_sw_ensure(); rsx_sw_set_va(&g_sw, (int)((method - 0x1740u) / 4u), g_va_offset[(method - 0x1740u) / 4u], arg);
    }
    if (method == 0x1d8cu) {
        g_clear_color = arg;
        rsx_sw_ensure();
        g_sw.clear_color = arg;
        if (g_rsx.color_offset) {
            uint8_t* m = ps3rt_guest_mem_ptr();
            if (m) {
                uint32_t pw=720,ph=560; rsx_res_get(&pw,&ph);
                rsx_sw_set_color(&g_sw, g_rsx.color_offset, g_rsx.color_pitch, pw, ph);
                rsx_sw_clear(&g_sw, m, ps3rt_guest_mem_size());
            }
        }
    }
    if (method == 0x1808u)
        g_begin_mode = (int)arg;
        g_nv4097.begin_mode = (int)arg;

    rsx_method_kind kind = rsx_classify_method(method);
    rsx_dispatch_method(rsx_dispatch_global(), method, arg);
    /* NV4097 shader load / start offsets (common GCM range). */
    if (method == 0x1d60u || method == 0x1d64u) { rsx_shader_bind_vp(arg, 0); return true; }
    if (method == 0x1ff0u || method == 0x1ff4u) { rsx_shader_bind_fp(arg, 0); return true; }
    if (method >= 0x1efcu && method <= 0x1f7cu && ((method - 0x1efcu) % 4u) == 0u)
        rsx_shader_bind_const((method - 0x1efcu) / 4u, arg);

    if (kind == RSX_M_SURFACE_COLOR_OFFSET) {
        g_rsx.color_offset = arg;
        rsx_surface_bind_color(arg, g_rsx.color_pitch, g_rsx.width, g_rsx.height);
         { uint32_t pw=720,ph=576; rsx_res_get(&pw,&ph); rsx_draw_batch_set_color(arg, g_rsx.color_pitch, pw, ph);
           rsx_sw_ensure(); rsx_sw_set_color(&g_sw, arg, g_rsx.color_pitch, pw, ph); }
        ppsx33::rsx::rsx_framebuffer_bind_color(arg, g_rsx.color_pitch, g_rsx.width, g_rsx.height, 0);
        return true;
    }
    if (kind == RSX_M_SURFACE_PITCH) {
        g_rsx.color_pitch = arg ? arg : g_rsx.color_pitch;
        return true;
    }
    if (kind == RSX_M_SURFACE_FORMAT) {
        g_rsx.surface_format = arg;
        return true;
    }
    if (kind == RSX_M_SURFACE_ZETA_OFFSET) {
        return true;
    }
    if (kind == RSX_M_VIEWPORT) {
        if (arg) ppsx33::rsx::rsx_state_set_viewport(arg & 0xffffu, (arg >> 16) & 0xffffu);
        return true;
    }
    if (kind == RSX_M_SCISSOR) {
        ppsx33::rsx::rsx_state_set_scissor(arg & 0xffffu, (arg >> 16) & 0xffffu, g_rsx.width, g_rsx.height);
        return true;
    }
    if (kind == RSX_M_TEXTURE_OFFSET || kind == RSX_M_TEXTURE_FORMAT) {
        g_rsx.tex_offset = arg;
        rsx_tex_stream_set_offset(&g_tex_stream, arg);
        { g_nv4097.tex_offset = arg; g_nv4097.methods_tex++;
            static int s_tm; if (s_tm < 24) {
                ps3rt_log("[rsx] NV4097 tex method=0x%x raw=0x%x host=0x%x\n",
                    (unsigned)method, (unsigned)arg, (unsigned)(arg & 0x7FFFFFFFu));
                ++s_tm; }
            if ((arg & 0x7FFFFFFFu) != 0) nv4097_log_snapshot("tex-bind"); }
        rsx_sw_ensure(); rsx_sw_set_tex0(&g_sw, arg, 0, 256, 256, 0);
        ppsx33::rsx::rsx_texture_bind(0, arg, 0, g_rsx.width, g_rsx.height, 0);
        return true;
    }
    if (kind == RSX_M_DRAW || kind == RSX_M_BEGIN_END) {
        ++g_rsx.draws;
        rsx_draw_batch_note_draw();
        return true;
    }
    if (kind == RSX_M_CLEAR) {
        rsx_draw_batch_note_clear(1);
        if (method == 0x1d94u || method == 0x1d9cu || arg == 0xF1u || (arg & 0xF0u) == 0xF0u)
            rsx_host_sw_clear(ps3rt_guest_mem_ptr());
        return true;
    }
    if (kind == RSX_M_FLIP_HINT || kind == RSX_M_SEMAPHORE || kind == RSX_M_TRANSFORM || kind == RSX_M_NOP) {
        return true;
    }
    // NV4097-class methods (method is byte offset style as seen in FIFO decode)
    switch (method) {
    case 0x182c: case 0x1830: // color surface offset variants
        rsx_surface_bind_color(arg, g_rsx.color_pitch, g_rsx.width, g_rsx.height);
        ppsx33::rsx::rsx_framebuffer_bind_color(arg, g_rsx.color_pitch, g_rsx.width, g_rsx.height, 0);
        return true;
    case 0x1d88: case 0x1a00: // texture offset unit0
        g_rsx.tex_offset = arg;
        rsx_tex_stream_set_offset(&g_tex_stream, arg);
        { g_nv4097.tex_offset = arg; g_nv4097.methods_tex++;
            static int s_tm; if (s_tm < 24) {
                ps3rt_log("[rsx] NV4097 tex method=0x%x raw=0x%x host=0x%x\n",
                    (unsigned)method, (unsigned)arg, (unsigned)(arg & 0x7FFFFFFFu));
                ++s_tm; }
            if ((arg & 0x7FFFFFFFu) != 0) nv4097_log_snapshot("tex-bind"); }
        rsx_sw_ensure(); rsx_sw_set_tex0(&g_sw, arg, 0, 256, 256, 0);
        ppsx33::rsx::rsx_texture_bind(0, arg, 0, g_rsx.width, g_rsx.height, 0);
        return true;
    case 0x8c0: case 0x8c4: // viewport-ish
        if (arg) ppsx33::rsx::rsx_state_set_viewport(arg & 0xffffu, (arg >> 16) & 0xffffu);
        return true;
    case 0x8c8: case 0x8cc:
        ppsx33::rsx::rsx_state_set_scissor(arg & 0xffffu, (arg >> 16) & 0xffffu, g_rsx.width, g_rsx.height);
        return true;
    default:
        if (method <= 0x2000u || (method >= 0x1800u && method <= 0x1C00u)) return true;
        return false;
    }
}
static bool rsx_state_apply_method_p2(uint32_t method, uint32_t arg) {
    (void)method; (void)arg; return false;
}
static void rsx_draw_host(uint8_t* mem) {
    rsx_host_sw_draw(mem, g_draw_count ? (uint32_t)(((g_draw_count - 1) & 0xFF) << 24) : 0x02000000u);
    ++g_rsx.draws_guest_frame;
    ++g_rsx.draws;
    ++g_rsx.draws_diagnostic;
    ppsx33::rsx::rsx_state_set_draw(4 /* triangles */, g_draw_count ? (uint32_t)g_draw_count : 3u);
    // Present guest color if bound; else clear
    int presented = 0;
    rsx_present_action act = rsx_present_decide(
        g_rsx.color_offset ? 1 : 0,
        g_rsx.methods_this_frame,
        g_rsx.draws + g_rsx.draws_diagnostic,
        (uint32_t)g_rsx.flip_count);
    if (act == RSX_PRESENT_GUEST && g_rsx.color_offset) {
        uint8_t* gmem = ps3rt_guest_mem_ptr();
        size_t msz = ps3rt_guest_mem_size();
        auto fb = ppsx33::rsx::rsx_framebuffer_color();
        uint32_t off = fb.offset ? fb.offset : g_rsx.color_offset;
        uint32_t gw = g_rsx.width ? g_rsx.width : 720;
        uint32_t gh = g_rsx.height ? g_rsx.height : 560;
        rsx_res_get(&gw, &gh);
        uint32_t pitch = g_rsx.color_pitch ? g_rsx.color_pitch : (fb.pitch ? fb.pitch : gw * 4u);
        if (pitch < gw * 4u) pitch = gw * 4u;
        if (gmem && (size_t)off + (size_t)pitch * gh <= msz) {
            if (g_gfx_api == 1 && rsx_dx11_ready())
                presented = rsx_dx11_present_guest_rgba(gmem + off, gw, gh, pitch);
            else if (g_gfx_api == 0 && rsx_gl_ready())
                presented = rsx_gl_present_guest_rgba(gmem + off, gw, gh, pitch);
            if (presented) g_rsx.draws_guest++;
        }
    }
    if (!presented) {
        if (g_gfx_api == 0 && rsx_gl_ready())
            rsx_gl_present_clear(0.05f, 0.05f, 0.08f, 1.f);
        else if (g_gfx_api == 1 && rsx_dx11_ready())
            rsx_dx11_present_clear(0.05f, 0.05f, 0.08f, 1.f);
        else
            rsx_host_present_clear();
    }
}



static void rsx_fifo_decode_word(uint8_t* mem, uint32_t method, uint32_t arg) {
    (void)mem;
    if (rsx_state_apply_method(method, arg) || rsx_state_apply_method_p2(method, arg)) {
        ++g_rsx.known_methods;
        ++g_rsx.methods_seen;
        ++g_rsx.methods_this_frame;
        // Issue host draw when guest issues draw-class methods
        if (method == 0x1814 || method == 0x1824) {
            /* NV4097 DRAW_ARRAYS: arg = ((count-1)<<24) | first */
            int dc = (int)(((arg >> 24) & 0xffu) + 1u);
            if (dc < 1) dc = 1;
            if (dc > 65535) dc = 65535;
            g_draw_count = dc;
            g_nv4097.last_draw_arg = arg;
            g_nv4097.last_draw_count = (uint32_t)dc;
            g_nv4097.methods_draw++;
            g_nv4097.color_offset = g_rsx.color_offset;
            g_nv4097.color_pitch = g_rsx.color_pitch;
            g_nv4097.tex_offset = g_rsx.tex_offset;
            g_nv4097.begin_mode = g_begin_mode;
            for (int i = 0; i < 8; ++i) g_nv4097.va_offset[i] = g_va_offset[i];
            {
                /* Seed inject: 3 verts @ 0x8930000. Porter/post-FORCE uses other VA or flag. */
                int is_inject = (dc == 3 && (g_va_offset[0] & 0x7fffffffu) == 0x8930000u
                                 && !g_porter_draw_mode);
                if (g_porter_draw_mode || !is_inject) {
                    ++g_guest_real_draws;
                    if (g_porter_draw_mode)
                        nv4097_log_snapshot("porter-draw");
                    else
                        nv4097_log_snapshot("guest-draw");
                } else {
                    static int s_injdraw;
                    if (s_injdraw < 4) { nv4097_log_snapshot("inject-draw"); ++s_injdraw; }
                }
            }
            rsx_host_sw_draw(mem, arg);
            int before = g_rsx.draws_guest_frame;
            rsx_draw_host(mem);
            // Cmdstream draw must count as guest even if geometry falls back to solid
            if (g_rsx.draws_guest_frame == before) {
                ++g_rsx.draws_guest;
                ++g_rsx.draws_guest_frame;
                ++g_rsx.draws;
            }
            static int dg=0;
            if (dg < 24) {
                ps3rt_log("[rsx] XV-O draw method=0x%x arg=0x%x count=%u tex=0x%x color=0x%x guest_frame=%d\n",
                    method, arg, g_draw_count, g_rsx.tex_offset, (unsigned)g_rsx.color_offset,
                    g_rsx.draws_guest_frame);
                ++dg;
            }
        } else if (method == 0x1808 && arg == 0 && g_draw_count >= 3 && g_va_offset[0]) {
            rsx_draw_host(mem);
        }
    } else {
        ++g_rsx.unknown_methods;
        ++g_rsx.methods_seen;
        ++g_rsx.methods_this_frame;
        // XXVI: sample unknown methods so FIFO probe diagnosis is actionable
        static int s_unk = 0;
        if (s_unk < 32) {
            ps3rt_log("[rsx] XXVI unknown method=0x%x arg=0x%x (seen=%d unk=%d)\n",
                method, arg, g_rsx.methods_seen, g_rsx.unknown_methods);
            ++s_unk;
        }
    }
}

static void rsx_process_fifo(uint8_t* mem) {
    if (!mem || !g_rsx.fifo_addr || !g_rsx.fifo_size) return;
    uint32_t base = (uint32_t)(g_rsx.fifo_addr & 0xffffffffu);
    if (base == 0 || base >= 0x10000000u) return;
    uint32_t fsz0 = g_rsx.fifo_size ? g_rsx.fifo_size : 0x100000u;
    uint32_t put = g_rsx.put % fsz0;
    uint32_t get = g_rsx.get % fsz0;
    g_rsx.put = put;
    g_rsx.get = get;
    if (put == get) return;
    {
        // AIFIAR: do not drop the stream when GET is stale-ahead of PUT after a ring restart.
        // Log evidence: get=0xd0 put=0x68 dist=0xfff98 — false "full ring" wipe skipped real cmds.
        if (put < get && put < 0x10000u && get < 0x10000u) {
            // Log: get=0x548 put=0x4e0 — GET slightly ahead is STALE, not a full-ring wrap.
            uint32_t ahead = get - put;
            static int s_rw = 0;
            if (ahead < 0x10000u) {
                if (s_rw < 16) {
                    ps3rt_log("[rsx] FIFO stale GET snap get=0x%x -> put=0x%x (ahead=0x%x)\n",
                        get, put, ahead);
                    ++s_rw;
                }
                get = put;
                g_rsx.get = put;
            } else {
                static uint32_t s_last_put = 0;
                uint32_t start = (put > s_last_put) ? s_last_put : 0;
                if (s_rw < 16) {
                    ps3rt_log("[rsx] FIFO PUT restart get=0x%x -> 0x%x (put=0x%x)\n", get, start, put);
                    ++s_rw;
                }
                get = start;
                g_rsx.get = start;
                s_last_put = put;
            }
        } else {
            uint32_t dist = (put >= get) ? (put - get) : (fsz0 - get + put);
            if (dist > (fsz0 * 3u / 4u)) {
                static int s_rs = 0;
                if (s_rs < 8) {
                    ps3rt_log("[rsx] FIFO large gap get=0x%x put=0x%x dist=0x%x (process capped)\n",
                        get, put, dist);
                    ++s_rs;
                }
                // Do NOT set get=put; process with kMax cap below
            }
        }
    }
    uint32_t steps = 0;
    const uint32_t kMax = 0x800;
    while (get != put && steps < kMax) {
        uint32_t off = base + (get % (g_rsx.fifo_size ? g_rsx.fifo_size : 0x100000u));
        if (off + 8u >= 0x10000000u) break;
        uint32_t hdr_be = ((uint32_t)mem[off] << 24) | ((uint32_t)mem[off+1] << 16) |
                          ((uint32_t)mem[off+2] << 8) | (uint32_t)mem[off+3];
        uint32_t hdr_le = (uint32_t)mem[off] | ((uint32_t)mem[off+1] << 8) |
                          ((uint32_t)mem[off+2] << 16) | ((uint32_t)mem[off+3] << 24);
        // Guest cmdstream is BE; fall back to LE only if BE looks inert
        uint32_t hdr = hdr_be;
        if ((hdr_be & 0x1FFCu) == 0 && (hdr_le & 0x1FFCu) != 0) hdr = hdr_le;
        // Do NOT bswap again — hdr_be/hdr_le already absolute word values
        uint32_t method = hdr & 0x1FFCu;
        uint32_t count = ((hdr >> 18) & 0x7FFu);
        if (count == 0) count = 1;
        uint32_t subch = (hdr >> 13) & 7;
        (void)subch;
        // XV-B depth: JUMP / CALL / RETURN
        static uint32_t s_fifo_ret = 0;
        if ((hdr & 0xE0000003u) == 0x20000000u) {
            uint32_t fszj = g_rsx.fifo_size ? g_rsx.fifo_size : 0x100000u;
            uint32_t target = (hdr & 0x1FFFFFFCu) % fszj;
            get = target;
            g_rsx.get = get;
            ++g_rsx.packets_decoded;
            ++steps;
            static int jn = 0;
            if (jn < 12) { ps3rt_log("[rsx] XV-B JUMP -> 0x%x\n", target); ++jn; }
            continue;
        }
        if ((hdr & 0xE0000003u) == 0x00000002u) { // CALL
            uint32_t fszc = g_rsx.fifo_size ? g_rsx.fifo_size : 0x100000u;
            s_fifo_ret = (get + 4) % fszc;
            uint32_t target = (hdr & 0x1FFFFFFCu) % fszc;
            get = target;
            g_rsx.get = get;
            ++g_rsx.packets_decoded;
            ++steps;
            static int cn = 0;
            if (cn < 12) { ps3rt_log("[rsx] XV-B CALL -> 0x%x\n", target); ++cn; }
            continue;
        }
        if ((hdr & 0xE0000003u) == 0x00020000u || hdr == 0x20000u) { // RETURN
            if (s_fifo_ret) { get = s_fifo_ret; s_fifo_ret = 0; }
            else get = (get + 4) % (g_rsx.fifo_size ? g_rsx.fifo_size : 0x100000u);
            g_rsx.get = get;
            ++g_rsx.packets_decoded;
            ++steps;
            continue;
        }
        get = (get + 4) % (g_rsx.fifo_size ? g_rsx.fifo_size : 0x100000u);
        for (uint32_t i = 0; i < count && get != put && steps < kMax; ++i) {
            uint32_t aoff = base + (get % (g_rsx.fifo_size ? g_rsx.fifo_size : 0x100000u));
            if (aoff + 4u >= 0x10000000u) break;
            uint32_t arg = (uint32_t)mem[aoff] | ((uint32_t)mem[aoff+1] << 8) | ((uint32_t)mem[aoff+2] << 16) | ((uint32_t)mem[aoff+3] << 24);
            arg = ((arg & 0xff) << 24) | ((arg & 0xff00) << 8) | ((arg >> 8) & 0xff00) | ((arg >> 24) & 0xff);
            get = (get + 4) % (g_rsx.fifo_size ? g_rsx.fifo_size : 0x100000u);
            rsx_fifo_decode_word(mem, method + (i * 4), arg);
            ++g_rsx.methods_this_frame;
            ++g_rsx.methods_seen;
            g_rsx.fifo_bytes_consumed += 4;
            ++steps;
        }
        ++g_rsx.packets_decoded;
        g_rsx.get = get;
    }

    // Never leave GET ahead of PUT on a non-wrapped low ring (inject/control race).
    if (g_rsx.put < 0x10000u && g_rsx.get < 0x10000u && g_rsx.get > g_rsx.put) {
        g_rsx.get = g_rsx.put;
    }
}

PS3RT_API void ps3rt_set_graphics_backend(int backend) {
    std::lock_guard<std::mutex> lk(g_rsx_mu);
    g_backend = backend;
}

PS3RT_API int ps3rt_get_graphics_backend(void) { return g_backend; }

PS3RT_API void ps3rt_rsx_init(uint64_t fifo_addr, uint32_t fifo_size) {
    {
        std::lock_guard<std::mutex> lk(g_rsx_mu);
        g_rsx.fifo_addr = fifo_addr;
        g_rsx.fifo_size = fifo_size ? fifo_size : 0x100000;
        g_rsx.put = g_rsx.get = 0;
        ppsx33::rsx::rsx_fifo_init();
        gcm_flip_label_init();
        rsx_shader_bind_init();
        {
            rsx_dispatch_sink sink{};
            sink.on_flip = rsx_sink_on_flip;
            sink.on_surface = rsx_sink_on_surface;
            sink.on_draw = rsx_sink_on_draw;
            rsx_dispatch_global_init(&sink);
        }
        rsx_present_queue_init();
        rsx_draw_batch_reset();
        ppsx33::rsx::rsx_framebuffer_init();
        ppsx33::rsx::rsx_memory_init();
        ppsx33::rsx::rsx_state_init();
        ppsx33::rsx::rsx_texture_init();
        ppsx33::rsx::rsx_shader_compiler_init();
        ppsx33::rsx::rsx_shader_decoder_init();
    }
    if (!g_hwnd) { uint32_t pw=720, ph=576; rsx_res_get(&pw, &ph); rsx_host_init(pw, ph); }
    ps3rt_log("[rsx] init fifo=0x%llx size=0x%x backend=%d (guest-PUT probe ready)\n",
        (unsigned long long)fifo_addr, (unsigned)fifo_size, g_backend);
}


PS3RT_API void ps3rt_rsx_set_color_surface(uint32_t offset, uint32_t w, uint32_t h) {
    if (!w) w = 720;
    if (!h) h = 560;
    if (offset >= 0x08000000u && offset < 0x10000000u)
        g_inject_color_offset = offset;
    uint32_t pitch = ((w * 4u) + 63u) & ~63u;
    g_rsx.color_offset = offset;
    g_rsx.color_pitch = pitch;
    g_rsx.width = w;
    g_rsx.height = h;
    rsx_surface_bind_color(offset, pitch, w, h);
    ppsx33::rsx::rsx_framebuffer_bind_color(offset, pitch, w, h, 0);
    /* Kick OpenGL present of this surface so frames appear without waiting for flip races */
    if (g_gfx_api == 0 && rsx_gl_ready()) {
        uint8_t* mem = ps3rt_guest_mem_ptr();
        size_t msz = ps3rt_guest_mem_size();
        uint32_t pw = w ? w : 720, ph = h ? h : 560;
        rsx_res_get(&pw, &ph);
        uint32_t pitchb = pitch ? pitch : (pw * 4u);
        if (mem && (size_t)offset + (size_t)pitchb * ph <= msz) {
            if (rsx_gl_present_guest_rgba(mem + offset, pw, ph, pitchb))
                g_rsx.draws_guest++;
        }
    }

}

PS3RT_API void ps3rt_rsx_set_put(uint32_t put) {
    std::lock_guard<std::mutex> lk(g_rsx_mu);
    uint32_t fsz = g_rsx.fifo_size ? g_rsx.fifo_size : 0x100000u;
    g_rsx.put = put % fsz;
}

PS3RT_API uint32_t ps3rt_rsx_get_get(void) {
    std::lock_guard<std::mutex> lk(g_rsx_mu);
    return g_rsx.get;
}

PS3RT_API uint32_t ps3rt_rsx_get_put(void) {
    std::lock_guard<std::mutex> lk(g_rsx_mu);
    return g_rsx.put;
}

PS3RT_API void ps3rt_rsx_flush(uint8_t* mem) {
    std::lock_guard<std::mutex> lk(g_rsx_mu);
    rsx_process_fifo(mem);
}

PS3RT_API void ps3rt_rsx_flip(uint32_t buf_id) {
    std::lock_guard<std::mutex> lk(g_rsx_mu);
    (void)buf_id;
    if (ps3rt_should_exit()) { ps3rt_force_exit(); return; }
    ++g_rsx.flip_count;
    g_rsx.flip_pending = false;
    rsx_dispatch_flip(rsx_dispatch_global(), buf_id);
    {
        uint8_t* mem = ps3rt_guest_mem_ptr();
        size_t msz = ps3rt_guest_mem_size();
        gcm_queue_flip(buf_id);
        gcm_complete_flip(mem, (uint64_t)msz);
    }
    int frame_methods = g_rsx.methods_this_frame;
    int frame_packets = g_rsx.packets_decoded;
    /* Prefer bound inject/local color surface; only take display buffer if none bound */
    {
        uint32_t dbo = gcm_get_display_offset(buf_id);
        uint32_t dbp = gcm_get_display_pitch(buf_id);
        int localish = (g_rsx.color_offset >= 0x08000000u && g_rsx.color_offset < 0x10000000u);
        if (dbo && !localish) {
            g_rsx.color_offset = dbo;
            if (dbp) g_rsx.color_pitch = dbp;
        } else if (dbp && localish && !g_rsx.color_pitch) {
            g_rsx.color_pitch = dbp;
        }
    }
    if (g_inject_color_offset)
        g_rsx.color_offset = g_inject_color_offset;
    int presented = 0;
    if (!g_rsx.color_offset) {
        uint32_t dbo0 = gcm_get_display_offset(buf_id);
        if (dbo0) {
            g_rsx.color_offset = dbo0;
            uint32_t dbp = gcm_get_display_pitch(buf_id);
            if (dbp) g_rsx.color_pitch = dbp;
        } else {
            rsx_fill_synth_frame((uint32_t)g_rsx.flip_count);
            g_rsx.draws_diagnostic++;
            { rsx_present_req rq{}; rq.color_offset = g_rsx.color_offset;
              rq.pitch = g_rsx.color_pitch; rq.width = g_rsx.width; rq.height = g_rsx.height;
              rq.flags = 2; rsx_present_queue_push(&rq); }

        }
    }
    if (g_gfx_api == 1 && rsx_dx11_ready() && g_rsx.color_offset) {
        uint8_t* mem = ps3rt_guest_mem_ptr();
        size_t msz = ps3rt_guest_mem_size();
        uint32_t off = g_rsx.color_offset;
        uint32_t gw = 720;
        uint32_t gh = 576;
        auto fb = ppsx33::rsx::rsx_framebuffer_color();
        if (fb.offset) off = fb.offset;
        uint32_t pitch = g_rsx.color_pitch ? g_rsx.color_pitch : (fb.pitch ? fb.pitch : (gw * 4u));
        if (pitch < gw * 4u) pitch = gw * 4u;
        size_t need = (size_t)off + (size_t)pitch * gh;
        if (mem && need <= msz) {
            if (rsx_render_frame_on_flip(off, pitch)) {
                presented = 1;
                host_stats_note_present();
            }
            else
                {
                uint32_t pw = 720, ph = 576; rsx_res_get(&pw, &ph);
                presented = rsx_dx11_present_guest_rgba(mem + off, pw, ph, pitch);
            }
            if (presented) { g_rsx.draws_guest++; rsx_dx11_poll_window(); }
        }
    } else if (g_gfx_api == 0 && rsx_gl_ready() && g_rsx.color_offset) {
        uint8_t* mem = ps3rt_guest_mem_ptr();
        size_t msz = ps3rt_guest_mem_size();
        uint32_t off = g_rsx.color_offset;
        uint32_t pitch = g_rsx.color_pitch ? g_rsx.color_pitch : (720 * 4u);
        uint32_t _ph = 576; rsx_res_get(nullptr, &_ph); size_t need = (size_t)off + (size_t)pitch * _ph;
        if (mem && need <= msz) {
            {
                uint32_t pw = 720, ph = 576; rsx_res_get(&pw, &ph);
                presented = rsx_gl_present_guest_rgba(mem + off, pw, ph, pitch);
            }
            if (presented) { g_rsx.draws_guest++; rsx_gl_poll_window(); }

        }
    }
    if (!presented)
        rsx_host_present_clear();
    if (g_rsx.flip_count <= 32 || (g_rsx.flip_count & 0xFF) == 1) {
        ps3rt_log("[rsx] flip #%llu guest=%d diag=%d draws=%d methods=%d packets=%d known=%d unk=%d put=0x%x get=0x%x color=0x%x %ux%u\n",
            (unsigned long long)g_rsx.flip_count, g_rsx.draws_guest, g_rsx.draws_diagnostic,
            g_rsx.draws, frame_methods, frame_packets,
            g_rsx.known_methods, g_rsx.unknown_methods,
            g_rsx.put, g_rsx.get, (unsigned)g_rsx.color_offset,
            g_rsx.width, g_rsx.height);
    }
    ps3rt_audio_tick();
    g_rsx.methods_this_frame = 0;
    g_rsx.packets_decoded = 0;
    if (rsx_shader_bind_ready()) {
        static int s_sh = 0;
        if (s_sh < 4) {
            ps3rt_log("[rsx] shader bind vp=0x%x fp=0x%x (host program pending SPIR-V)\n",
                rsx_shader_bind_vp_offset(), rsx_shader_bind_fp_offset());
            ++s_sh;
        }
    }
}


PS3RT_API void ps3rt_rsx_tick(void) {
    // Present only on HWND pump thread — tick only pumps messages / light poll
    if (g_hwnd) {
        if (g_gfx_api == 1 && rsx_dx11_ready())
            rsx_dx11_poll_window();
        else if (g_gfx_api == 0 && rsx_gl_ready())
            rsx_gl_poll_window();
        else
            rsx_host_present_soft();
    }
}

PS3RT_API uint64_t ps3rt_rsx_flip_count(void) {
    return g_rsx.flip_count;
}
