"""Read files from a GameCube disc image (plain ISO/GCM or CISO), for the
Ultimate Edition's Battle content (ULTIMATE.md).

    python3 -I tools/battle/gcdisc.py DISC list
    python3 -I tools/battle/gcdisc.py DISC extract OUTDIR [NAME...]

extract with no names writes main.dol and every file; with names, those
files (paths as list prints them). main.dol is the boot executable.
"""
import struct
import sys
from pathlib import Path


class Disc:
    def __init__(self, path):
        self.file = open(path, 'rb')
        head = self.file.read(0x8000)
        self.blocks = None
        if head[:4] == b'CISO':
            size = struct.unpack_from('<I', head, 4)[0]
            self.block_size = size
            self.blocks = []
            stored = 0
            for used in head[8:0x8000]:
                self.blocks.append(stored if used else None)
                stored += 1 if used else 0

    def read(self, offset, size):
        if self.blocks is None:
            self.file.seek(offset)
            return self.file.read(size)
        out = bytearray()
        while size > 0:
            block, inside = divmod(offset, self.block_size)
            take = min(size, self.block_size - inside)
            stored = self.blocks[block] if block < len(self.blocks) else None
            if stored is None:
                out += bytes(take)
            else:
                self.file.seek(0x8000 + stored * self.block_size + inside)
                out += self.file.read(take)
            offset += take
            size -= take
        return bytes(out)

    def game_id(self):
        return self.read(0, 6).decode('latin-1')

    def files(self):
        """{path: (offset, size)} from the FST, plus main.dol"""
        dol_off, fst_off, fst_size = struct.unpack('>III', self.read(0x420, 12))
        fst = self.read(fst_off, fst_size)
        count = struct.unpack_from('>I', fst, 8)[0]
        names = count * 12
        out = {}

        def name_at(i):
            off = struct.unpack_from('>I', fst, i * 12)[0] & 0xffffff
            return fst[names + off:fst.index(b'\0', names + off)].decode('latin-1')

        def walk(first, end, prefix):
            i = first
            while i < end:
                word, a, b = struct.unpack_from('>III', fst, i * 12)
                name = name_at(i)
                if word >> 24:
                    walk(i + 1, b, f'{prefix}{name}/')
                    i = b
                else:
                    out[prefix + name] = (a, b)
                    i += 1

        walk(1, count, '')
        # main.dol's size: the furthest end of its sections
        head = self.read(dol_off, 0x100)
        offs = struct.unpack_from('>18I', head, 0)
        sizes = struct.unpack_from('>18I', head, 0x90)
        out['main.dol'] = (dol_off, max(o + s for o, s in zip(offs, sizes)))
        return out


def main(argv):
    disc = Disc(argv[1])
    files = disc.files()
    if argv[2] == 'list':
        print(disc.game_id())
        for name, (off, size) in sorted(files.items()):
            print(f'{size:10d}  {name}')
        return
    out = Path(argv[3])
    wanted = argv[4:] or list(files)
    for name in wanted:
        off, size = files[name]
        target = out / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(disc.read(off, size))
    print(f'{len(wanted)} files to {out}')


if __name__ == '__main__':
    main(sys.argv)
