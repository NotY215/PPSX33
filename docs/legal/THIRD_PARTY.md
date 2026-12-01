# PPSX33 Third-Party Software and Assets

PPSX33 uses or references the following categories of third-party material. This document is informational; each component remains under its own license.

## Build and host toolchains

- Microsoft Visual C++ / Windows SDK (user-installed)
- Qt 6 Widgets
- CMake

## Graphics and runtime dependencies

- **OpenGL 4.5** through the Windows OpenGL/WGL interfaces (default graphics backend).
- **Direct3D 11 / DXGI** (selectable secondary graphics backend).
- **XAudio2** and Windows audio libraries used by the runtime.

Both graphics backends are compiled into the unified `ps3rt.dll`. The game package does not require a separately staged graphics API loader from this project.

## Documentation and process

External documentation sites (Microsoft Learn, Khronos, and relevant API documentation) are referenced for APIs; no proprietary text is redistributed.

## Game data

No game binaries, keys, or copyrighted assets are included in this repository. Users supply their own lawfully obtained input files and related game data.

See also [NOTICE](NOTICE) and the root [LICENSE](../../LICENSE).
