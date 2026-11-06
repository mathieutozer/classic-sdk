#!/usr/bin/env python3
"""Sets the Finder's hasBundle flag on a built app when it has a BNDL.

Retro68's Rez writes the type and creator but no Finder flags, and without
hasBundle the Finder ignores the app's BNDL, so it shows the generic icon.
Patches each output that carries Finder info: Name.APPL (the
com.apple.FinderInfo attribute), Name.bin (MacBinary) and %Name.ad
(AppleDouble). Usage: set-bundle-bit.py Name.APPL [Name.bin] [%Name.ad]
"""
import os
import struct
import subprocess
import sys

HAS_BUNDLE = 0x2000
HAS_BEEN_INITED = 0x0100


def has_bndl(fork):
    if len(fork) < 16:
        return False
    _, map_offset, _, map_length = struct.unpack('>IIII', fork[:16])
    resource_map = fork[map_offset:map_offset + map_length]
    if len(resource_map) < 30:
        return False
    type_list = struct.unpack('>H', resource_map[24:26])[0]
    count = (struct.unpack('>H', resource_map[type_list:type_list + 2])[0] + 1) & 0xFFFF
    for i in range(count):
        entry = type_list + 2 + i * 8
        if resource_map[entry:entry + 4] == b'BNDL':
            return True
    return False


def patched(flags):
    # The Finder only reads the bundle of a file it hasn't seen yet.
    return (flags | HAS_BUNDLE) & ~HAS_BEEN_INITED


def xattr(path, name):
    result = subprocess.run(['/usr/bin/xattr', '-px', name, path], capture_output=True, text=True)
    return bytes.fromhex(result.stdout.replace(' ', '').replace('\n', '')) if result.returncode == 0 else None


def patch_appl(path):
    info = bytearray(xattr(path, 'com.apple.FinderInfo') or bytes(32))
    flags = struct.unpack('>H', info[8:10])[0]
    struct.pack_into('>H', info, 8, patched(flags))
    subprocess.run(['/usr/bin/xattr', '-wx', 'com.apple.FinderInfo', info.hex(), path], check=True)


def crc16_xmodem(data):
    crc = 0
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = (crc << 1) ^ 0x1021 if crc & 0x8000 else crc << 1
            crc &= 0xFFFF
    return crc


def patch_macbinary(path):
    with open(path, 'r+b') as f:
        header = bytearray(f.read(128))
        flags = header[73] << 8 | header[101]
        flags = patched(flags)
        header[73], header[101] = flags >> 8, flags & 0xFF
        struct.pack_into('>H', header, 124, crc16_xmodem(header[:124]))
        f.seek(0)
        f.write(header)


def patch_appledouble(path):
    with open(path, 'r+b') as f:
        data = bytearray(f.read())
        count = struct.unpack('>H', data[24:26])[0]
        for i in range(count):
            entry_id, offset, length = struct.unpack('>III', data[26 + i * 12:38 + i * 12])
            if entry_id == 9 and length >= 10:
                flags = struct.unpack('>H', data[offset + 8:offset + 10])[0]
                struct.pack_into('>H', data, offset + 8, patched(flags))
        f.seek(0)
        f.write(data)


def main():
    appl = sys.argv[1]
    try:
        with open(os.path.join(appl, '..namedfork', 'rsrc'), 'rb') as f:
            fork = f.read()
    except OSError:
        return
    if not has_bndl(fork):
        return
    patch_appl(appl)
    for path in sys.argv[2:]:
        if not os.path.exists(path):
            continue
        if path.endswith('.bin'):
            patch_macbinary(path)
        elif path.endswith('.ad'):
            patch_appledouble(path)


if __name__ == '__main__':
    main()
