"""Sonic Adventure 2 PC/360 SOC .pak archives: "\x01pak", zeros to 0x39,
u32 count, then per entry u32 length + source path, u32 length + name, u32
size twice; the files' bytes follow in entry order. Little-endian.

    python3 -I tools/x360/pak.py PAK OUTDIR
"""
import os
import struct
import sys


def entries(data):
    """[(name, bytes)] of a .pak"""
    if data[:4] != b'\x01pak':
        raise ValueError('not a pak')
    count = struct.unpack_from('<I', data, 0x39)[0]
    at, heads = 0x3d, []
    for _ in range(count):
        length = struct.unpack_from('<I', data, at)[0]
        at += 4 + length
        length = struct.unpack_from('<I', data, at)[0]
        name = data[at + 4:at + 4 + length].decode('latin1')
        at += 4 + length
        size = struct.unpack_from('<I', data, at)[0]
        at += 8
        heads.append((name.split('\\')[-1], size))
    out = []
    for name, size in heads:
        out.append((name, data[at:at + size]))
        at += size
    return out


def main(argv):
    os.makedirs(argv[2], exist_ok=True)
    with open(argv[1], 'rb') as f:
        for name, data in entries(f.read()):
            with open(os.path.join(argv[2], name), 'wb') as out:
                out.write(data)
            print(name, len(data))


if __name__ == '__main__':
    main(sys.argv)
