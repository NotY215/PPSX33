# PPSX33 Diagram Index

**Project:** [PPSX33](https://ppsx33.xo.je/)  
**Repository:** [NotY215/PPSX33](https://github.com/NotY215/PPSX33)

The primary implementation diagrams are maintained in [ARCHITECTURE.md](ARCHITECTURE.md). The asset/archive parsing flow is documented in [ASSET_PARSING.md](ASSET_PARSING.md).

PPSX33 is a **PlayStation 3 to native Windows recompiler**. Diagrams must show code analysis/lifting and native build/runtime integration. Do not label the project as a PS3 emulator or depict a full hardware-emulation pipeline.

## Diagram formats

| Format | Intended use |
|---|---|
| **Mermaid** | GitHub-rendered flowcharts, sequences, state and architecture diagrams |
| **PlantUML** | Component, activity and sequence diagrams |
| **Graphviz (DOT)** | Dependency and data-flow graphs |
| **D2** | Architecture and container topology |
| **Vega / Vega-Lite** | Measured metrics and charts; label illustrative data clearly |
| **WaveDrom** | Timing and handshake sketches |
| **Markmap** | Roadmap and documentation maps |
| **Kroki** | Optional rendering service for supported text diagram formats |

Other text-diagram tools may be used where useful, but Mermaid should be preferred for diagrams intended to render directly on GitHub.

## Recompiler pipeline (Graphviz)

```dot
digraph ppsx33_recompiler {
  rankdir=LR;
  input [label="Supported PS3 ELF / game input"];
  host [label="PPSX33 Qt 6 host"];
  core [label="ps3core.dll\nanalysis + PPU lifting"];
  generated [label="Generated native project"];
  compiler [label="MSVC compiler / linker"];
  exe [label="Native Windows game executable"];
  runtime [label="ps3rt.dll\nHLE + processor + RSX + media"];
  graphics [label="OpenGL 4.5 / DirectX 11"];
  input -> host -> core -> generated -> compiler -> exe -> runtime -> graphics;
}
```

## Asset lookup and PSARC flow (Mermaid)

```mermaid
flowchart TD
  Boot[Runtime starts] --> Root[Resolve game root]
  Root --> Scan[Scan for .psarc archives]
  Scan --> Header[Validate PSAR header and read TOC]
  Header --> Manifest[Read entry-0 filename manifest]
  Manifest --> Names[Associate names with TOC entries]
  Names --> Index[Keep archive and entry metadata]
  Guest[cellFs open request] --> HostPath[Try mapped host file first]
  HostPath -->|not found| Match[Normalize guest path and match PSARC entry]
  Index --> Match
  Match --> VFD[Create virtual archive file handle]
  VFD --> Cache[Read/decompress requested block into cache]
  Cache --> GuestMem[Copy requested bytes into guest memory]
```

## Rendering guidance

1. Prefer Mermaid for GitHub-visible documentation.
2. Keep source diagrams in Markdown code fences; avoid committing rendered binary images unless a generated asset is required.
3. Label incomplete paths as **partial**, **baseline**, or **planned** as appropriate.
4. Do not use lift percentage as a game compatibility or playability metric.
5. Distinguish guest-authored output from diagnostic/assist rendering.
6. Cross-check implementation claims against the current source and [ROADMAP.md](../ROADMAP.md).

## Related documents

- [ARCHITECTURE.md](ARCHITECTURE.md)
- [ASSET_PARSING.md](ASSET_PARSING.md)
- [ROADMAP.md](../ROADMAP.md)
- [STRUCTURE.md](../STRUCTURE.md)
