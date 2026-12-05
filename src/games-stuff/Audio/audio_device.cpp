// WORK: cellAudio + host output + save helpers.

// XXV-I full depth: audio keepalive + save status family
// XXIV-A: audio open fail-once
// XXIII-W save-data surface
// XXIII-C audio path
// XXII-K: save lifecycle surface (create/list/load)
// XXII-F: audio ring / notify surface
// Phase XVI audio + XVIII PS3-native save (linked with ps3rt)
#define PS3RT_BUILD_DLL 1
#include <cmath>
#include <vector>
#include "ppu_runtime.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <mmsystem.h>
#include <xaudio2.h>
#include "audio_xvag.h"
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#endif

static int g_audio_inited = 0;
#if defined(_WIN32)
static int g_audio_open_failed = 0; // XXIV-A: fail once
static HWAVEOUT g_wo = nullptr;
static WAVEHDR g_wh[4]{};
static int16_t g_pcm[4][2048]; // 4 buffers x 1024 stereo frames
static int g_wh_idx = 0;
// XXVI: XAudio2 buffer path (preferred when available; waveOut remains fallback)
static IXAudio2* g_xa = nullptr;
static IXAudio2MasteringVoice* g_xa_master = nullptr;
static IXAudio2SourceVoice* g_xa_src = nullptr;
static std::vector<int16_t> g_last_pcm;
static size_t g_last_pcm_frames = 0;
static size_t g_pcm_play_pos = 0;


static int g_xa_ready = 0;
static int g_xa_failed = 0;
static int16_t g_xa_pcm[8][2048];
static int g_xa_idx = 0;
static uint32_t g_audio_block = 256;
static uint64_t g_audio_read_idx = 0;
static uint64_t g_port_addr = 0; // guest EA of ring (if known)
static uint64_t g_port_read_idx_addr = 0;
static uint32_t g_port_nch = 2;
static uint32_t g_port_nblocks = 8;
static uint32_t g_port_status = 0; /* 0 close 1 ready 2 run */
static const uint64_t k_audio_ring_ea = 0x0E100000ull;
static const uint64_t k_audio_ridx_ea = 0x0E0FFF00ull;

static int g_port_open = 0;
// G+K: ring + multi-port (up to 8)
static uint32_t g_ring_write = 0;
static uint32_t g_ring_read = 0;
static uint32_t g_ring_nblocks = 8;
static uint64_t g_notify_key = 0;
static int g_ports_active = 0;
static uint32_t g_port_flags[8] = {};
static uint32_t g_port_ring_w[8] = {};
static uint32_t g_port_ring_r[8] = {};
static int g_current_port = 0;

#endif

static char g_game_name[128] = "GOW3";
static char g_save_root[512] = {};

extern "C" {

PS3RT_API void ps3rt_set_game_name(const char* name) {
    if (!name || !name[0]) return;
    std::snprintf(g_game_name, sizeof(g_game_name), "%s", name);
    g_save_root[0] = 0;
}

PS3RT_API const char* ps3rt_get_game_name(void) {
    return g_game_name;
}

static void save_ensure_root() {
    if (g_save_root[0]) return;
#if defined(_WIN32)
    char docs[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_PERSONAL, nullptr, 0, docs)))
        std::snprintf(g_save_root, sizeof(g_save_root), "%s\\%s\\PS3_SAVEDATA", docs, g_game_name);
    else
        std::snprintf(g_save_root, sizeof(g_save_root), ".\\%s\\PS3_SAVEDATA", g_game_name);
    char path[512];
    std::snprintf(path, sizeof(path), "%s", g_save_root);
    for (char* p = path; *p; ++p) {
        if (*p == '\\' || *p == '/') {
            char ch = *p; *p = 0; CreateDirectoryA(path, nullptr); *p = ch;
        }
    }
    CreateDirectoryA(path, nullptr);
#else
    const char* home = getenv("HOME");
    std::snprintf(g_save_root, sizeof(g_save_root), "%s/Documents/%s/PS3_SAVEDATA", home ? home : ".", g_game_name);
