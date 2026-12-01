# PPSX33 Developer Guide

<p align="center"><img src="https://raw.githubusercontent.com/NotY215/PPSX33/main/assets/ppsx33-logo.png" alt="PPSX33 circular logo" width="120" /></p>


This guide describes the repository layout, development workflow, and implementation responsibilities for contributors.

## Architecture overview

| Component | Location | Responsibility |
| --- | --- | --- |
| ELF loader | `src/core/loaders/elf_loader.cpp`, `src/core/loaders/elf_loader.h` | Parse ELF64 big-endian PowerPC64 inputs and load guest images |
| PPU lifter | `src/processor/PPU/ppu_lifter.cpp`, `src/processor/PPU/ppu_lifter.h` | Decode guest PPU instructions and emit translated code |
| Project/build driver | `src/core/project.cpp`, `src/core/project.h` | Manage project files, invoke lifting, and coordinate host builds |
| Core API | `src/core/ps3core.h`, `src/core/ps3core_api.cpp` | Public native interface consumed by frontends |
| Runtime | `src/processor/PPU/ppu_runtime.h`, `src/core/hle_kernel.cpp` | Guest memory, CPU state helpers, log, and HLE runtime |
| SPU runtime | `src/processor/SPU/spu_interpreter.cpp` | SPU context, ISA step, mailboxes, and MFC; SPURS coverage remains partial |
| RSX runtime | `src/RSX/rsx_device.cpp`, `src/RSX/rsx_fifo.cpp` | FIFO/method processing and guest-surface presentation through OpenGL 4.5 (default) or DirectX 11 (secondary); not a complete RSX implementation |
| CLI | `src/cli/ps3_cli.cpp` | Command-line entry point for project processing |
| Synthetic tests | `tests/make_test_elf.py` | Generate a small PPC64 ELF for pipeline regression tests |
| PS3 sample | `tests/games/pong/pong.c` | PSL1GHT-based PS3 sample for the optional target toolchain pipeline |

## Build environment

Windows development uses a 64-bit MSVC toolchain with the Desktop development with C++ workload, a Windows SDK, CMake, and Qt 6 Widgets. The root build requires CMake 3.20 or later. Validate toolchain changes with a clean configure/build and the repository smoke test. See [Compiler Setup](../Compilers-files/README.md).

Build from the repository root in a Visual Studio developer command prompt:

```bat
scripts\build_all.bat
```


## Alpha packaging and release validation


Before publishing a binary archive, validate the exact archive on a clean Windows machine. Audit each included image, icon, font, runtime library, and other third-party artifact for provenance, redistribution permission, and required notices; repository presence does not establish a license. Audit each included image, icon, font, runtime library, and other third-party artifact for provenance, redistribution permission, and required notices; do not assume repository presence establishes a license. Check that the GUI starts, `ps3_cli.exe --help` returns its usage text, and the synthetic smoke test passes. If a check has not been run, identify it as unverified. Confirm all bundled third-party binaries can legally be redistributed.

## Test workflow

Run the synthetic smoke test after changes to the loader, lifter, runtime, project driver, or build pipeline.

Windows:

```bat
scripts\run_smoke_test.bat
```

Linux, macOS, or a compatible MSYS environment:

```sh
bash scripts/run_smoke_test.sh
```

The test creates a synthetic PPC64 ELF and expects the generated program to print `OK`. Record commands and results accurately. This test does not establish compatibility with commercial games.

The optional Pong workflow uses `scripts/build_pong_recompile.bat` or `scripts/build_pong_recompile.sh` and requires a compatible PSL1GHT toolchain plus a built PPSX33 CLI.

## Runtime header layout and maintenance

The PPU runtime is split into the following headers. All must remain available to the compiler and be copied into generated build output by the project build driver:

