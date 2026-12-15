#!/usr/bin/env python3
"""Disassemble the ActionScript 2 in a SWF (the pub games' data/pubgames/<game>/game.swf).

Usage:
    python tools/swf_as2_dump.py <game.swf> [--class NAME ...] [--tags] [--out FILE]

Prints each DoInitAction (AS2 class, named after its ExportAssets "__Packages.X" name) and DoAction
as a flat action listing. defineFunction2 headers show their parameter registers, so `r3` in the
body can be read as the parameter it holds. With --tags it also lists the tag stream (ids, sizes,
exports, sprite frame counts), which is what the pub-game patcher keys on.

The output is a derived copy of game code: write it to a scratch folder, never into the repo.
"""

from __future__ import annotations

import argparse
import struct
import sys
import zlib

TAG_NAMES = {
    0: "End", 1: "ShowFrame", 2: "DefineShape", 4: "PlaceObject", 5: "RemoveObject",
    6: "DefineBits", 7: "DefineButton", 9: "SetBackgroundColor", 10: "DefineFont",
    11: "DefineText", 12: "DoAction", 14: "DefineSound", 20: "DefineBitsLossless",
    21: "DefineBitsJPEG2", 22: "DefineShape2", 26: "PlaceObject2", 28: "RemoveObject2",
    32: "DefineShape3", 33: "DefineText2", 34: "DefineButton2", 35: "DefineBitsJPEG3",
    36: "DefineBitsLossless2", 37: "DefineEditText", 39: "DefineSprite", 43: "FrameLabel",
    46: "DefineMorphShape", 48: "DefineFont2", 56: "ExportAssets", 57: "ImportAssets",
    59: "DoInitAction", 69: "FileAttributes", 70: "PlaceObject3", 73: "DefineFontAlignZones",
    74: "CSMTextSettings", 75: "DefineFont3", 83: "DefineShape4",
}

OPS = {
    0x04: "nextFrame", 0x05: "prevFrame", 0x06: "play", 0x07: "stop", 0x0A: "add", 0x0B: "subtract",
    0x0C: "multiply", 0x0D: "divide", 0x0E: "equals", 0x0F: "less", 0x10: "and", 0x11: "or",
    0x12: "not", 0x13: "stringEquals", 0x14: "stringLength", 0x15: "stringExtract", 0x17: "pop",
    0x18: "toInteger", 0x1C: "getVariable", 0x1D: "setVariable", 0x20: "setTarget2",
    0x21: "stringAdd", 0x22: "getProperty", 0x23: "setProperty", 0x24: "cloneSprite",
    0x25: "removeSprite", 0x26: "trace", 0x27: "startDrag", 0x28: "endDrag", 0x29: "stringLess",
    0x2A: "throw", 0x2B: "castOp", 0x2C: "implementsOp", 0x30: "randomNumber", 0x34: "getTime",
    0x3A: "delete", 0x3B: "delete2", 0x3C: "defineLocal", 0x3D: "callFunction", 0x3E: "return",
    0x3F: "modulo", 0x40: "newObject", 0x41: "defineLocal2", 0x42: "initArray",
    0x43: "initObject", 0x44: "typeOf", 0x45: "targetPath", 0x46: "enumerate", 0x47: "add2",
    0x48: "less2", 0x49: "equals2", 0x4A: "toNumber", 0x4B: "toString", 0x4C: "pushDuplicate",
    0x4D: "stackSwap", 0x4E: "getMember", 0x4F: "setMember", 0x50: "increment",
    0x51: "decrement", 0x52: "callMethod", 0x53: "newMethod", 0x54: "instanceOf",
    0x55: "enumerate2", 0x60: "bitAnd", 0x61: "bitOr", 0x62: "bitXor", 0x63: "bitLShift",
    0x64: "bitRShift", 0x65: "bitURShift", 0x66: "strictEquals", 0x67: "greater",
    0x68: "stringGreater", 0x69: "extends", 0x81: "gotoFrame", 0x83: "getURL",
    0x87: "storeRegister", 0x88: "constantPool", 0x8A: "waitForFrame", 0x8B: "setTarget",
    0x8C: "goToLabel", 0x8D: "waitForFrame2", 0x8E: "defineFunction2", 0x8F: "try",
    0x94: "with", 0x96: "push", 0x99: "jump", 0x9A: "getURL2", 0x9B: "defineFunction",
    0x9D: "if", 0x9E: "call", 0x9F: "gotoFrame2",
}


def load_swf(path: str) -> bytes:
    data = open(path, "rb").read()
    if data[:3] == b"CWS":
        return b"FWS" + data[3:8] + zlib.decompress(data[8:])
    if data[:3] != b"FWS":
        raise SystemExit(f"{path}: not a SWF (or an LZMA one, which the pub games don't use)")
    return data


def tags(data: bytes, pos: int, end: int):
    """Yields (code, body_start, body_len, header_start) for each tag in [pos, end)."""
    while pos < end:
        header_start = pos
        code_len = struct.unpack_from("<H", data, pos)[0]
        pos += 2
        code, length = code_len >> 6, code_len & 0x3F
        if length == 0x3F:
            length = struct.unpack_from("<I", data, pos)[0]
            pos += 4
        yield code, pos, length, header_start
        pos += length
        if code == 0:
            break


def first_tag_offset(data: bytes) -> int:
    nbits = data[8] >> 3
    return 8 + (5 + 4 * nbits + 7) // 8 + 4


