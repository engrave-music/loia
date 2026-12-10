#!/usr/bin/env python3
"""Collect an XML corpus for `xml_diff_corpus` from directories of score fixtures.

Copies plain XML documents (.mscx, .musicxml, .xml, .svg, .mss, .gpif) and extracts
XML members from containers: `.mscz`/`.mxl`/`.gp`/`.zip` (ZIP archives) and
`.gpx` (Guitar Pro 6 BCFZ/BCFS container holding `score.gpif`).

Usage: xml_corpus_extract.py OUT_DIR SRC_DIR [SRC_DIR...]
"""

import hashlib
import struct
import sys
import zipfile
from pathlib import Path

PLAIN_EXTS = {".mscx", ".musicxml", ".xml", ".svg", ".mss", ".gpif"}
ZIP_EXTS = {".mscz", ".mxl", ".gp", ".zip"}
ZIP_MEMBER_EXTS = PLAIN_EXTS


class BitReader:
    def __init__(self, data: bytes, bit_pos: int = 0):
        self.data = data
        self.pos = bit_pos

    def bit(self):
        index = self.pos >> 3
        if index >= len(self.data):
            return None
        value = (self.data[index] >> (7 - (self.pos & 7))) & 1
        self.pos += 1
        return value

    def bits(self, count: int):
        value = 0
        for i in range(count - 1, -1, -1):
            b = self.bit()
            if b is None:
                return None
            value |= b << i
        return value

    def bits_reversed(self, count: int):
        value = 0
        for i in range(count):
            b = self.bit()
            if b is None:
                return None
            value |= b << i
        return value


def bcfz_decompress(data: bytes) -> bytes:
    (length,) = struct.unpack_from("<i", data, 4)
    reader = BitReader(data, 64)
    out = bytearray()
    while len(out) < length:
        flag = reader.bit()
        if flag is None:
            break
        if flag:
            width = reader.bits(4)
            offs = reader.bits_reversed(width) if width is not None else None
            size = reader.bits_reversed(width) if offs is not None else None
            if size is None:
                break
            if offs <= 0 or offs > len(out):
                raise ValueError("bad back-reference")
            start = len(out) - offs
            for i in range(size):
                out.append(out[start + i % offs])
        else:
            size = reader.bits_reversed(2)
            if size is None:
                break
            for _ in range(size):
                byte = reader.bits(8)
                if byte is None:
                    return bytes(out)
                out.append(byte)
    return bytes(out)


def bcfs_files(data: bytes):
    body = data[4:]
    sector = 0x1000
    offset = 0
    while True:
        offset += sector
        if offset + 3 >= len(body):
            break
        (kind,) = struct.unpack_from("<i", body, offset)
        if kind != 2:
            continue
        name = body[offset + 4 : offset + 4 + 127].split(b"\0", 1)[0].decode("latin-1")
        (size,) = struct.unpack_from("<i", body, offset + 0x8C)
        blob = bytearray()
        index = offset + 0x94
        while True:
            (block,) = struct.unpack_from("<i", body, index)
            index += 4
            if block == 0:
                break
            blob += body[block * sector : block * sector + sector]
        if len(blob) >= size:
            yield name, bytes(blob[:size])


def gpx_members(data: bytes):
    if data[:4] == b"BCFZ":
        data = bcfz_decompress(data)
    if data[:4] != b"BCFS":
        return
    yield from bcfs_files(data)


def main() -> int:
    if len(sys.argv) < 3:
        print(__doc__, file=sys.stderr)
        return 2
    out_dir = Path(sys.argv[1])
    out_dir.mkdir(parents=True, exist_ok=True)
    seen = set()
    counts = {}

    def emit(label: str, payload: bytes, ext: str):
        digest = hashlib.sha1(payload).hexdigest()[:12]
        if digest in seen:
            return
        seen.add(digest)
        safe = "".join(c if c.isalnum() or c in "-_." else "_" for c in label)[-80:]
        (out_dir / f"{safe}.{digest}{ext}").write_bytes(payload)
        counts[ext] = counts.get(ext, 0) + 1

    for src in sys.argv[2:]:
        for path in sorted(Path(src).rglob("*")):
            if not path.is_file():
                continue
            ext = path.suffix.lower()
            try:
                if ext in PLAIN_EXTS:
                    emit(path.stem, path.read_bytes(), ext)
                elif ext in ZIP_EXTS:
                    with zipfile.ZipFile(path) as archive:
                        for info in archive.infolist():
                            member_ext = Path(info.filename).suffix.lower()
                            if member_ext in ZIP_MEMBER_EXTS:
                                emit(f"{path.stem}_{Path(info.filename).stem}", archive.read(info), member_ext)
                elif ext == ".gpx":
                    for name, payload in gpx_members(path.read_bytes()):
                        member_ext = Path(name).suffix.lower()
                        if member_ext in ZIP_MEMBER_EXTS:
                            emit(f"{path.stem}_{Path(name).stem}", payload, member_ext)
            except (zipfile.BadZipFile, ValueError, struct.error) as exc:
                print(f"skip {path}: {exc}", file=sys.stderr)

    for ext, count in sorted(counts.items()):
        print(f"{ext}: {count}")
    print(f"total: {sum(counts.values())}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