| File | Responsibility |
| --- | --- |
| `src/processor/PPU/ppu_runtime.h` | Thin public include wrapper for the runtime core and execution loop |
| `src/processor/PPU/ppu_runtime_core.h` | Shared PPU context and common runtime definitions |
| `src/processor/PPU/ppu_runtime_core_a.h` | First group of runtime helper definitions |
| `src/processor/PPU/ppu_runtime_core_b.h` | Additional memory, XER, condition-register, and FPSCR helpers |
| `src/processor/PPU/ppu_runtime_run.h` | PPU chunk dispatch, external-call recovery, and null-loop escape logic |
| `src/core/hle_kernel.cpp` | Guest memory setup, LV2/HLE support, SPU API paths, and GCM state handling |
| `src/RSX/rsx_device.cpp` and `src/RSX/Backends/` | RSX device integration and the OpenGL 4.5 / DirectX 11 host presentation backends |
| `src/processor/SPU/spu_interpreter.cpp` | SPU interpreter and MFC support |

Do not restore the older single-header runtime as a routine fix. If a header is moved, renamed, or added, update `src/core/project.cpp` so every required runtime file is copied into the generated project output, then run the smoke test and a clean build.

## Runtime milestone status

Use the current [roadmap](../ROADMAP.md) as the source of truth for runtime and playability milestones. Phases I–XIX are **testing**; packaging XX-A…G and runtime playability XX-H…O are **done in tree**. Milestone labels describe engineering work, not verified commercial-game compatibility.

The runtime contains experimental GCM/HLE, PPU recovery, SPU interpreter/MFC/SPURS, cellFs/PSARC, audio, and RSX present paths. These are incomplete compatibility layers. Recovery logic may redirect control flow, and a translated instruction count does not establish semantic correctness or playability. Record exact logs and tests when making claims about guest behavior.


## GUI workflow, status, and cancellation

The GUI creates projects beneath `build/dist/projects/<name>/` with `input/`, `codebase/`, and `output/` directories. **Load ELF** accepts a decrypted ELF only. Decompilation writes generated C++ plus `lift_report.txt` and `analysis_report.txt` into `codebase/`. The build driver stages runtime and game sources under `output/src/`, invokes the configured host toolchain, and writes output binaries and reports beneath `output/`.

Build progress in the GUI is inferred by comparing object-file timestamps while the build is running. It is an advisory estimate, not authoritative compiler progress. A successful operation should display an operation-specific success state; failed and stopped operations should remain distinct in the log/status.

The Stop/Cancel control has context-sensitive behavior: it stops the launched game while a game process is active, and during a build it asks for confirmation before calling the native build-cancel API. The GUI's cancelled-build path removes generated `input/`, `codebase/`, and `output/` folders and clears the active project, so the user must reload the ELF. Do not describe Decompile as cancellable: the current GUI calls the native lift API synchronously and has no matching cancellation API for it. The native build cancellation flag is cooperative and should be tested against actual compiler subprocess behavior before claiming immediate termination.


## Implementing a PPU opcode

1. Locate the relevant decode and emission path in `src/core/ppu_lifter.cpp`.
2. Check instruction fields and architectural effects against the PowerPC specification or a trusted implementation.
3. Review relevant helpers in `src/processor/PPU/ppu_runtime.h`.
4. Implement the operation with explicit handling of register and condition state, record bits, carry/overflow, memory access, and endianness where applicable.
5. Add a focused synthetic test or regression case. Avoid validating an opcode only by counting it as translated.
6. Run the smoke test and all relevant available tests.
7. Re-run affected game lifts when authorized input is available, then update report-backed metrics in `docs/games/` and [PPU coverage](PPU_COVERAGE.md).
8. Document any behavior that remains approximate or unsupported.

Do not silently replace an unimplemented operation with a no-op and describe it as fully implemented.

## Changing the core API


## Working with game coverage records

Game records must be based on real tool output. Store only public-safe, sanitized text reports. Include the input build identifier when known, PPSX33 revision, workflow, and measured counts. Before committing logs, remove local user paths, usernames, proprietary strings or data, secrets, and unnecessary input-derived details. Do not commit game executables, decrypted ELFs, EBOOT files, keys, extracted game assets, or third-party artwork without verified permission.

Keep these metrics separate:

- Decode coverage
- Static translation coverage
- Semantic correctness
- Runtime correctness
- Full-game compatibility

See [game coverage records](games/README.md), [GOW3 record](games/GOW3/GOW3.md), and [Uncharted 2 analysis](games/Uncharted2/UNCHARTED2.md).

## Pull request checklist

