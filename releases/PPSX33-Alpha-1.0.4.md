# PPSX33 Alpha 1.0.4

**Release title:** PPSX33 Alpha 1.0.4 | Qt Desktop Workflow and Vulkan Recompiler Runtime Update  
**Release channel:** Alpha / early evaluation  
**Platform:** Windows x64  
**Status:** Experimental  
**Release date:** 2026-11-02

## Overview

PPSX33 Alpha 1.0.4 is an experimental **PlayStation 3 to native Windows recompiler**. Its purpose is to analyse supported PS3 executable input, translate supported PPU code into native buildable code, connect that code to PPSX33 runtime services, and produce a Windows executable.

**PPSX33 is a recompiler, not an emulator.** It does not emulate the complete PlayStation 3 hardware or run games through a general-purpose hardware emulation layer. Its compatibility depends on the implemented instruction translation, runtime/HLE services, filesystem behavior, graphics path, audio path, and title-specific validation.

Compared with the historical Alpha 01 notes, this release records the newer Qt 6 desktop application, modular runtime layout, Vulkan-first host presentation path, and more explicit build and validation workflow. These are historical 1.0.4-era details; later releases may replace them.

This note describes the 1.0.4 source/release direction. It is not proof that every listed feature was included in a downloadable archive. Confirm the contents of the exact package you download; a source-tree update does not retroactively update an older binary.

**Project website:** [PPSX33](https://ppsx33.xo.je/)  
**Repository:** [NotY215/PPSX33](https://github.com/NotY215/PPSX33)

## Highlights

- **Updated desktop application:** Native C++ / Qt 6 Widgets GUI, with the desktop executable named `PPSX33.exe`.
- **Modular runtime outputs:** The documented build output uses `build/dist/` for the GUI, runtime DLLs, and supporting runtime files.
- **Vulkan-first presentation:** Vulkan 1.2 was the default host graphics path in this release line. OpenGL 4.3 was the secondary path, with feature parity still in progress.
- **Recompiler workflow:** Host project workflow for loading supported input, analysing and lifting PPU code, generating a project, and building a native Windows executable.
- **Runtime services:** Implemented LV2, PRX, NID, and library HLE paths support translated guest code where available.
- **Validation discipline:** Analysis, lifting, compilation, runtime startup, rendering, and playability are separate milestones. Translation percentages are not compatibility ratings.
- **Engineering documentation:** Roadmap, architecture, diagrams, developer guide, user manual, runtime requirements, PPU coverage notes, and game-specific test records.

## Recompiler pipeline

The intended workflow is:

1. Load a supported decrypted ELF or game layout that you are legally authorized to analyse.
2. Analyse the input and lift supported PPU code into generated native-side code.
3. Resolve runtime dependencies through implemented LV2, PRX, NID, and library HLE paths.
4. Build a native Windows executable using the required Microsoft C++ toolchain.
5. Validate the result with logs, traces, and repeatable title-specific tests.

PPSX33 translates supported guest code for native execution; it does not reproduce a complete PS3 hardware environment. Exact supported inputs and outputs depend on the code and package version being used.

## Runtime and graphics notes

- **Default graphics API in 1.0.4:** Vulkan 1.2.
- **Secondary graphics path in 1.0.4:** OpenGL 4.3, with feature parity still in progress.
- **Direct3D 11:** The 1.0.4-era project configuration had removed the D3D11 backend and dependencies.
- **Host requirements:** 64-bit Windows 10 or later and a GPU/driver exposing Vulkan 1.2 or OpenGL 4.3 for the documented presentation baseline.
- **Build requirements:** Visual Studio C++ desktop tools and a Windows SDK, Qt 6, and the CMake/Ninja tools required by the relevant targets.

These are historical 1.0.4-era requirements, not the requirements for later versions. They do not guarantee that a game will boot or render correctly.

## Known limitations

- PPU translation coverage and runtime semantics are incomplete; recognised or translated instructions are not necessarily correct.
- LV2, PRX, NID, and cell-library coverage is partial.
- SPU instruction behavior, MFC/DMA ordering, and SPURS integration are incomplete.
- RSX/GCM support is in progress. Complete guest graphics command and shader behavior is not established.
- Audio, input, save-data, and other host service paths require title-level verification.
- A successful build, lift report, or opened window does not prove that a game executes correctly, renders correctly, or is playable.
- The exact capabilities of a downloadable archive may differ from the source revision currently available in the repository.

## Getting started

1. Download and extract the Alpha 1.0.4 package, if a package is published for this version.
2. Read the package-specific instructions and verify the included files.
3. Use only decrypted ELF/game data you are legally authorized to analyse.
4. Run the recompiler GUI or CLI workflow supported by that package.
5. Review the analysis report, lift report, build output, and runtime logs. Do not infer compatibility from a successful earlier stage.

For building from source, follow the repository README, developer guide, and toolchain notes for the matching source revision. Build commands and output paths can vary with the checked-out revision and local toolchain.

## Terminology

Use **recompiler**, **PPU lifter**, **native code generation**, **runtime**, and **HLE** when describing PPSX33. Do not describe PPSX33 as a PS3 emulator or imply that it emulates the complete console hardware.

## Legal and content notes

PPSX33 does not provide PlayStation 3 firmware, commercial game executables, decrypted game data, encryption keys, or game assets. Users are responsible for ensuring they are authorized to use any input files. Third-party components remain subject to their respective licenses. See the repository's legal and notice documents.

## Reporting issues

Include the PPSX33 version, Windows version, source revision or archive name, exact reproduction steps, and relevant logs. Identify whether the failure occurs during input loading, analysis/lifting, native compilation, runtime startup, graphics presentation, or guest-code execution. Do not upload copyrighted game files, firmware, keys, or sensitive data to public issues.

---

**Release status:** This is release documentation. It does not, by itself, mean a binary archive has been built, tested, or published. Check the official project page or an official release entry for an actual download.
