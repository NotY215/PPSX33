# PPSX33 Engineering notes

**Website:** [https://ppsx33.xo.je/](https://ppsx33.xo.je/)  
**Architecture:** [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)  
**Roadmap:** [ROADMAP.md](ROADMAP.md)  
**Structure:** [STRUCTURE.md](STRUCTURE.md)

## Host build

- CMake, Windows x64, **MSVC**, **Qt 6** Widgets (`find_package(Qt6 REQUIRED COMPONENTS Widgets)`).
- Qt install example: `aqt install-qt windows desktop 6.8.0 win64_msvc2022_64 -O C:\Qt` then add `C:\Qt\6.8.0\msvc2022_64\bin` to PATH.
- Output: `build/dist/PPSX33.exe`, `ps3core.dll`, **`ps3rt.dll`** (unified), `vulkan-1.dll`, logos, `runtime/` headers.
- Host version: **1.1.0-Alpha** (RC VERSIONINFO + `AppVersion.h`). `PPSX33.exe -version`

## Runtime model

Single **`ps3rt.dll`** contains HLE, RSX FIFO/device, Vulkan backend, present/draw, audio, shader bind. Game EXE links `ps3rt.lib` and loads `ps3rt.dll`.

## Game build path

1. Load **decrypted ELF** (legal/terms gate).
2. Decompile / lift → project `codebase/` then `output/src`.
3. MSVC `cl` / `link` via `vcvars64`; prefer prebuilt `ps3rt.dll` + `ps3rt.lib` + `runtime/*.h`.
4. Game EXE embeds the same **ppsx33-logo.ico** when present next to dist/output.

## RSX / present

- Control: PUT@0, REF@4, GET@8 (BE).
- Flip → display buffer offset → guest RGBA present or clear policy.
- Shader: `rsx_shader_bind_*` tracks VP/FP; host program body / SPIR-V still thin.

## Correctness env

| Variable | Effect |
|----------|--------|
| `PS3RT_STRICT_FAULT=1` | Halt on invalid PC |
| `PS3RT_INJECT_SEED=0` | Disable boot FIFO assist |

## Logging

Runtime logs: `GameName-YYYY-MM-DD_HH-MM-SS.txt` under USRDIR / Report tab. Assist draws and soft recovery are **diagnostic**.

## Graphics backends

| Backend | Status |
|---------|--------|
| Vulkan 1.1 | Default; true 1.1 instance (`apiVersion` 1.1); soft OpenGL fallback on loader/device failure |
| OpenGL 4.5 | Secondary; WGL compatibility profile + GLSL texture blit of guest RGBA; present_host path |
| # Texture stream | Shared offset/format state for SW + both backends |

API chosen in **Modify.exe** (not main UI). Runtime: `ps3rt_set_graphics_backend` (0=Vulkan, 1=OpenGL).

## Software raster path

`src/RSX/sw/rsx_sw_render.*` fills the guest color surface from FIFO draws (VA0 positions, optional VA1 UVs, tex0 sample). Host backends present that surface every frame. Default quality 560p (720×560) via resolution module.

## Texture stream + host present (#)

- `src/RSX/texture_stream/` — tracks NV4097 texture offsets (strips LOCAL/MAIN bit31); logs early binds.
- `src/RSX/present_host/` — `rsx_present_host_color_surface(backend, …)` presents guest RGBA via **OpenGL 4.5** or **Vulkan 1.1**.
- Wired from `rsx_device.cpp` after SW draws. PSARC virtual-open + query APIs live in `assets.cpp` / **ps3rt.dll** (no separate CLI).
