# PPSX33 roadmap

**Current host version:** 1.2.0-Alpha  
**Last reviewed:** 2026-12-01

Primary goal: **full PS3 → native Windows recompilation** (PPU lift + HLE + RSX host path). Not every title is playable yet.

## Current rendering architecture

PPSX33 currently supports two selectable Windows rendering backends, both compiled into the unified `ps3rt.dll`:

| Backend | Role | Current state |
|---|---|---|
| **OpenGL 4.5** | Default | WGL presentation path; guest RGBA upload and GLSL textured presentation |
| **DirectX 11** | Secondary | D3D11 device/swap chain; guest RGBA staging upload and back-buffer presentation |

Backend selection is performed by the per-game `Modify.exe` application or the runtime command-line option. The runtime defaults to OpenGL when no API option is supplied. The old separate runtime DLL layout is not the current architecture.

## Done / present in the current tree

| Item | Notes |
|---|---|
| Qt 6 host UI | Native C++ Widgets application |
| Unified `ps3rt.dll` | Runtime HLE, PPU/SPU support, RSX and host graphics presentation are built together |
| OpenGL 4.5 backend | Default backend; WGL context and guest RGBA presentation path |
| DirectX 11 backend | Selectable backend; D3D11 device, swap chain and guest RGBA upload path |
| Backend selection | `-api=opengl` / `-api=dx11`; OpenGL default |
| Modify.exe | Per-game API, quality, controller keymap and launch controls |
| RSX FIFO processing | FIFO drain, method classification and dispatch path |
| GCM presentation path | Flip/label and guest color-surface presentation plumbing |
| Software raster baseline | Limited guest VA0 triangle path with texture-unit-0 support |
| PSARC support | Parser, VFS integration and compressed-block support are present in the source tree |
| Audio runtime | cellAudio path with Windows audio integration |

## In progress

| Item | Notes |
|---|---|
| Title FIFO geometry | Expand multi-attribute and indexed draw handling on top of the current software raster path |
| Texture-stream coverage | Expand NV4097 texture method, offset, format and binding handling for the software rasterizer and both host backends |
| DirectX 11 presentation parity | Extend beyond the current guest RGBA staging/copy baseline |
| RSX method coverage | Implement and validate additional title-used methods and surface state |
| Guest shader execution | Complete shader decoding, translation, binding and execution behavior |
| Sticky recovery under game load | Re-test recovery behavior against current game logs and patch sets |
| SPU / SPURS depth | Expand interpreter, MFC and job-system compatibility based on title evidence |

## Planned

| Item | Notes |
|---|---|
| Full RSX draw pipeline | Broader geometry, vertex attributes, indexed draws, state and raster behavior |
| Complete texture/format handling | Expand guest format conversion, pitch, swizzle and texture binding |
| Deeper cellGcmSys / sysutil coverage | Driven by title traces and reproducible failures |
| Broader end-to-end validation | Build, launch, guest execution, graphics, audio and input tested together |

## Non-goals

- Shipping decryption keys or EBOOT decryptors.
- Bulk import of third-party emulator trees into the product tree.
- Claiming “playable” from lift success, window creation, or diagnostic rendering alone.

## Testing policy

Apply the complete relevant patch set, then validate end-to-end: host build → game build → runtime launch → inspect the resulting log and actual guest behavior. Record the backend and quality setting used. Do not claim a test passed unless it was run.

## Per-game Modify.exe

The prebuilt Qt 6 `Modify.exe` is shipped next to each game executable. It selects:

- Graphics backend: DirectX 11 or OpenGL 4.5.
- Quality height: 480, 560, or 720 (width remains 720).
- Controller bindings stored in `keymap.json`.

The runtime accepts `-nogui`, `-api=dx11` or `-api=opengl`, and `-h=` quality arguments. OpenGL is the default when no API option is specified.
