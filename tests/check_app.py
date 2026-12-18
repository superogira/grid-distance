#!/usr/bin/env python3
"""Independently verify the v7 FAP1 header, code payload, and CRC."""
import struct
import sys
import zlib
from pathlib import Path

app, code, bitmap = (Path(p).read_bytes() for p in sys.argv[1:])
assert len(app) >= 64
(magic, hdr, abi, api, code_size, crc, entry, flags, name, version,
 vma, caps, asset_size, asset_crc) = struct.unpack('<4sHBBIIHH16s16sIIHH', app[:64])
assert (magic, hdr, abi, api, entry, flags, vma, caps) == (b'FAP1', 1, 1, 3, 0, 1, 0x20000280, 0)
assert name.rstrip(b'\0') == b'GridDistance' and version.rstrip(b'\0') == b'0.2.0-map.4'
assert 2 <= code_size == len(code) <= 4096
assert asset_size == len(bitmap) == 128 * 48 // 8
assert asset_crc == (zlib.crc32(bitmap) & 0xffff)
assert app[64:] == code + bitmap and zlib.crc32(code) == crc
print(f'Package: FAP1 / ABI {abi} / API >= {api}, CRCs verified, '
      f'{code_size}/4096 overlay bytes, {asset_size}/3840 asset bytes')
