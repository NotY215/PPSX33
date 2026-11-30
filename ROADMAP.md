# PPSX33 roadmap

**Current host version:** 1.1.0-Alpha  

Primary goal: **full PS3 → native Windows recompilation** (lift + HLE + RSX host path). Not every title is playable yet.

## Done (recent)

| Vulkan backend removed | Replaced by DirectX 11 + OpenGL 4.5 only |
| PSARC manifest data_off fix | Absolute TOC offset + robust name inflate (# verify in log) |


| Item | Notes |
|------|--------|
| Qt6 host UI | Replaces former C# UI |
| Unified `ps3rt.dll` | No modular api/rsx/render/resolution split; no `-render` workbench |
| OpenGL 4.5 present | Clear + guest RGBA staging; 720×576 default |
| GCM flip/label + control GET@+8 | Display buffer → present color |
| FIFO drain/publish + method classify | Jump/call/return walk |
| Dispatch sink | Method → surface/viewport/flip → present queue |
| cellAudio ring parity | GetPortConfig + guest ring pull → XAudio2 |
| Sticky island table | Shared `ppu_island_table.h` + soft-continue re-rank |
| Version resource + game EXE icon | CMD/console `-version` |
| Shader **bind** path | VP/FP offset track; SPIR-V program body still planned |
| Software raster (`src/RSX/sw`) | Guest VA0 triangles + tex0 sample → color surface; OpenGL presents frames |
| OpenGL 4.5 guest present | WGL compatibility + GLSL blit; continuous pump when color_offset set |

| cellFs PSARC virtual-open wiring | Manifest names → entries[1..]; WAD/PS3_BE strip; ps3rt.dll query exports |
| texture_stream + present_host | Shared tex bind + unified GL/VK color present helpers |

## In progress

| Item | Notes |
|------|--------|
| Title FIFO geometry | Expand multi-attr / indexed draws on top of sw-rast |
| # tex_stream non-zero binds | Drive NV4097 offsets into SW + both backends |
| # present_host both backends | GL path live; VK path present when instance OK |
| Sticky recovery under GOW load | Re-test after full patch set |
| SPIR-V from guest ucode | Bind ready; compiler path next |
| DirectX 11 present path | Guest RGBA upload + swap chain (#) |

## Planned

| Item | Notes |
|------|--------|
| Fullscreen SPIR-V blit pipeline | Roadmap carry-over |
| Deeper cellGcmSys / sysutil | Title-driven |
| SPU / SPURS depth | Job assist exists; expand as needed |
| Deeper texture/format decode | Map NV4097 tex methods into sw + GL paths |

## Non-goals

- Shipping decryption keys or EBOOT decryptors  
- Bulk import of third-party emulator trees into the product tree  
- Claiming “playable” from lift success alone  

## Testing policy

Apply the full post-analysis patch series, then validate end-to-end (host build → game build → run log).

## Per-game Modify.exe

API (OpenGL/DX11 1.1 / OpenGL 4.5), quality (720/560/480), and play unlock are controlled by **Modify.exe** next to the game EXE — not the main UI.

## Modify.exe
Prebuilt Qt6 tool (same Qt as host). Discovers tagged game EXE, edits `keymap.json`, launches with `-nogui -api= -h=`.
