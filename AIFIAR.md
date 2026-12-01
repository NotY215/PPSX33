# AIFIAR — how AI assistants should work on PPSX33

PPSX33 expects coding assistants to follow the **AIFIAR** engineering method defined at:

**https://github.com/NotY215/AIFIAR**

Read at least:

| File | Why |
|------|-----|
| `START_HERE.md` | How to inspect a target repository |
| `Main.md` | Scope, authority, folder map |
| `AGENTS.md` | Safety and engineering defaults |
| `core/depthProtocol.ts` | Predict → analyze → reason → implement → verify |
| `languages/` packs | C / C++ rules when those files change |

## Rules for this project

1. **System and safety rules of the host model always win.** AIFIAR never overrides them.
2. **Evidence first.** Use the newest relevant game run log under `docs/games/` before changing RSX/HLE/present code.
3. **Facts vs assumptions.** Mark hypotheses clearly. Do not claim a test passed unless you ran it.
4. **Preserve the current architecture.** The host application is Qt 6; `ps3core.dll` provides host-side loading/lifting; the unified `ps3rt.dll` contains runtime HLE, PPU/SPU support, RSX, graphics presentation, and audio services.
5. **Surgical diffs.** Touch the smallest set of files that fix the ranked defect. Prefer rebuilding the affected runtime or graphics code over re-lifting a game when its PPU lift is unchanged.
6. **Do not invent tool access.** Only use tools the session actually has (git, build, browser, etc.).
7. **Completion report.** List files changed, behavior change, checks run or skipped, and remaining risks.

## PPSX33-specific priorities (runtime)

1. Resolve import/module sticky loops so guest code can progress.
2. Keep **PUT (producer) / GET (consumer)** FIFO draining on the host progress path.
3. Preserve the HWND message/presentation pump and keep the configured host resolution consistent.
4. Keep the graphics backend selection aligned with the current runtime: **OpenGL 4.5 is the default; DirectX 11 is the selectable secondary backend**. Both are implemented inside the unified `ps3rt.dll`; do not restore the removed modular `api`, `rsx`, `render`, or `resolution` DLL layout.
5. Keep audio services independent of the RSX backend selection.
6. Treat the current graphics paths as partial guest-frame presentation support, not complete RSX or game compatibility.

When adding features, re-read AIFIAR `Main.md` and the relevant language pack, then implement against the current PPSX33 tree and logs—not against assumed external memory.
