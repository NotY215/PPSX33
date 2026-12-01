# PPSX33 — Game Rendering Requirements

**Last updated:** 2026-12-01

This document describes the host requirements and current graphics options for running a recompiled game with the generated game executable and unified `ps3rt.dll`. It does not describe the development toolchain used to build PPSX33.

## Rendering backends

| Backend | API | Selection | Current implementation |
|---|---|---|---|
| **OpenGL** | **4.5** | Default | WGL context, guest RGBA texture upload, GLSL textured presentation and buffer swap |
| **DirectX 11** | **D3D11 / DXGI** | Selectable secondary backend | D3D11 device and swap chain, guest RGBA staging upload and back-buffer presentation |

The backend is selected per game by **Modify.exe**. The runtime also accepts the corresponding launch options:

- `-api=opengl`
- `-api=dx11`

OpenGL is selected when no explicit backend option is supplied. Both backends are compiled into the unified `ps3rt.dll`; a separate graphics-backend DLL is not part of the current runtime layout.

## Host platform

| Component | Requirement |
|---|---|
| Operating system | 64-bit Windows |
| CPU architecture | x64 |
| Graphics driver | A driver supporting OpenGL 4.5 for the default backend, or Direct3D 11 for the alternate backend |
| Runtime | The game executable's matching `ps3rt.dll` |
| Input | Keyboard and XInput support where used by the title |
| Game data | User-supplied title files that the user is legally authorized to run |

The repository's Windows build links the runtime against `opengl32`, `d3d11`, and `dxgi`. No separate graphics API loader is staged beside the game executable.

## Resolution and quality

Modify.exe exposes a 720-pixel output width with selectable output heights:

| Modify quality option | Output dimensions |
|---|---:|
| 480p | 720 × 480 |
| 560p | 720 × 560 |
| 720p | 720 × 720 |

The current Modify.exe interface selects **560p** by default. Runtime initialization also contains a 720 × 576 fallback/default state in the RSX device code; do not interpret that internal fallback as a Modify.exe quality option.

The selected dimensions are presentation settings. They do not imply that every game surface, framebuffer format, or guest rendering mode is fully supported.

## Graphics support limitations

The current graphics implementation is a development baseline:

- The RSX runtime processes selected FIFO/method and surface state.
- The software raster path handles a limited subset of guest geometry and texture input.
- Guest RGBA color surfaces can be presented through either host backend.
- OpenGL has a GLSL textured presentation path.
- The DirectX 11 path uploads guest RGBA through a staging texture and presents through its swap chain; the source currently documents its draw/copy path as a baseline that can be expanded.
- Full RSX command coverage, complete shader translation, broad texture-format support, and title-level rendering correctness are not implied.

A visible window, clear color, diagnostic assist draw, successful guest-surface upload, or PPU lift is not proof that a game's own graphics are correctly rendered or that the game is playable.

## Related documents

- [README.md](README.md) — project overview
- [ROADMAP.md](ROADMAP.md) — implementation status
- [STRUCTURE.md](STRUCTURE.md) — source and build layout
- [USER_MANUAL.md](USER_MANUAL.md) — user workflow

## Per-game Modify.exe

Modify.exe is a prebuilt Qt 6 application shipped next to the game executable. It provides:

- Graphics API selection: DirectX 11 or OpenGL 4.5.
- Quality selection: 480p, 560p, or 720p.
- Controller keymap editing through `keymap.json`.
- Game executable discovery and launch.

The main PPSX33 host UI does not own these per-game launch settings.
