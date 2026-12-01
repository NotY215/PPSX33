# PPSX33 Asset Parsing and Archive Access

**Status:** Implementation notes based on the current source tree  
**Primary runtime implementation:** `src/core/assets.cpp`  
**Related source:** `src/core/fs/psarc_parser.cpp`, `src/core/fs/psarc_stream.cpp`, `src/core/fs/psarc_stream_cli.cpp`

## 1. Scope: what “asset parsing” currently means

The current PPSX33 runtime does not contain a general-purpose decoder for every PlayStation 3 game asset format.

The implemented runtime path is mainly:

1. Discover PSARC archives in the game directory.
2. Read each archive's PSARC header and table of contents (TOC).
3. Recover the archive's internal filename manifest where possible.
4. Match guest CellFs paths to host files or entries inside discovered PSARC archives.
5. Read requested archive data in logical blocks, using a small per-open-handle cache.
6. Copy the requested bytes into the guest memory model for the runtime's CellFs read path.

This is **archive discovery, entry indexing, path resolution and byte streaming**. It is not yet a universal parser for DDS, WAD, TS, BIN, audio, video, model, shader, or other inner asset formats. Those files may be located and supplied as bytes, but format-specific decoding is a separate subsystem and must be verified independently.

## 2. High-level pipeline

```mermaid
flowchart TD
  Init[Runtime asset boot scan] --> Root[Resolve game root]
  Root --> Discover[Find .psarc archives]
  Discover --> Header[Read 32-byte PSAR header]
  Header --> TOC[Parse TOC entry records and block-size table]
  TOC --> Manifest[Read entry 0 filename manifest]
  Manifest --> Names[Split manifest into entry names]
  Names --> Catalogue[Store archive and entry metadata]
  Guest[Guest CellFs open request] --> Map[Map guest path to host path]
  Map --> Host{Host file exists?}
  Host -->|yes| HostFD[Open host file]
  Host -->|no| Match[Search PSARC entry catalogue]
  Catalogue --> Match
  Match --> VFD[Open virtual archive-backed file]
  VFD --> Cache[Read logical block into cache]
  Cache --> Inflate[Inflate compressed block when applicable]
  Inflate --> Copy[Copy requested bytes into guest memory]
```

## 3. Archive discovery

The runtime derives its game root from the generated game's executable location unless a root is explicitly supplied through `ps3rt_set_game_root`.

On Windows, the PSARC scan:

- Checks common locations such as the game root, `data`, `DATA`, `USRDIR`, and `PS3_GAME/USRDIR`.
- Recursively scans the game root to a maximum recursion depth of 3.
- Also checks the parent folder and one additional parent for top-level `.psarc` files.
- Accepts files with a case-insensitive `.psarc` extension.
- Attempts to parse each candidate and only adds archives whose TOC load succeeds.

The current scan does **not** recursively parse every archive-like extension. Other extensions such as `.pak`, `.rpf`, `.arc`, `.big`, `.pck`, `.dat`, `.obb`, and `.dds` appear in a presence-probe list, but that block currently constructs patterns without actually enumerating or parsing those files.

The scanner is Windows-specific in its directory enumeration implementation.

## 4. PSARC header and TOC parsing

The runtime parser in `assets.cpp` reads a 32-byte header and validates the four-byte magic:

```text
PSAR
```

It reads big-endian fields from the header:

| Field | Source offset | Interpretation |
|---|---:|---|
| Compression marker | 8 | Recognizes `zlib` and `slz2` as compressed archive markers |
| TOC/data offset | 12 | Used as the absolute start offset of archive payload data |
| TOC entry size | 16 | Bytes per TOC entry; must be at least 30 |
| TOC entry count | 20 | Must be non-zero and no greater than 500,000 |
| Block size | 24 | Logical uncompressed block size; defaults to 65,536 if zero |

The implementation reads the TOC region from byte 32 up to the data offset. Each parsed entry uses this 30-byte layout:

