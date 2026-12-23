# Stream read cache: technical notes

**Status:** draft [rexglue-sdk PR #67](https://github.com/himdo/rexglue-sdk/pull/67), not built; the game-side settings and submodule bump follow its merge · **Commits:** SDK 3a8d9a2 · **Last checked against:** 819fd85

## Goal

The game reads the same small regions of a few large read-only files (its animation data and the sound and level banks under `data\`) again and again while it streams. Each read goes to the host file system. NSA88's PR #301 ("N7") added a private in-SDK cache for those reads, plus an external Windows preloader. This is the cache alone, ported into a real commit on the SDK fork (`himdo/rexglue-sdk`) instead of the `n7/rexglue-sdk.patch` file, made game-agnostic, switched by SDK cvars (off by default) and covered by unit tests. NSA88 agreed that anyone may use the work, and the SDK commit credits them as co-author.

## Design

Everything is in the SDK under `src/filesystem/devices/`.

- **Where it sits (Verified, read in code).** `HostPathFile::ReadSync` is the read path for files on a host-folder device. The game's root folder is mounted as `\Device\Harddisk0\Partition1` (`game:`, `d:`), read-only unless `allow_game_relative_writes` is set (`src/system/runtime.cpp`). A handle can use the cache only if the `stream_read_cache` cvar is on when it is opened, it was opened without write access, its device is read-only, and its guest path matches `stream_read_cache_files`. Saves are on a writable device, so they never use it.
- **File identity.** When such a handle is opened, the host file's size and last write time are read (`std::filesystem`), and together with the host path they identify the file. Reopening a file that changed on disk gives a new identity, and everything cached for the old one is dropped.
- **Block cache (default mode).** Reads are served from 64 KiB blocks kept in private memory, indexed by (file identity, block number). The blocks share one budget (`stream_read_cache_budget_mb`, default 64 MiB) and are evicted least recently used first. A block is only admitted the second time it misses (a "ghost" list remembers blocks that missed once, sized to the number of blocks the budget holds), so one pass over a large bank does not push out the regions that are read again. On an admitted miss, the cache does one disk read of the aligned span the request touches (clipped to the end of the file), keeps the blocks and copies the requested bytes out.
- **Reads that always go straight to disk:** empty reads, reads that reach past the end of the file (end-of-file behaviour stays with the real handle), reads over 1 MiB, and every read when the budget is 0.
- **Invalidation (Verified in the unit tests).** A new identity drops the old one's blocks. A fill that comes back short means the file shrank under an open handle: its blocks are dropped and its reads go to disk until it is opened again. A failed disk read is passed through unchanged. Limitation (Inference): bytes changed on disk *without* a size change while a handle stays open are not noticed until the file is reopened. The files are read-only game content, so this only matters if someone edits them while the game runs.
- **Mapped view (optional, `stream_read_cache_mapped`).** NSA88's `N5DiscView` (renamed: it is a read-only *mapped file view*). Instead of private blocks, the cache maps the whole file read-only once (through the SDK's own `memory::MappedMemory::Open`, so `MapViewOfFile` on Windows and `mmap` on POSIX) and copies each read out of the mapping. That costs address space, not private memory, so the budget does not apply; a copy from the mapping can still page in from disk, so it is not a cache hit in the private-memory sense. Only one thread opens the mapping; the others read from disk meanwhile. A mapping whose size does not match the identity is not used, and a failed open is not retried for the same identity.
- **Copying into guest memory.** The destination is a guest buffer. `XFile::Read` already hands physical-heap buffers over through the unprotected physical view, but a virtual-heap page can still be read-only, and `ReadFile`/`pread` fail cleanly on such a buffer instead of faulting. To keep that, copies go through a guarded copy: `ReadProcessMemory` on Windows (what NSA88 used), `process_vm_readv` on Linux and `mach_vm_read_overwrite` on macOS. A copy that fails fails the read; it is never followed by a second disk read into the same pages. If the system refuses the guarded copy itself (on Linux, `process_vm_readv` returning `EPERM` or `ENOSYS`, as some sandboxes and containers do), that read and every later one go to disk instead. On Linux the guarded copy also turns a fault on a mapped file that shrank into a failed read (Inference).
- **Threads (Verified in the unit tests, including ThreadSanitizer).** Guest I/O threads call `ReadSync` at the same time. One mutex guards the index and is never held during disk reads or copies. Blocks and mappings are reference counted, so an eviction cannot free memory another thread is copying from. Two threads that fill the same block both read it; the first insert wins. The cache object is created once and never destroyed, so threads still reading at exit cannot touch a destroyed object.

### Cvars (all in the `Filesystem` category)

| Cvar | Default | What it does |
| --- | --- | --- |
| `stream_read_cache` | `false` | Master switch. Read on every open and every read, so turning it off stops the cache at once. |
| `stream_read_cache_files` | `""` | Guest paths relative to their device, separated by `;` or `,`, with `*` and `?`; case-insensitive, `/` and `\` alike. Empty means every file on a read-only device. Needs a restart. |
| `stream_read_cache_budget_mb` | `64` | Private memory for the block cache, in MiB. Needs a restart. |
| `stream_read_cache_mapped` | `false` | Use the mapped view instead of the block cache. Needs a restart. |
| `stream_read_cache_stats` | `false` | Log the counters (hits, fills, bypasses, mapped reads, failed copies, evictions, invalidations, bytes, resident size) every 5 seconds. |

"Needs a restart" means the value is read once, at the first open that could use the cache; setting it from the game's config before the game starts (as the app does for other SDK cvars) is enough.

## What changed from NSA88's version

- **Game-specific parts removed from the SDK.** The original hard-coded four Fable II file names under `data\`, a fixed capacity for each (26, 1, 14 and 14 MiB, about 55 MiB) and the game-root mount path. Those became the `stream_read_cache_files` list and one shared budget. The four names belong in the game's config (see Follow-ups).
- **Environment switches replaced by cvars:** `FABLE2_STREAM_CACHE`, `FABLE2_STREAM_STATS` and `FABLE_N5_STREAM` became `stream_read_cache`, `stream_read_cache_stats` and `stream_read_cache_mapped`. The cache is now off by default (the original was on unless `FABLE2_STREAM_CACHE=0`).
- **Windows-only became cross-platform.** The original only built on Windows (`windows.h`, `ReadProcessMemory`, `MapViewOfFile`, `CreateFileW`); the mapped view was x64-only.
- **Cache structure.** The original kept one direct-mapped bank per file (offset modulo the bank size, 16 KiB pages tracking exact valid byte ranges) and a table of recent exact (offset, end) pairs; bank files were cached only on an exact repeat, the animation files on first touch. This version uses one LRU block cache across files with second-miss admission for all files. Inference: the animation files now need one more miss per block before they are cached.
- **Locking.** The original used a per-file `try_lock` and went to disk if another thread held it ("never wait behind a stalled drive"). Here the lock is never held during I/O, so a waiting reader only waits for an index lookup.
- **Identity.** The original compared the entry's size and write time from when the device was scanned; this one reads them from the host file at each open.
- **Mapped view.** Uses the SDK's `MappedMemory`. Difference: on Windows that keeps a handle open with `FILE_SHARE_READ` only, so while mapped the file cannot be opened for writing by another program; the original closed its handle after mapping and did not follow reparse points.
- **Dropped:** the `FABLE2_PREFETCH_MAP` page trace (it fed the external preloader), and everything outside these three files: the Windows preloader (`n7/windows/Vorladen.cpp`, `plan.inc`, `Start-N7.ps1`) and the rest of #301.

## What changed

SDK (`thirdparty/rexglue-sdk`, branch `feature/stream-read-cache`, uncommitted at the time of writing):

- `src/filesystem/devices/stream_read_cache.h`, `stream_read_cache.cpp` (new): the cache. No emulator dependencies; the caller passes the identity and a read callback.
- `src/filesystem/devices/host_path_file.cpp`: the five cvars, the identity at open, and the cache call in `ReadSync`.
- `include/rex/filesystem/devices/host_path_file.h`: one member for the identity.
- `src/filesystem/CMakeLists.txt`: the new source.
- `tests/unit/core/stream_read_cache_test.cpp` (new), `tests/unit/CMakeLists.txt`: 18 Catch2 test cases. The cache source is compiled into `unit_tests` directly, because it is not in `rexruntime`'s export table.

Game repo: this doc pair and its row in `docs/README.md`. No game functions are called, hooked or overridden, so no manifest names.

## Verification

- Unit tests on macOS (arm64, Apple clang, amalgamated Catch2): 18 test cases, 427 assertions pass. They cover a hit after the second miss, unaligned reads across blocks, the short last block, reads that must go to disk, eviction under the budget and shrinking it, a pass over a file not evicting reused blocks, a file changed on disk, a file that shrank under an open handle, a failed disk read, `Invalidate`, a zero budget, concurrent readers (8 threads with evictions, and 6 threads while the file's identity flips), a read into a read-only page failing without a second disk read, the mapped view and its fallback, and the file-list matcher.
- The same tests under `-fsanitize=thread` and under `-fsanitize=address,undefined`: all pass, no reports.
- `clang++ --target=x86_64-apple-darwin -march=x86-64-v2 -std=c++23 -fsyntax-only -Wall` on `host_path_file.cpp`, `stream_read_cache.cpp` and the test: clean. New and changed SDK files are formatted with the SDK's `.clang-format`.

## Not tested

- Nothing was built for Windows or Linux, and the game was not built or run. The Windows (`ReadProcessMemory`) and Linux (`process_vm_readv`) branches of the guarded copy have not been compiled.
- The SDK's own CMake test target was not built.
- Still to check in the game, with `stream_read_cache = true`, the four files in `stream_read_cache_files` and `stream_read_cache_stats = true`:
  - load times on a first and a repeated load, and while travelling between regions, against the cache off (and with the merged `[perf] preload_game_data`, which warms the OS file cache instead);
  - memory use against the budget, and the hit rate from the stats line;
  - the mapped view (`stream_read_cache_mapped = true`);
  - saving while files are cached, alt-tab, and quitting while the game is streaming;
  - Linux: that `process_vm_readv` is allowed in the usual packaging (AppImage, Flatpak); if it is refused, the cache silently sends everything to disk (the stats line then shows only bypasses).

## Follow-ups

- **Game-side switch.** A `[perf] stream_read_cache` key (config, template, launcher, `recomplauncher.json` if shown) that sets `stream_read_cache` and `stream_read_cache_files` through `rex::cvar::SetFlagByName` at startup, with the list the original used: the animation data and its table of contents, and the two sound and level banks under `data\`.
- **SDK pointer.** After the SDK PR merges, move `thirdparty/rexglue-sdk` to the squash commit.