def read_cstr(buf: bytes, pos: int) -> tuple[str, int]:
    end = buf.index(b"\0", pos)
    return buf[pos:end].decode("latin1"), end + 1


def disassemble(code: bytes, indent: str = "") -> list[str]:
    out: list[str] = []
    pool: list[str] = []
    i = 0
    while i < len(code):
        at = i
        op = code[i]
        i += 1
        if op == 0:
            out.append(f"{indent}{at:5d}: end")
            continue
        body = b""
        if op >= 0x80:
            length = struct.unpack_from("<H", code, i)[0]
            i += 2
            body = code[i:i + length]
            i += length
        name = OPS.get(op, f"op_{op:02X}")
        arg = ""
        if op == 0x88:
            count = struct.unpack_from("<H", body, 0)[0]
            pool = [s.decode("latin1") for s in body[2:].split(b"\0")[:count]]
            arg = f"{count} entries"
        elif op == 0x96:
            arg = " ".join(push_values(body, pool))
        elif op in (0x99, 0x9D):
            off = struct.unpack_from("<h", body, 0)[0]
            arg = f"{off:+d} -> {i + off}"
        elif op == 0x87:
            arg = f"r{body[0]}"
        elif op == 0x8E:
            fname, p = read_cstr(body, 0)
            nparams, nregs, flags = struct.unpack_from("<HBH", body, p)
            p += 5
            params = []
            for _ in range(nparams):
                reg = body[p]
                pname, p = read_cstr(body, p + 1)
                params.append(f"r{reg}={pname}" if reg else pname)
            arg = f"{fname or '<anon>'}({', '.join(params)}) regs={nregs} flags=0x{flags:04X}"
        elif op == 0x9B:
            fname, p = read_cstr(body, 0)
            nparams = struct.unpack_from("<H", body, p)[0]
            p += 2
            params = []
            for _ in range(nparams):
                pname, p = read_cstr(body, p)
                params.append(pname)
            arg = f"{fname or '<anon>'}({', '.join(params)})"
        elif op in (0x83, 0x8C):
            arg = repr(body.split(b"\0")[0].decode("latin1"))
        out.append(f"{indent}{at:5d}: {name} {arg}".rstrip())
    return out


def push_values(body: bytes, pool: list[str]) -> list[str]:
    vals = []
    j = 0
    while j < len(body):
        kind = body[j]
        j += 1
        if kind == 0:
            s, j = read_cstr(body, j)
            vals.append(repr(s))
        elif kind == 1:
            vals.append(f"{struct.unpack_from('<f', body, j)[0]:g}f")
            j += 4
        elif kind == 2:
            vals.append("null")
        elif kind == 3:
            vals.append("undefined")
        elif kind == 4:
            vals.append(f"r{body[j]}")
            j += 1
        elif kind == 5:
            vals.append("true" if body[j] else "false")
            j += 1
        elif kind == 6:  # SWF doubles store the high word first
            vals.append(f"{struct.unpack('<d', body[j + 4:j + 8] + body[j:j + 4])[0]:g}")
            j += 8
        elif kind == 7:
            vals.append(str(struct.unpack_from("<i", body, j)[0]))
            j += 4
        elif kind in (8, 9):
            idx = body[j] if kind == 8 else struct.unpack_from("<H", body, j)[0]
            j += 1 if kind == 8 else 2
            vals.append(repr(pool[idx]) if idx < len(pool) else f"pool[{idx}]?")
        else:
            vals.append(f"?type{kind}")
            break
    return vals


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("swf")
    ap.add_argument("--class", dest="classes", action="append", default=[],
                    help="only classes whose export name contains this (repeatable)")
    ap.add_argument("--tags", action="store_true", help="list the tag stream instead")
    ap.add_argument("--out", help="write here instead of stdout")
    args = ap.parse_args(argv)

    data = load_swf(args.swf)
    start = first_tag_offset(data)
    exports: dict[int, str] = {}
    lines: list[str] = []
    for code, pos, length, _ in tags(data, start, len(data)):
        if code == 56:
            n = struct.unpack_from("<H", data, pos)[0]
            p = pos + 2
            for _ in range(n):
                cid = struct.unpack_from("<H", data, p)[0]
                name, p = read_cstr(data, p + 2)
                exports[cid] = name

    for code, pos, length, hdr in tags(data, start, len(data)):
        name = TAG_NAMES.get(code, f"Tag{code}")
        if args.tags:
            extra = ""
            if code in (2, 22, 32, 83, 39, 20, 36, 21, 35, 6, 37, 11, 33, 46, 7, 34, 48, 75):
                cid = struct.unpack_from("<H", data, pos)[0]
                extra = f" id={cid}"
                if code == 39:
                    extra += f" frames={struct.unpack_from('<H', data, pos + 2)[0]}"
                if cid in exports:
                    extra += f" export={exports[cid]!r}"
            lines.append(f"@{hdr:08X} {name} len={length}{extra}")
            continue
        if code == 59:
            sid = struct.unpack_from("<H", data, pos)[0]
            cname = exports.get(sid, f"sprite{sid}")
            if args.classes and not any(c in cname for c in args.classes):
                continue
            lines.append(f"===== DoInitAction {cname}")
            lines += disassemble(data[pos + 2:pos + length])
        elif code == 12 and not args.classes:
            lines.append("===== DoAction (frame 1)")
            lines += disassemble(data[pos:pos + length])

    text = "\n".join(lines) + "\n"
    if args.out:
        open(args.out, "w", encoding="utf-8").write(text)
    else:
        sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