| Entry field | Relative offset | Width |
|---|---:|---:|
| MD5/hash bytes | 0 | 16 bytes |
| First block index | 16 | 4 bytes |
| Uncompressed size | 20 | 5 bytes (big-endian 40-bit) |
| First data offset | 25 | 5 bytes (big-endian 40-bit) |

The parser then interprets the remaining TOC bytes after the entry records as a sequence of 16-bit big-endian compressed block sizes. A zero block-size value is treated as a stored/uncompressed block in the runtime block reader.

The implementation has defensive bounds on entry count and manifest size, but this is not a full formal PSARC conformance validator. Malformed or unusual archives may be rejected or misinterpreted.

## 5. Filename manifest

The runtime treats TOC entry zero as the archive's filename manifest:

- Entry zero is assigned the internal marker `(names)`.
- The manifest is only processed when its declared uncompressed size is greater than zero and less than 64 MiB.
- The manifest's blocks are read from its declared file offset, or from the archive data start when that offset is zero.
- Each block is either copied as stored data or passed through the runtime's zlib inflate helper.
- The resulting byte buffer is split on NUL, LF, or CR separators.
- Leading and trailing spaces/tabs are trimmed from each extracted name.
- Extracted names are assigned in order to entries starting at index one.
- Any entry left without a name receives a synthetic `file_<index>` name.

The filename manifest is therefore a best-effort name source. If it cannot be read or decoded, the TOC entries can remain indexed but have fallback names; path-based matching then becomes much less useful.

## 6. Compression handling

On Windows, the runtime dynamically searches for:

- `zlib1.dll`
- `zlib.dll`
- `libzlib.dll`

It resolves `inflateInit2_`, `inflate`, and `inflateEnd` at runtime rather than statically requiring a zlib import.

The inflate helper first attempts automatic zlib/gzip wrapper detection using window bits `15 + 32`; if initialization fails, it retries raw DEFLATE using `-15`.

The block reader:

- Uses the block-size table to determine the compressed size of a block.
- Treats a zero table value as a stored block with a size based on the expected logical block length.
- Copies data directly when the read looks like a stored block or the archive is not marked as zlib-compressed.
- Otherwise attempts inflation into a buffer sized for the expected logical block.
- Uses a best-effort copy fallback in some failure/no-zlib paths.

**Important limitation:** a fallback byte copy is not equivalent to successful decompression. A block can be returned as bytes even if it was not correctly inflated. Logs and actual asset signatures should be checked before treating the result as valid decoded content.

## 7. Guest path normalization and archive matching

Before matching a guest path against a PSARC entry, the runtime:

- Converts backslashes to forward slashes.
- Converts ASCII letters to lowercase.
- Collapses repeated slashes.
- Removes a leading `./`.
- Strips common guest prefixes such as `/dev_hdd0/game/`, `/dev_hdd0/`, `/app_home/`, `/dev_bdvd/PS3_GAME/USRDIR/`, `/dev_bdvd/`, `/usrdir/`, and `/ps3_game/`.
- Compares normalized full paths, suffixes, and basenames.
- Tries progressively shorter guest path suffixes.
- Has additional path handling for archive entries prefixed by `WAD/` and `PS3_BE/`, including common WAD-style layouts.

Matching is deliberately tolerant because guest paths and archive TOC paths may use different root prefixes. Basename matching can be ambiguous when different directories contain files with the same leaf name; the current matcher returns the first matching entry encountered.

## 8. CellFs virtual file access

The current runtime `cellFs` open path works in this order:

1. Read the guest path from guest memory.
2. Map it beneath the game root.
3. Reject unsupported encrypted SELF inputs (including `.self` paths and files whose first four bytes are `SCE\0`).
4. Try to open the mapped host file.
5. If that fails, search the discovered PSARC catalogues using the normalized path matcher.
6. If an entry matches, open the containing archive and allocate a virtual file descriptor for the selected entry.

The runtime uses a fixed host descriptor table with slots from 3 through 63. A PSARC-backed descriptor records the archive index, entry index, logical file length, current read position, and a cached block.

For reads:

