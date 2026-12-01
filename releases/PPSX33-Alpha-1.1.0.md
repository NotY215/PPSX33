# PPSX33 Alpha 1.1.0

**Release title:** PPSX33 Alpha 1.1.0 | Unified Runtime and Graphics Backend Update  
**Previous version:** Alpha 1.0.4  
**Release channel:** Alpha / experimental  
**Platform:** Windows x64  
**Release date:** 2026-12-01

## Overview

PPSX33 Alpha 1.1.0 is a major architecture update compared with Alpha 1.0.4. It replaces the previous Vulkan-first graphics direction and modular runtime layout with two selectable graphics backends and a unified runtime. The release also advances RSX presentation, per-game configuration, filesystem/PSARC handling, and audio/video support infrastructure.

PPSX33 remains an experimental PlayStation 3 recompiler. A successful analysis, PPU lift, native build, runtime initialization, or visible window does not establish correct rendering or game playability. This note describes the repository's development state; it does not prove that a tested binary package has been published.

**Project website:** [PPSX33](https://ppsx33.xo.je/)  
**Repository:** [NotY215/PPSX33](https://github.com/NotY215/PPSX33)

## Highlights

### Graphics backend transition

The Vulkan-first path documented in 1.0.4 has been removed. The current runtime provides:

- **OpenGL 4.5** as the default graphics backend.
- **DirectX 11** as a selectable secondary backend.
- Guest RGBA color-surface upload and host presentation paths for both APIs.
- Backend selection through the per-game Modify application or runtime options.

The two backends share the runtime presentation architecture, but feature parity and complete RSX rendering are not established.

### Unified runtime

The previous modular runtime layout has been replaced by a unified runtime package:

| Component | Responsibility |
|---|---|
| `PPSX33.exe` | Qt 6 desktop host application |
| `ps3core.dll` | Host-side core, loading and recompiler support |
| `ps3rt.dll` | Unified game runtime, HLE, processor, RSX, graphics and audio services |
| `ps3rt.lib` | Runtime import library |
| `Modify.exe` | Per-game configuration and launcher |

The graphics backends are compiled into `ps3rt.dll`; separate graphics/runtime module DLLs are no longer the documented architecture.

### RSX and presentation progress

- Expanded FIFO draining and method-dispatch infrastructure.
- Additional surface, flip and guest color-buffer handling.
- A limited software rasterization baseline for supported guest geometry and texture input.
- Guest RGBA presentation through OpenGL 4.5 and DirectX 11.
- Additional texture-stream tracking and RSX state handling.

This is still partial RSX support. Full command coverage, complete shader translation, broad texture-format support and title-level rendering correctness remain in development.

### Per-game configuration with Modify.exe

A dedicated Qt 6 `Modify.exe` application is used beside each game executable. It provides:

- OpenGL 4.5 / DirectX 11 selection.
- 480p, 560p and 720p quality options.
- Controller mapping saved through `keymap.json`.
- Game executable discovery and launch controls.

### Filesystem, audio and video

- Expanded PSARC parsing, streaming and virtual-filesystem integration.
- Compressed-block handling for supported archive data.
- XVAG/VAG-related audio helper and runtime integration work.
- M2V stream helper infrastructure.
- Continued cellAudio and Windows audio integration.

Support remains format- and title-dependent; these additions do not imply complete media compatibility.

### Processor and HLE development

The runtime continues to expand PPU lifting and execution/recovery support, SPU interpreter and MFC infrastructure, LV2 syscall handling, PRX/NID integration, and GCM-related services. Coverage and correctness vary by subsystem and title.

## Version comparison

| Area | Alpha 1.0.4 | Alpha 1.1.0 |
|---|---|---|
| Default graphics | Vulkan 1.2 | OpenGL 4.5 |
| Alternate graphics | OpenGL 4.3 | DirectX 11 |
| Vulkan | Present | Removed |
| DirectX 11 | Removed | Selectable secondary backend |
| Runtime layout | Modular runtime components | Unified `ps3rt.dll` |
| Per-game setup | Earlier configuration workflow | Dedicated Qt 6 `Modify.exe` |
| RSX presentation | Vulkan-first path | Shared OpenGL / DirectX 11 guest-surface paths |
| Filesystem | Earlier PSARC support | Expanded parsing and streaming infrastructure |
| Media | Earlier runtime support | Additional XVAG/VAG and M2V helpers |

## Known limitations

- PPU translation coverage does not guarantee semantic correctness.
- LV2, PRX, NID and cell-library coverage remains partial.
- SPU, MFC/DMA and SPURS behavior is incomplete.
- RSX/GCM command coverage and guest shader execution remain incomplete.
- Texture formats, geometry paths and rendering state are only partially supported.
- Audio and video support require title-level validation.
- OpenGL and DirectX 11 behavior may differ.
- A game reaching runtime initialization does not mean it is playable.

## Upgrade notes

Users moving from Alpha 1.0.4 should note:

1. Vulkan is no longer a supported rendering option.
2. OpenGL 4.5 is now the default; DirectX 11 is the selectable alternative.
3. Use the unified `ps3rt.dll` and matching runtime files from the same build.
4. Use the matching `Modify.exe` for per-game graphics, quality and controller settings.
5. Do not mix runtime files or configuration tools from different PPSX33 versions.

## Validation and package status

Test each game and backend independently. Record the selected API, quality setting, source revision or package version, reproduction steps and runtime log when reporting an issue.

These release notes document the repository's development state. They do not, by themselves, mean an Alpha 1.1.0 binary archive has been built, tested, or published. Check the official project page or release entry for an actual download.

---

**PPSX33 — Toward PlayStation 3 to native Windows recompilation.**