- [ ] The change has a clear, focused scope.
- [ ] Related callers and interfaces have been updated.
- [ ] Relevant build and test commands have been run, or unrun checks are explicitly identified.
- [ ] New behavior has regression coverage where practical.
- [ ] Documentation and coverage records match verified behavior.
- [ ] No copyrighted game files, secrets, proprietary compiler binaries, or unrelated generated artifacts are included.

## Runtime subsystem touchpoints

| Subsystem | Current source area | Responsibility |
|---|---|---|
| PPU runtime | `src/processor/PPU/` | Generated-code runtime, execution loop and recovery helpers |
| LV2 / PRX HLE | `src/core/` | Syscalls, imports, NID mapping and module services |
| Filesystem | `src/core/fs/`, `src/core/assets.cpp` | VFS, PSARC parsing and guest file access |
| SPU | `src/processor/SPU/` | SPU interpreter, local store and MFC behavior |
| RSX | `src/RSX/` | FIFO, method dispatch, surfaces, textures and presentation |
| OpenGL backend | `src/RSX/Backends/OpenGL/` | Default OpenGL 4.5 WGL and GLSL presentation path |
| DirectX backend | `src/RSX/Backends/DirectX/` | Secondary DirectX 11 device, swap-chain and guest RGBA path |
| Audio | `src/games-stuff/Audio/` | cellAudio and host audio integration |

The graphics backends are selected at runtime and are compiled into the unified `ps3rt.dll`. Keep backend-specific changes behind the shared RSX presentation flow and validate both choices when the changed code affects their shared input or surface contract.

### Host dependencies (Windows)

- **MSVC** toolset and Windows SDK used by the root CMake build.
- **Qt 6 Widgets** for the host application and Modify.exe.
- **zlib** support for compressed PSARC blocks where enabled by the build.
- Windows graphics drivers supporting OpenGL 4.5 or Direct3D 11.
- Windows audio and imaging libraries linked by the runtime.

### Log tags

Runtime logs include subsystem-specific tags such as `[gcm]`, `[psarc]`, `[fs]`, `[spu]`, `[spurs]`, `[audio]`, and `[rsx]`. Use the actual log and the selected graphics API to determine which stage was reached; a tag alone is not proof of successful game behavior.

See the root [ROADMAP.md](../ROADMAP.md) for current goals and status.

## Host UI (Qt 6)

PPSX33’s desktop UI is a **C++ Qt 6 Widgets** application (`src/ui_qt/`), target **`PPSX33.exe`**.

There is **no .NET / C# / WinForms** dependency for the UI.

### Install Qt 6 on Windows (aqt)

```bat
pip install aqtinstall
aqt install-qt windows desktop 6.8.0 win64_msvc2022_64 -O C:\Qt
```

Add to the **system PATH**:

```text
C:\Qt\6.8.0\msvc2022_64\bin
```

Verify:

```bat
qmake --version
```

CMake discovers Qt via `CMAKE_PREFIX_PATH` or PATH. Typical configure:

```bat
cmake -S . -B build -DCMAKE_PREFIX_PATH=C:/Qt/6.8.0/msvc2022_64
cmake --build build --config Release
```

`find_package(Qt6 REQUIRED COMPONENTS Widgets)` is used in the root `CMakeLists.txt`.

### UI entry points

| Mode | Command |
|------|---------|
| Main workflow | `PPSX33.exe` |
| Per-game configuration | `Modify.exe` beside the game executable |

Native lift/build APIs come from `ps3core.dll` (`ps3core.h`), loaded at runtime by `NativeBridge`.

### GUI workflow

Load ELF → Decompile → Build → Copy to Game Folder → Run EXE.  
Per-game graphics API, quality and controller settings are edited in `Modify.exe`, not in the main host UI. The main UI's Report and Legal areas expose diagnostics and project notices.



## Host and runtime binaries

The root CMake build produces the Qt 6 host application **PPSX33.exe**, **ps3core.dll**, the unified **ps3rt.dll**, its import library, and the prebuilt **Modify.exe**. The OpenGL 4.5 and DirectX 11 backends are compiled into `ps3rt.dll`; they are not separate runtime DLLs.

Generated game projects stage the runtime headers from `dist/runtime/` into their generated source/output layout. Keep the staged header list in the root `CMakeLists.txt` synchronized with the headers required by generated code.