- The logical file offset is converted into a block index using the archive block size.
- The compressed block's physical archive offset is found by summing the sizes of preceding blocks for that entry.
- The block is read and, when applicable, inflated into the descriptor cache.
- Requested bytes are copied from the cache into guest memory.
- The logical file position advances by the number of bytes copied.

PSARC-backed handles support logical seeking within the declared uncompressed entry size. Writes to PSARC-backed handles are rejected. The implementation also provides directory operations for host directories, but the current directory enumeration is not a virtual listing of PSARC contents.

## 9. Related parser and stream files: current maturity

There are multiple PSARC-related source files. They should not be described as one fully unified, fully working parser API:

| File | Current behavior visible in source | Important limitation |
|---|---|---|
| `src/core/assets.cpp` | Runtime archive scan, TOC parsing, manifest name recovery, block cache, CellFs virtual open/read/seek | Best-effort parsing and decompression; title/archive variants need validation |
| `src/core/fs/psarc_parser.cpp` | Separate host-side `psarc_open`, `psarc_list`, `psarc_read` interface | Its current read path copies archive bytes in block-sized chunks; it does not use the runtime zlib inflate helper and should not be presented as general compressed-entry decoding |
| `src/core/fs/psarc_stream.cpp` | Adapter resolving guest paths through exported runtime archive lookup functions | `psarc_stream_read` is still a placeholder unless the conditional read API is enabled; the source itself logs that the read path is not fully wired |
| `src/core/fs/psarc_stream_cli.cpp` | Optional CLI source describing list, probe and stream-to-file operations | It is not proof of a working, configured CMake target; verify its API/build integration before documenting it as a shipped tool |
| `src/core/fs/sfo_parser.cpp` | SFO parser function stub | Currently returns `false`; PARAM.SFO metadata parsing is not implemented by this function |

This distinction matters: the runtime CellFs PSARC path in `assets.cpp` is the active integrated archive access path described above. The other files are separate or incomplete support paths.

## 10. Logs and diagnosis

The runtime emits log messages with prefixes including:

- `[fs]` for host path mapping and filesystem operations.
- `[psarc]` for archive discovery, TOC/manifest parsing, block handling and virtual opens.
- `[psarc-stream]` for the separate stream adapter.

Useful observations include:

- `asset scan done` — scan completed and reports the number of loaded archives and indexed entries.
- `manifest names=...` — filename manifest parsing produced a name list.
- `stream probe OK` / `MISS` — built-in sample path lookup result.
- `virtual open` — a guest file path resolved to an archive entry.
- `inflate block` — a block was processed and reports compressed size, output bytes and logical offset.
- `open FAIL` — neither the mapped host file nor a matching PSARC entry resolved.

A successful scan only confirms that candidate archive TOCs were accepted. It does not prove that every file can be read, decompressed, parsed as its inner format, or used successfully by a game.

## 11. Current limitations and next engineering targets

- Add a single well-tested PSARC parser API shared by runtime and host-side tools.
- Validate header offsets, TOC bounds, block-size tables, per-entry block ranges, and physical offsets against real archives.
- Replace best-effort decompression fallbacks with explicit stored/compressed/error outcomes.
- Add robust decompression and block-boundary tests using known fixtures.
- Make filename manifest recovery deterministic across archive variants.
- Resolve ambiguous basename matches using stronger path/context signals.
- Implement and test the PSARC stream read API end-to-end.
- Implement PARAM.SFO parsing separately; do not infer metadata from filenames.
- Add format-specific parsers only when a real consumer needs the decoded structure; keep archive extraction separate from inner asset decoding.

## 12. Source references

- `src/core/assets.cpp`
- `src/core/fs/psarc_parser.cpp`
- `src/core/fs/psarc_parser.h`
- `src/core/fs/psarc_stream.cpp`
- `src/core/fs/psarc_stream.h`
- `src/core/fs/psarc_stream_cli.cpp`
- `src/core/fs/sfo_parser.cpp`
- `src/core/fs/sfo_parser.h`
