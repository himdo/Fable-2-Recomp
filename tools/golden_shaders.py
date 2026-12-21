#!/usr/bin/env python3
"""Record and replay the game's shader cache: the golden shader recording.

The SDK writes every guest shader it compiles (``<title>.xsh``) and every
pipeline it creates (``<title>.<fbo|fsi>.vk.xpso`` /
``<title>.<rtv|rov>.d3d12.xpso``) into ``<cache>/shaders/shareable`` as
append-only, hash-keyed record streams, and replays them at startup before the
guest resumes. A play session therefore *records* every shader it touches;
this tool folds those recordings into the committed golden copy under
``golden/shaders/`` so a fresh install can replay everything before the game
starts instead of hitching through its first run.

Usage:
  python tools/golden_shaders.py capture <cache-dir>   # replace golden with <cache-dir>
  python tools/golden_shaders.py merge <cache-dir>     # add whatever <cache-dir> found
  python tools/golden_shaders.py check [--game-root D] # report the golden recording

<cache-dir> is the build's cache root (the folder holding ``shaders/`` and the
``default.xex.sha256`` marker), e.g. ``out/build/win-amd64-release/cache``.

Record layouts (measured from the SDK headers; both stream formats are
append-only, so merging is record-level dedup by the stored 64-bit hash):

* ``.xsh`` — 8-byte header ('XESH' magic + big-endian version), then records
  of ``uint64 ucode_data_hash`` + ``uint32 flags`` (low 31 bits: ucode dword
  count, top bit: shader type) + the ucode dwords.
* ``.vk.xpso`` — 12-byte header ('XEPS' magic + API tag + big-endian version),
  then ``uint64 description_hash`` + 60-byte pipeline description records
  (68-byte stride).
* ``.d3d12.xpso`` — same header, 64-byte descriptions (72-byte stride).

If an SDK change alters those struct sizes the file header versions change
too, and a merge reports the mismatch instead of guessing; re-run ``capture``.
"""
import argparse
from datetime import date
import hashlib
import json
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_GOLDEN = ROOT / "golden" / "shaders"

XSH_MAGIC = 0x48534558  # 'XESH'
XPSO_MAGIC = 0x53504558  # 'XEPS'
# Pipeline description record strides, from the SDK's packed structs
# (VulkanPipelineCache::PipelineStoredDescription = 68 B,
# D3D12 PipelineCache::PipelineStoredDescription = 72 B).
XPSO_STRIDE = {".vk.xpso": 68, ".d3d12.xpso": 72}


def kind_of(name):
    """'shaders' for a .xsh stream, 'pipelines' for an .xpso stream."""
    if name.endswith(".xsh"):
        return "shaders"
    for suffix in XPSO_STRIDE:
        if name.endswith(suffix):
            return "pipelines"
    return None


def read_xex_hash(cache_dir):
    """The default.xex SHA-256 the SDK recorded for this cache, or None."""
    marker = cache_dir / "default.xex.sha256"
    if not marker.is_file():
        return None
    for line in marker.read_text(encoding="utf8", errors="replace").splitlines():
        if line.startswith("hash="):
            return line[len("hash="):].strip() or None
    return None


