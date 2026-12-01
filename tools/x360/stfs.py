"""Xbox 360 STFS (LIVE/CON) packages: list and extract files.

    python3 -I tools/x360/stfs.py PACKAGE [OUTDIR [REGEX]]

The block map: flags bit 0 picks one hash table a level (xenia's formula).
"""
import os
import re
import struct
import sys


class Package:
    def __init__(self, path):
        self.f = open(path, 'rb')
        head = self.f.read(0x1000)
        header_size = struct.unpack('>I', head[0x340:0x344])[0]
        volume = head[0x379:0x379 + 0x24]
        flags = volume[2]
        self.table_count = struct.unpack('<H', volume[3:5])[0]
        self.table_block = int.from_bytes(volume[5:8], 'little')
        self.base = (header_size + 0xFFF) & ~0xFFF
        self.shift = 0 if flags & 1 else 1
        self.entries = self._table()

    def close(self):
        self.f.close()

    def _block(self, n):
        block, step = n, 0xAA
        for _ in range(3):
            block += ((n + step) // step) << self.shift
            if n < step:
                break
            step *= 0xAA
        return self.base + (block << 12)

    def _next(self, n):
        if n < 0xAA:
            hash_block = 0
        else:
            hash_block = (n // 0xAA) * (0xAA + (1 << self.shift))
            hash_block += ((n // 0x70E4) + 1) << self.shift
            if n >= 0x70E4:
                hash_block += 1 << self.shift
        self.f.seek(self.base + (hash_block << 12) + (n % 0xAA) * 0x18)
        return int.from_bytes(self.f.read(0x18)[0x15:0x18], 'big')

    def _read(self, n):
        self.f.seek(self._block(n))
        return self.f.read(0x1000)

    def _table(self):
        entries, block = [], self.table_block
        for _ in range(self.table_count):
            data = self._read(block)
            for j in range(0, 0x1000, 0x40):
                e = data[j:j + 0x40]
                length = e[0x28] & 0x3f
                if length == 0:
                    entries.append(None)
                    continue
                entries.append({'name': e[:length].decode('latin1'), 'dir': bool(e[0x28] & 0x80),
                                'contiguous': bool(e[0x28] & 0x40),
                                'start': int.from_bytes(e[0x2f:0x32], 'little'),
                                'parent': struct.unpack('>h', e[0x32:0x34])[0],
                                'size': struct.unpack('>I', e[0x34:0x38])[0]})
            block = self._next(block)
        return entries

    def path(self, i):
        e = self.entries[i]
        return e['name'] if e['parent'] == -1 else self.path(e['parent']) + '/' + e['name']

    def files(self):
        return [(self.path(i), e) for i, e in enumerate(self.entries) if e and not e['dir']]

    def read(self, entry):
        out, left, block = bytearray(), entry['size'], entry['start']
        while left > 0:
            data = self._read(block)[:min(left, 0x1000)]
            out += data
            left -= len(data)
            block = block + 1 if entry['contiguous'] else self._next(block)
        return bytes(out)


def main(argv):
    package = Package(argv[1])
    for path, entry in package.files():
        print(path, entry['size'])
        if len(argv) > 2 and (len(argv) < 4 or re.search(argv[3], path)):
            out = os.path.join(argv[2], path)
            os.makedirs(os.path.dirname(out) or '.', exist_ok=True)
            with open(out, 'wb') as f:
                f.write(package.read(entry))


if __name__ == '__main__':
    main(sys.argv)
