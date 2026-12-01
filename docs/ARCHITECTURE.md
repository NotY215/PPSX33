# PPSX33 Architecture

**Project site:** [https://ppsx33.xo.je/](https://ppsx33.xo.je/)  
**Repository:** [NotY215/PPSX33](https://github.com/NotY215/PPSX33)  
**Diagram index:** [DIAGRAMS.md](DIAGRAMS.md)  
**Asset parsing:** [ASSET_PARSING.md](ASSET_PARSING.md)

PPSX33 is a **PlayStation 3 to native Windows recompiler**. It analyses supported guest executable input, lifts supported PPU code for native compilation, and links the generated program with PPSX33 runtime services. It is not a full-console hardware emulator. The diagrams describe the implemented architecture and must not be read as claims of complete PS3 compatibility.

## 1. Recompiler system context

```mermaid
flowchart LR
  Input[Supported PS3 ELF / game input] --> Host[PPSX33 Qt 6 host]
  Host --> Core[ps3core.dll]
  Core --> Analysis[ELF analysis and PPU lifting]
  Analysis --> Project[Generated native project]
  Project --> MSVC[MSVC compiler and linker]
  MSVC --> Game[Native Windows game executable]
  Game --> Runtime[ps3rt.dll]
  Runtime --> HLE[LV2 / PRX / NID / cell services]
  Runtime --> Processor[PPU runtime and SPU interpreter]
  Runtime --> RSX[RSX and GCM support]
  RSX --> GL[OpenGL 4.5 default]
  RSX --> DX[DirectX 11 secondary]
  Runtime --> Media[Filesystem and audio services]
```

## 2. Components

| Component | Responsibility |
|---|---|
| `PPSX33.exe` | Qt 6 desktop host application and project workflow |
| `ps3core.dll` | ELF loading, analysis, PPU lifting and project/build support |
| Generated game executable | Native Windows executable containing generated guest-code integration |
| `ps3rt.dll` | Unified runtime: HLE, processor support, RSX/FIFO, presentation, filesystem and audio |
| `Modify.exe` | Per-game graphics API, quality, keymap and launch settings |
| `ps3rt.lib` | Runtime import library used by generated game builds |

The current build uses one unified runtime DLL. The older split `api`, `rsx`, `render`, and `resolution` runtime-module layout is not the active design.

## 3. Recompiler build and execution sequence

```mermaid
sequenceDiagram
  participant User
  participant Host as PPSX33.exe
  participant Core as ps3core.dll
  participant Build as MSVC
  participant Game as Native game EXE
  participant Runtime as ps3rt.dll
  User->>Host: Select supported input
  Host->>Core: Load, analyse and lift
  Core-->>Host: Generated native project
  Host->>Build: Compile and link
  Build-->>Host: Native Windows executable
  User->>Game: Launch generated executable
  Game->>Runtime: Initialize runtime services
  Runtime->>Runtime: PPU / SPU / HLE / RSX / filesystem / audio
```

## 4. Runtime services

```mermaid
flowchart TB
  Native[Generated native executable] --> PPU[Translated PPU code]
  PPU --> Memory[Guest memory model]
  PPU --> LV2[LV2 HLE]
  PPU --> PRX[PRX / NID services]
  SPU[SPU interpreter and MFC] --> Memory
  PRX --> Cell[cell* service implementations]
  Cell --> Pad[Controller / pad]
  Cell --> Audio[Audio]
  Cell --> FS[Filesystem]
  GCM[GCM control and FIFO] --> RSX[RSX method and surface handling]
  RSX --> Raster[Limited software raster path]
  Raster --> Surface[Guest RGBA color surface]
  Surface --> Backend{Selected host backend}
  Backend --> GL[OpenGL 4.5]
  Backend --> DX[DirectX 11]
```

## 5. Asset and archive access

```mermaid
flowchart TD
  Start[Runtime initialization] --> Root[Resolve game root]
  Root --> Scan[Find PSARC files]
  Scan --> Parse[Read PSARC header and TOC]
  Parse --> Manifest[Decode filename manifest where supported]
  Manifest --> Catalog[Build in-memory archive entry catalogue]
  Request[cellFs open] --> Host[Try mapped host path]
  Host -->|miss| Resolve[Match normalized guest path against catalogue]
  Catalog --> Resolve
  Resolve --> Handle[Create virtual PSARC file handle]
  Handle --> Block[Load requested block into cache]
  Block --> Guest[Copy bytes to guest memory]
```

The runtime asset path is primarily a filesystem/PSARC access mechanism, not a universal asset-format decoder. It discovers PSARC archives, parses their tables of contents, resolves guest paths to archive entries, and supplies requested bytes through CellFs-style operations. See [ASSET_PARSING.md](ASSET_PARSING.md) for exact behavior and current limitations.

## 6. Graphics backend behavior

OpenGL 4.5 is the default runtime backend. The implementation creates a WGL context, accepts guest RGBA surface data, uploads it to a texture, draws the presentation surface with GLSL, and swaps the window buffers.

DirectX 11 is the selectable secondary backend. It creates a D3D11 device and DXGI swap chain, uploads guest RGBA data through a staging texture, and presents through the swap chain. This is a baseline presentation path, not proof of complete RSX rendering parity with OpenGL.

The backends sit beneath the shared runtime presentation flow. They do not change the PPU recompiler, HLE, filesystem, or audio architecture.

## 7. RSX/FIFO path

```mermaid
flowchart LR
  Control[Guest PUT / GET control] --> FIFO[FIFO memory]
  FIFO --> Decode[Method decoding]
  Decode --> State[Surface and draw state]
  State --> Raster[Supported software raster operations]
  Raster --> Guest[Guest color surface]
  Guest --> Backend{Selected backend}
  Backend --> GL[OpenGL 4.5]
  Backend --> DX[DirectX 11]
  Assist[Diagnostic assist] -.-> Present[Host presentation]
```

A diagnostic/assist draw can demonstrate that the host presentation path is alive. It does not prove that guest-authored geometry, shaders, textures, or a complete title render correctly.

## 8. Correctness boundaries

- PPU decode/lift counts do not prove semantic equivalence.
- Successful compilation does not prove runtime correctness.
- A visible window or clear color does not prove guest graphics correctness.
- A guest RGBA upload does not prove complete RSX command or shader support.
- Archive enumeration does not prove every entry can be decompressed or interpreted.
- Game compatibility requires reproducible end-to-end testing under stated conditions.

## 9. Build artifacts

| Artifact | Role |
|---|---|
| `PPSX33.exe` | Qt 6 host application |
| `ps3core.dll` | Host-side core and lifting support |
| `ps3rt.dll` | Unified game runtime |
| `ps3rt.lib` | Runtime import library |
| `Modify.exe` | Per-game configuration and launcher |
| `runtime/` | Runtime headers staged for generated projects |
| `guest_image.bin` | Guest memory image when generated by the project workflow |

The root `CMakeLists.txt` is the authoritative build definition. Build output is staged under `build/dist/` by the current CMake configuration.

## 10. Related

- [ROADMAP.md](../ROADMAP.md)
- [STRUCTURE.md](../STRUCTURE.md)
- [ENGINEERING.md](../ENGINEERING.md)
- [DIAGRAMS.md](DIAGRAMS.md)
- [ASSET_PARSING.md](ASSET_PARSING.md)
- [README.md](../README.md)