def compute_xex_hash(game_root):
    """SHA-256 of <game-root>/default.xex, or None when the file is missing."""
    xex = game_root / "default.xex"
    if not xex.is_file():
        return None
    digest = hashlib.sha256()
    with xex.open("rb") as stream:
        for block in iter(lambda: stream.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


class Stream:
    """One append-only storage file, split into header bytes and records.

    A record is (key, raw bytes); the key is the stored 64-bit hash that
    identifies it (ucode hash for .xsh, pipeline description hash for .xpso).
    """

    def __init__(self, path):
        self.path = path
        self.kind = kind_of(path.name)
        data = path.read_bytes()
        if self.kind == "shaders":
            self.header = data[:8]
            self.magic, version = struct.unpack_from("<II", data, 0)
            self.version = struct.unpack(">I", data[4:8])[0]
            if self.magic != XSH_MAGIC:
                raise ValueError(f"{path.name}: not a shader storage file "
                                 f"(bad magic {self.magic:08X})")
            self.records = self._parse_xsh_records(data)
        else:
            suffix = next(s for s in XPSO_STRIDE if path.name.endswith(s))
            self.stride = XPSO_STRIDE[suffix]
            self.header = data[:12]
            self.magic, self.api, _ = struct.unpack_from("<III", data, 0)
            if self.magic != XPSO_MAGIC:
                raise ValueError(f"{path.name}: not a pipeline storage file "
                                 f"(bad magic {self.magic:08X})")
            body = data[12:]
            if len(body) % self.stride:
                raise ValueError(f"{path.name}: {len(body)} body bytes are not a "
                                 f"multiple of the {self.stride}-byte record size "
                                 "(SDK struct change? re-run capture)")
            self.records = [(struct.unpack_from("<Q", body, i * self.stride)[0],
                             body[i * self.stride:(i + 1) * self.stride])
                            for i in range(len(body) // self.stride)]

    def _parse_xsh_records(self, data):
        records = []
        offset = 8
        while offset < len(data):
            ucode_hash, flags = struct.unpack_from("<QI", data, offset)
            dword_count = flags & 0x7FFFFFFF
            end = offset + 12 + 4 * dword_count
            if end > len(data):
                raise ValueError(f"{self.path.name}: truncated record at byte {offset}")
            records.append((ucode_hash, data[offset:end]))
            offset = end
        return records

    def write(self, path, records):
        path.write_bytes(self.header + b"".join(record for _, record in records))


def load_golden(golden_dir):
    """(manifest dict, {name: Stream}) for the golden folder, tolerating absence."""
    manifest_path = golden_dir.parent / "golden.json"
    manifest = {"format": 1, "xex_sha256": [], "captured": None, "files": {}}
    if manifest_path.is_file():
        manifest.update(json.loads(manifest_path.read_text(encoding="utf8")))
    streams = {}
    if golden_dir.is_dir():
        for path in sorted(golden_dir.iterdir()):
            if path.is_file() and kind_of(path.name):
                streams[path.name] = Stream(path)
    return manifest, streams, manifest_path


def save_golden(golden_dir, manifest, streams, manifest_path):
    golden_dir.mkdir(parents=True, exist_ok=True)
    for name, stream in streams.items():
        stream.write(golden_dir / name, stream.records)
    manifest["files"] = {name: {"kind": stream.kind, "records": len(stream.records)}
                         for name, stream in sorted(streams.items())}
    manifest["captured"] = date.today().isoformat()
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf8")


def local_streams(cache_dir):
    shareable = cache_dir / "shaders" / "shareable"
    if not shareable.is_dir():
        raise SystemExit(f"golden_shaders: no shader storage in {shareable} "
                         "(is <cache-dir> the build's cache root?)")
    streams = {}
    for path in sorted(shareable.iterdir()):
        if path.is_file() and kind_of(path.name):
            try:
                streams[path.name] = Stream(path)
            except ValueError as error:
                print(f"  skipped {path.name}: {error}")
    if not streams:
        raise SystemExit(f"golden_shaders: no .xsh/.xpso storage files in {shareable}")
    return streams


def describe(streams):
    """(shader records, pipeline records) over any iterable of streams."""
    total_shaders = sum(len(s.records) for s in streams if s.kind == "shaders")
    total_pipelines = sum(len(s.records) for s in streams if s.kind == "pipelines")
    return total_shaders, total_pipelines


def cmd_capture(args):
    cache_dir = Path(args.cache_dir)
    golden_dir = Path(args.golden)
    manifest, streams, manifest_path = load_golden(golden_dir)
    local = local_streams(cache_dir)
    xex_hash = read_xex_hash(cache_dir)
    for name, stream in local.items():
        streams[name] = stream
        print(f"  captured {name}: {len(stream.records)} {stream.kind} records")
    hashes = [h for h in manifest.get("xex_sha256", []) if h]
    if xex_hash and xex_hash not in hashes:
        hashes.append(xex_hash)
    manifest["xex_sha256"] = hashes
    save_golden(golden_dir, manifest, streams, manifest_path)
    shaders, pipelines = describe(streams.values())
    print(f"golden: {shaders} shaders, {pipelines} pipelines "
          f"(xex {', '.join(hashes) or 'unknown'}) -> {golden_dir}")


def cmd_merge(args):
    cache_dir = Path(args.cache_dir)
    golden_dir = Path(args.golden)
    manifest, streams, manifest_path = load_golden(golden_dir)
    local = local_streams(cache_dir)
    xex_hash = read_xex_hash(cache_dir)
    added_total = 0
    for name, stream in local.items():
        existing = streams.get(name)
        if existing is None:
            streams[name] = stream
            added_total += len(stream.records)
            print(f"  added {name}: {len(stream.records)} {stream.kind} records (new file)")
            continue
        if existing.header != stream.header:
            print(f"  skipped {name}: header mismatch (SDK version change?) "
                  "- run capture instead of merge")
            continue
        known = {key for key, _ in existing.records}
        fresh = [record for record in stream.records if record[0] not in known]
        existing.records.extend(fresh)
        added_total += len(fresh)
        print(f"  {name}: +{len(fresh)} new, {len(stream.records) - len(fresh)} already golden "
              f"({len(existing.records)} total)")
    hashes = [h for h in manifest.get("xex_sha256", []) if h]
    stamp_added = bool(xex_hash) and xex_hash not in hashes
    if stamp_added:
        hashes.append(xex_hash)
        print(f"  stamp: added xex {xex_hash}")
    shaders, pipelines = describe(streams.values())
    if added_total == 0 and not stamp_added:
        # A run over content the recording already knows changes nothing: the
        # golden folder stays byte-identical, so git status is the signal that
        # the run found no new shaders.
        print(f"golden: nothing new from {cache_dir}; recording unchanged "
              f"({shaders} shaders, {pipelines} pipelines)")
        return
    manifest["xex_sha256"] = hashes
    save_golden(golden_dir, manifest, streams, manifest_path)
    print(f"golden: {shaders} shaders, {pipelines} pipelines, "
          f"{added_total} records added -> {golden_dir}")


def cmd_check(args):
    golden_dir = Path(args.golden)
    manifest, streams, manifest_path = load_golden(golden_dir)
    if not streams:
        raise SystemExit(f"golden_shaders: nothing in {golden_dir}")
    shaders, pipelines = describe(streams.values())
    print(f"{golden_dir}: {shaders} shaders, {pipelines} pipelines")
    for name, stream in sorted(streams.items()):
        print(f"  {name}: {len(stream.records)} {stream.kind} records")
    hashes = manifest.get("xex_sha256", [])
    print(f"  stamped default.xex: {', '.join(hashes) or 'none'}")
    if args.game_root:
        actual = compute_xex_hash(Path(args.game_root))
        if actual is None:
            print(f"  {args.game_root}/default.xex: missing")
        elif actual in hashes:
            print(f"  {args.game_root}/default.xex: {actual} (matches)")
        else:
            print(f"  {args.game_root}/default.xex: {actual} (NOT stamped - "
                  "a fresh install here would skip the golden cache; merge this run)")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("command", choices=["capture", "merge", "check"])
    parser.add_argument("cache_dir", nargs="?", help="the build's cache root")
    parser.add_argument("--golden", default=str(DEFAULT_GOLDEN),
                        help=f"golden folder (default {DEFAULT_GOLDEN})")
    parser.add_argument("--game-root", help="game content root, for check's xex match")
    args = parser.parse_args()
    if args.command != "check" and not args.cache_dir:
        parser.error(f"{args.command} needs <cache-dir>")
    if args.command == "capture":
        cmd_capture(args)
    elif args.command == "merge":
        cmd_merge(args)
    else:
        cmd_check(args)


if __name__ == "__main__":
    sys.exit(main())