#endif
    ps3rt_log("[save] root=%s (PS3-native only; no savestates)\n", g_save_root);
}

static void audio_queue_s16(const int16_t* samples, size_t nframes); // forward

static void audio_host_open() {
#if defined(_WIN32)
    if (g_xa_ready || g_wo || g_audio_open_failed) return; // XXIV-A: never retry after fail

    // XXVI: try XAudio2 first (cellAudio -> XAudio2 buffer path)
    if (!g_xa_failed && !g_xa_ready) {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        (void)hr;
        hr = XAudio2Create(&g_xa, 0, XAUDIO2_DEFAULT_PROCESSOR);
        if (SUCCEEDED(hr) && g_xa) {
            hr = g_xa->CreateMasteringVoice(&g_xa_master);
            if (SUCCEEDED(hr) && g_xa_master) {
                WAVEFORMATEX wfx{};
                wfx.wFormatTag = WAVE_FORMAT_PCM;
                wfx.nChannels = 2;
                wfx.nSamplesPerSec = 48000;
                wfx.wBitsPerSample = 16;
                wfx.nBlockAlign = 4;
                wfx.nAvgBytesPerSec = 48000 * 4;
                hr = g_xa->CreateSourceVoice(&g_xa_src, &wfx);
                if (SUCCEEDED(hr) && g_xa_src) {
                    g_xa_src->Start(0);
                    g_xa_ready = 1;
                    ps3rt_log("[audio] XXVI XAudio2 48kHz stereo source ready\n");
                }
            }
        }
        if (!g_xa_ready) {
            g_xa_failed = 1;
            if (g_xa_src) { g_xa_src->DestroyVoice(); g_xa_src = nullptr; }
            if (g_xa_master) { g_xa_master->DestroyVoice(); g_xa_master = nullptr; }
            if (g_xa) { g_xa->Release(); g_xa = nullptr; }
            ps3rt_log("[audio] XXVI XAudio2 init failed — falling back to waveOut\n");
        }
    }
    if (g_xa_ready) {
        int16_t tone[48000 / 30 * 2]; /* ~33ms softer boot beep */
        for (int i = 0; i < 48000 / 30; ++i) {
            int16_t s = (int16_t)(8000.0 * sin(2.0 * 3.14159265 * 440.0 * i / 48000.0));
            tone[i * 2] = s; tone[i * 2 + 1] = s;
        }
        audio_queue_s16(tone, 48000 / 30);
        ps3rt_log("[audio] XXVI XAudio2 prove-tone 440Hz ~33ms queued\n");
        return;
    }

    WAVEFORMATEX wfx{};
    wfx.wFormatTag = WAVE_FORMAT_PCM;
    wfx.nChannels = 2;
    wfx.nSamplesPerSec = 48000;
    wfx.wBitsPerSample = 16;
    wfx.nBlockAlign = 4;
    wfx.nAvgBytesPerSec = 48000 * 4;
    if (waveOutOpen(&g_wo, WAVE_MAPPER, &wfx, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        g_wo = nullptr;
        g_audio_open_failed = 1;
        static int once = 0;
        if (!once) {
            ps3rt_log("[audio] XXIV-A waveOutOpen failed — silent HLE (no further retries)\n");
            once = 1;
        }
        return;
    }
    for (int i = 0; i < 4; ++i) {
        std::memset(g_pcm[i], 0, sizeof(g_pcm[i]));
        g_wh[i].lpData = (LPSTR)g_pcm[i];
        g_wh[i].dwBufferLength = sizeof(g_pcm[i]);
        waveOutPrepareHeader(g_wo, &g_wh[i], sizeof(g_wh[i]));
    }
    ps3rt_log("[audio] G/K host waveOut 48kHz stereo ready (4 buffers)\n");
    {
        int16_t tone[48000 / 30 * 2]; /* ~33ms softer boot beep */
        for (int i = 0; i < 48000 / 30; ++i) {
            int16_t s = (int16_t)(8000.0 * sin(2.0 * 3.14159265 * 440.0 * i / 48000.0));
            tone[i * 2] = s; tone[i * 2 + 1] = s;
        }
        audio_queue_s16(tone, 48000 / 30);
        ps3rt_log("[audio] XXIV prove-tone 440Hz ~33ms queued\n");
    }
#endif
}

// Push interleaved stereo s16 samples to XAudio2 (preferred) or waveOut
static void audio_queue_s16(const int16_t* samples, size_t nframes) {
#if defined(_WIN32)
    if (!samples || nframes == 0) return;
    if (g_xa_ready && g_xa_src) {
        size_t left = nframes;
        const int16_t* src = samples;
        while (left > 0) {
            XAUDIO2_VOICE_STATE st{};
            g_xa_src->GetState(&st);
            if (st.BuffersQueued >= 8) break; // deeper queue = less stutter
            size_t cap = sizeof(g_xa_pcm[0]) / 4;
            size_t n = left < cap ? left : cap;
            std::memcpy(g_xa_pcm[g_xa_idx], src, n * 4);
            if (n < cap) std::memset((uint8_t*)g_xa_pcm[g_xa_idx] + n * 4, 0, (cap - n) * 4);
            XAUDIO2_BUFFER xb{};
            xb.AudioBytes = (UINT32)(n * 4);
            xb.pAudioData = (const BYTE*)g_xa_pcm[g_xa_idx];
            g_xa_src->SubmitSourceBuffer(&xb);
            g_xa_idx = (g_xa_idx + 1) & 7;
            src += n * 2;
            left -= n;
        }
        return;
    }
    if (!g_wo) return;
    size_t left = nframes;
    const int16_t* src = samples;
    while (left > 0) {
        WAVEHDR* h = &g_wh[g_wh_idx];
        if (h->dwFlags & WHDR_INQUEUE) {
            break;
        }
        size_t cap = sizeof(g_pcm[0]) / 4;
        size_t n = left < cap ? left : cap;
        std::memcpy(g_pcm[g_wh_idx], src, n * 4);
        if (n < cap) std::memset((uint8_t*)g_pcm[g_wh_idx] + n * 4, 0, (cap - n) * 4);
        h->dwBufferLength = (DWORD)(n * 4);
        waveOutWrite(g_wo, h, sizeof(*h));
        g_wh_idx = (g_wh_idx + 1) & 3;
        src += n * 2;
        left -= n;
    }
#else
    (void)samples; (void)nframes;
#endif
}


extern "C" int xvag_play_host(const uint8_t* data, size_t size, size_t max_frames) {
    if (!data || size < 64) return 0;
    xvag_info info{};
    if (!xvag_parse(data, size, &info) || !info.valid) return 0;
    if (max_frames == 0) max_frames = 48000; /* ~1s at 48k */
    if (max_frames > 48000 * 4) max_frames = 48000 * 4;
    std::vector<int16_t> pcm((size_t)max_frames * 2u);
    size_t frames = xvag_decode_s16(data, size, &info, pcm.data(), max_frames);
    if (!frames) {
        ps3rt_log("[audio] xvag_play_host decode 0 frames rate=%u\n", info.sample_rate);
        return 0;
    }
    /* Host mixer is 48k stereo. If source rate differs, simple nearest resample. */
    uint32_t src_rate = info.sample_rate ? info.sample_rate : 48000;
    if (src_rate == 48000) {
        audio_host_open();
        audio_queue_s16(pcm.data(), frames);
        g_last_pcm.assign(pcm.data(), pcm.data() + frames * 2);
        g_last_pcm_frames = frames;
        g_pcm_play_pos = 0;
    } else {
        size_t out_frames = (size_t)((uint64_t)frames * 48000ull / (uint64_t)src_rate);
        if (out_frames < 1) out_frames = 1;
        if (out_frames > 48000 * 4) out_frames = 48000 * 4;
        std::vector<int16_t> out(out_frames * 2);
        for (size_t i = 0; i < out_frames; ++i) {
            size_t src = i * src_rate / 48000;
            if (src >= frames) src = frames - 1;
            out[i * 2] = pcm[src * 2];
            out[i * 2 + 1] = pcm[src * 2 + 1];
        }
        audio_host_open();
        audio_queue_s16(out.data(), out_frames);
        g_last_pcm.assign(out.data(), out.data() + out_frames * 2);
        g_last_pcm_frames = out_frames;
        g_pcm_play_pos = 0;
        frames = out_frames;
    }
    static int s_play;
    if (s_play < 8) {
        ps3rt_log("[audio] xvag_play_host frames=%zu rate=%u->48k ch=%u queued\n",
                  frames, src_rate, info.channels);
        ++s_play;
    }
    return (int)frames;
}

PS3RT_API void ps3rt_audio_tick(void) {
    audio_host_open(); // XXIV-A once
#if defined(_WIN32)
    if (!g_audio_inited) return;
    if (g_port_open && g_port_addr && g_port_status >= 1) {
        uint8_t* mem = ps3rt_memory();
        const size_t msz = 512ull * 1024 * 1024;
        uint32_t nch = g_port_nch ? g_port_nch : 2;
        uint32_t block = g_audio_block ? g_audio_block : 256;
        uint32_t nblk = g_port_nblocks ? g_port_nblocks : 8;
        uint32_t frames = block > 256 ? 256 : block;
        uint64_t ridx = g_audio_read_idx % nblk;
        uint64_t ea = g_port_addr + ridx * (uint64_t)block * nch * 4u;
        if (mem && ea + (uint64_t)frames * nch * 4u <= msz) {
            static int16_t conv[256 * 8];
            const float* f = (const float*)(mem + ea);
            for (uint32_t i = 0; i < frames; ++i) {
                float L = f[i * nch + 0];
                float R = nch > 1 ? f[i * nch + 1] : L;
                if (L > 1.f) L = 1.f; if (L < -1.f) L = -1.f;
                if (R > 1.f) R = 1.f; if (R < -1.f) R = -1.f;
                conv[i * 2 + 0] = (int16_t)(L * 32767.f);
                conv[i * 2 + 1] = (int16_t)(R * 32767.f);
            }
            audio_queue_s16(conv, frames);
            g_audio_read_idx++;
            if (g_port_read_idx_addr && g_port_read_idx_addr + 8 <= msz) {
                uint8_t* rp = mem + g_port_read_idx_addr;
                uint64_t v = g_audio_read_idx;
                rp[0]=(uint8_t)(v>>56); rp[1]=(uint8_t)(v>>48); rp[2]=(uint8_t)(v>>40); rp[3]=(uint8_t)(v>>32);
                rp[4]=(uint8_t)(v>>24); rp[5]=(uint8_t)(v>>16); rp[6]=(uint8_t)(v>>8);  rp[7]=(uint8_t)v;
            }
            static int s_pull = 0;
            if (s_pull < 12) {
                ps3rt_log("[audio] ring pull ridx=%llu ea=0x%llx frames=%u\n",
                    (unsigned long long)g_audio_read_idx, (unsigned long long)ea, frames);
                ++s_pull;
            }
        }
    }
    if (g_xa_ready && g_xa_src) {
        XAUDIO2_VOICE_STATE st{};
        g_xa_src->GetState(&st);
        if (st.BuffersQueued == 0)
            g_xa_src->Start(0);
        if (st.BuffersQueued < 2) {
            static int16_t quiet[960 * 2];
            if (g_last_pcm_frames > 0 && !g_last_pcm.empty()) {
                size_t n = 960; /* 20ms @48k — continuous */
                if (g_pcm_play_pos >= g_last_pcm_frames) g_pcm_play_pos = 0;
                size_t left = g_last_pcm_frames - g_pcm_play_pos;
                if (n > left) n = left;
                if (n > 0) {
                    audio_queue_s16(g_last_pcm.data() + g_pcm_play_pos * 2, n);
                    g_pcm_play_pos += n;
                }
            } else {
                audio_queue_s16(quiet, 480);
            }
            /* continuous XVAG loop refill */
            static int s_k = 0;
            if (s_k < 6) {
                ps3rt_log("[audio] XAudio2 keepalive queued=%u\n", st.BuffersQueued);
                ++s_k;
            }
        }
        return;
    }
    if (!g_wo) return;
    // XXV-I: keep waveOut fed — underrun causes the single beep then silence
    int queued = 0;
    for (int i = 0; i < 4; ++i) if (g_wh[i].dwFlags & WHDR_PREPARED) {
        if (!(g_wh[i].dwFlags & WHDR_DONE)) ++queued;
    }
    if (queued < 2) {
        static int16_t quiet[960 * 2];
        if (g_last_pcm_frames > 0 && !g_last_pcm.empty()) {
                size_t n = 960;
                if (g_pcm_play_pos >= g_last_pcm_frames) g_pcm_play_pos = 0;
                size_t left = g_last_pcm_frames - g_pcm_play_pos;
                if (n > left) n = left;
                if (n > 0) {
                    audio_queue_s16(g_last_pcm.data() + g_pcm_play_pos * 2, n);
                    g_pcm_play_pos += n;
                }
            } else {
                audio_queue_s16(quiet, 480);
            }
            /* refill last XVAG window when underrunning */
        static int s_k = 0;
        if (s_k < 6) { ps3rt_log("[audio] XXV-I keepalive buffers (queued=%d)\n", queued); ++s_k; }
    }
#endif
}

PS3RT_API int ps3rt_audio_dispatch(PPUContext* c, uint32_t nid) {
    if (!c) return -1;
    // cellAudioInit
    if (nid == 0x0B168F92 || nid == 0x0B2A7777 || nid == 0x0E4DF449) {
        g_audio_inited = 1; audio_host_open();
        ps3rt_log("[audio] G/K cellAudioInit\n"); c->gpr[3] = 0; return 0;
    }
    // Port open / create / start
    if (nid == 0x5B1E2C73 || nid == 0x566966C0 || nid == 0x65C27676 || nid == 0x4129FE2C) {
        if (!g_audio_inited) { g_audio_inited = 1; audio_host_open(); }
        g_port_open = 1;
        g_port_status = 2; /* RUN */
        if (g_ports_active < 8) {
            g_current_port = g_ports_active;
            g_port_flags[g_ports_active] |= 1u;
            ++g_ports_active;
            static int spo=0; if(spo<8){ps3rt_log("[audio] G/K port open id=%d active=%d\n", g_current_port, g_ports_active);++spo;}
        }
        // r3 may be port id out; write 0
        if (c->gpr[3] && c->gpr[3] + 4 <= 512ull*1024*1024) {
            // leave; game usually passes out pointer in r4/r3
        }
        c->gpr[3] = 0; return 0;
    }
    // Port stop / quit
    if (nid == 0xDDC2AB95 || nid == 0x4129FE2A) {
        c->gpr[3] = 0; return 0;
    }
    // GetPortConfig — CellAudioPortConfig-ish layout (readIndex / status / nCh / nBlock / size / portAddr)
    if (nid == 0x07ADD381) {
        uint64_t out = c->gpr[4] ? c->gpr[4] : c->gpr[3];
        uint8_t* mem = ps3rt_memory();
        size_t msz = 512ull * 1024 * 1024;
        auto be32 = [](uint8_t* p, uint32_t v) {
            p[0]=(uint8_t)(v>>24); p[1]=(uint8_t)(v>>16); p[2]=(uint8_t)(v>>8); p[3]=(uint8_t)v;
        };
        auto be64 = [&](uint8_t* p, uint64_t v) {
            be32(p, (uint32_t)(v >> 32)); be32(p + 4, (uint32_t)v);
        };
        if (!g_port_addr) {
            g_port_addr = k_audio_ring_ea;
            g_port_read_idx_addr = k_audio_ridx_ea;
            g_port_nch = 2;
            g_port_nblocks = g_port_nblocks ? g_port_nblocks : 8;
            g_port_status = 1; /* READY */
            g_audio_read_idx = 0;
            if (mem && g_port_read_idx_addr + 8 <= msz)
                be64(mem + g_port_read_idx_addr, 0);
        }
        if (mem && out && out + 48 <= msz) {
            uint32_t port_size = g_port_nblocks * g_audio_block * g_port_nch * 4u; /* float samples */
            be64(mem + out + 0, g_port_read_idx_addr);
            be32(mem + out + 8, g_port_status);
            be32(mem + out + 12, 0);
            be64(mem + out + 16, g_port_nch);
            be64(mem + out + 24, g_port_nblocks);
            be32(mem + out + 32, port_size);
            be32(mem + out + 36, 0);
            be64(mem + out + 40, g_port_addr);
            static int s_cfg = 0;
            if (s_cfg < 8) {
                ps3rt_log("[audio] GetPortConfig nch=%u nblk=%u port=0x%llx ridx=0x%llx size=%u\n",
                    g_port_nch, g_port_nblocks,
                    (unsigned long long)g_port_addr, (unsigned long long)g_port_read_idx_addr, port_size);
                ++s_cfg;
            }
        }
        c->gpr[3] = 0; return 0;
    }
    // AddData / Add2chData — r3=port, r4=src EA, r5=samples count
    if (nid == 0x2B9BD9AD || nid == 0x377E0CD9) {
        uint64_t src = c->gpr[4];
        uint32_t nsamp = (uint32_t)c->gpr[5];
        uint8_t* mem = ps3rt_memory();
        if (mem && src && nsamp > 0 && src + (uint64_t)nsamp * 4 <= 512ull*1024*1024) {
            if (nsamp > 4096) nsamp = 4096;
            // guest often float32 planar or interleaved float — try detect:
            // HLE: treat as interleaved float [-1,1] stereo and convert
            const float* f = (const float*)(mem + src);
            static int16_t conv[8192];
            uint32_t nframes = nsamp; // treat nsamp as frames for Add2ch
            if (nid == 0x2B9BD9AD) nframes = nsamp; // may be total samples
            if (nframes > 4096) nframes = 4096;
            for (uint32_t i = 0; i < nframes * 2 && i < 8192; ++i) {
                float x = f[i];
                if (x > 1.f) x = 1.f; if (x < -1.f) x = -1.f;
                conv[i] = (int16_t)(x * 32767.f);
            }
            audio_queue_s16(conv, nframes);
            static int s_add = 0;
            if (s_add < 8) {
                int pid = g_current_port & 7;
            g_port_ring_w[pid] = (g_port_ring_w[pid] + 1) & 15;
            g_ring_write = (g_ring_write + 1) % (g_ring_nblocks ? g_ring_nblocks : 8);
            ps3rt_log("[audio] G/K AddData port=%d frames=%u ring_w=%u\n", pid, nframes, g_port_ring_w[pid]);
                ++s_add;
            }
        }
        c->gpr[3] = 0; return 0;
    }
    // SetNotifyEventQueue / CreateNotifyEventQueue
    if (nid == 0xC20EE39D || nid == 0x2BEF9CDE) {
        g_notify_key = c->gpr[3];
        static int s_nq = 0;
        if (s_nq < 6) { ps3rt_log("[audio] G/K SetNotifyEventQueue key=0x%llx\n", (unsigned long long)g_notify_key); ++s_nq; }
        c->gpr[3] = 0; return 0;
    }
    // XXV-I: any other audio NID — success so titles continue
    static int s_au = 0;
    if (s_au < 16) { ps3rt_log("[audio] XXV-I nid=0x%08X -> OK\n", nid); ++s_au; }
    c->gpr[3] = 0;
    return 0;
}

static int save_write_file(const char* dir_name, const char* file_name, const void* data, size_t len) {
    save_ensure_root();
    char dir[600], path[700];
#if defined(_WIN32)
    std::snprintf(dir, sizeof(dir), "%s\\%s", g_save_root, dir_name ? dir_name : "SLOT0");
    CreateDirectoryA(dir, nullptr);
    std::snprintf(path, sizeof(path), "%s\\%s", dir, file_name ? file_name : "PARAM.SFO");
#else
    std::snprintf(dir, sizeof(dir), "%s/%s", g_save_root, dir_name ? dir_name : "SLOT0");
    std::snprintf(path, sizeof(path), "%s/%s", dir, file_name ? file_name : "PARAM.SFO");
#endif
    FILE* f = std::fopen(path, "wb");
    if (!f) { ps3rt_log("[save] write fail %s\n", path); return -1; }
    if (data && len) std::fwrite(data, 1, len, f);
    std::fclose(f);
    ps3rt_log("[save] wrote %s (%zu bytes)\n", path, len);
    return 0;
}

PS3RT_API int ps3rt_save_dispatch(PPUContext* c, uint32_t nid) {
    if (!c) return -1;
    save_ensure_root();
    // P: lifecycle — create / list / load / save / delete / exists
    // create / save (PARAM.SFO + slot)
    if (nid == 0x04C06FC2 || nid == 0x21CCD0B0 || nid == 0xEDB7727B ||
        nid == 0x95AEBDAB || nid == 0x52CBC4FC) {
        uint8_t buf[256] = {};
        std::memcpy(buf, "\0PSF", 4);
        std::snprintf((char*)buf + 0x14, 64, "%s", g_game_name);
        save_write_file("SLOT0", "PARAM.SFO", buf, sizeof(buf));
        save_write_file("SLOT0", "ICON0.PNG", nullptr, 0);
        static int s_sv = 0;
        if (s_sv < 12) { ps3rt_log("[save] P create/save nid=0x%08X -> %s\\SLOT0\n", nid, g_save_root); ++s_sv; }
        c->gpr[3] = 0; return 0;
    }
    // load / open
    if (nid == 0xF6488C08 || nid == 0x39D6C2BB || nid == 0x24793432) {
        static int s_ld = 0;
        if (s_ld < 12) { ps3rt_log("[save] P load/open nid=0x%08X from %s\n", nid, g_save_root); ++s_ld; }
        c->gpr[3] = 0; return 0;
    }
    // list / getdir / enumerate — report 1 slot
    if (nid == 0x21965478 || nid == 0x1AF0148E || nid == 0xEDC97180) {
        uint64_t out = c->gpr[3];
        // if pointer, write count=1
        uint8_t* mem = ps3rt_memory();
        if (mem && out && out + 4 <= 512ull*1024*1024) {
            mem[out] = 0; mem[out+1] = 0; mem[out+2] = 0; mem[out+3] = 1;
        }
        static int s_ls = 0;
        if (s_ls < 8) { ps3rt_log("[save] P list/enum nid=0x%08X slots=1\n", nid); ++s_ls; }
        c->gpr[3] = 0; return 0;
    }
    // delete
    if (nid == 0x48418D11 || nid == 0x27978D77) {
        static int s_dl = 0;
        if (s_dl < 8) { ps3rt_log("[save] P delete nid=0x%08X\n", nid); ++s_dl; }
        c->gpr[3] = 0; return 0;
    }
    // stat / get size / exists — success empty
    if (nid == 0x5CB9BCFF || nid == 0x22AC00B8 || nid == 0x8B7B4BF8) {
        c->gpr[3] = 0; return 0;
    }
    // XXV-I: autosave / done / status family
    if (nid == 0xC14FC694 || nid == 0x4A2CE2D8 || nid == 0x8B7FE88C ||
        nid == 0x1B8D4287 || nid == 0x2CBE6454) {
        static int s_as = 0;
        if (s_as < 10) { ps3rt_log("[save] XXV-I status/autosave nid=0x%08X\n", nid); ++s_as; }
        c->gpr[3] = 0; return 0;
    }
    static int s_svu = 0;
    if (s_svu < 12) { ps3rt_log("[save] XXV-I unknown nid=0x%08X -> OK\n", nid); ++s_svu; }
    c->gpr[3] = 0;
    return 0;
}

PS3RT_API void ps3rt_save_boot_notice(void) {
    save_ensure_root();
}

} // extern "C"
