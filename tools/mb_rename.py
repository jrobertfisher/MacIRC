#!/usr/bin/env python3
"""Renames the file inside a MacBinary II archive: mb_rename.py <file.bin>
<name>. (MacIRC's build target can't be called "Mac#IRC": CMake target
names don't allow #.)"""
import sys

path, name = sys.argv[1], sys.argv[2].encode('mac_roman')
assert 0 < len(name) <= 63
d = bytearray(open(path, 'rb').read())
d[1] = len(name)
d[2:65] = name + bytes(63 - len(name))
crc = 0
for byte in d[:124]:
    crc ^= byte << 8
    for _ in range(8):
        crc = ((crc << 1) ^ 0x1021) if crc & 0x8000 else (crc << 1)
        crc &= 0xFFFF
d[124:126] = crc.to_bytes(2, 'big')
open(path, 'wb').write(d)
