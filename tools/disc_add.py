"""Add new files to a built disc's directory, in its free sectors
(ULTIMATE.md: the Ultimate Edition's Battle assets, which the Dreamcast
disc has no file for). gdi rebuild replaces files; this adds them.

    python3 -I tools/disc_add.py DISC_DIR DIR/NAME=FILE ...

DISC_DIR holds the .gdi and its tracks, as make dc-disc leaves them. Each
NAME joins directory DIR (say SONIC2) as NAME;1, sorted in among the
records. Each file takes the first run of free sectors gdi map reports
that holds it. Where the directory no longer fits its sectors, it moves
whole to a free run, and the records that point at it follow: its parent's
record, both path tables, its own '.' and its subdirectories' '..'. Every
sector written keeps its raw header and gets fresh EDC and ECC. The tracks
are written to new files and renamed over the old only once all is done;
gdi then extracts every added file and compares it.
"""
import argparse
import os
import re
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path

GDI = Path(__file__).resolve().parent.parent / 'build' / 'gdi'
BLOCK, RAW = 2048, 2352
TAIL = 549000  # the high-density area's last 150 sectors start here


# ---- raw sectors (ECMA-130 mode 1, as tools/gdi/gdi.c's seal) -----------

def twice(v):
    return ((v << 1) ^ (0x11d if v & 0x80 else 0)) & 0xff


def times(v, by):
    p = 0
    while by:
        if by & 1:
            p ^= v
        v = twice(v)
        by >>= 1
    return p


def parity(raw, vectors, length, across, step, out_at):
    size = vectors * length
    for vector in range(vectors):
        s = w = 0
        at = (vector // 2 * across) + (vector % 2)
        for _ in range(length):
            s ^= raw[12 + at]
            w = twice(w ^ raw[12 + at])
            at = (at + step) % size
        first = times(twice(w) ^ s, 0xf4)
        raw[out_at + vector] = first
        raw[out_at + vector + vectors] = first ^ s


EDC_TABLE = []
for i in range(256):
    e = i
    for _ in range(8):
        e = (e >> 1) ^ (0xd8018001 if e & 1 else 0)
    EDC_TABLE.append(e)


def seal(raw):
    edc = 0
    for b in raw[:16 + BLOCK]:
        edc = (edc >> 8) ^ EDC_TABLE[(edc ^ b) & 0xff]
    raw[16 + BLOCK:16 + BLOCK + 4] = struct.pack('<I', edc)
    raw[16 + BLOCK + 4:16 + BLOCK + 12] = bytes(8)
    parity(raw, 86, 24, 2, 86, 2076)
    parity(raw, 52, 43, 86, 88, 2248)


class Track:
    def __init__(self, path, start):
        self.path, self.start = path, start
        self.file = open(path, 'r+b')

    def read(self, lba):
        self.file.seek((lba - self.start) * RAW + 16)
        return bytearray(self.file.read(BLOCK))

    def end(self):
        """the first sector past the track's file"""
        self.file.seek(0, 2)
        return self.start + self.file.tell() // RAW

    def grow(self, count):
        """append count empty mode 1 sectors, each with its sync, its address
        (the LBA plus the 150-sector lead-in, as minutes, seconds and frames
        in BCD) and its mode, sealed; returns the first one's LBA"""
        first = self.end()
        self.file.seek(0, 2)
        for i in range(count):
            lba = first + i + 150
            raw = bytearray(RAW)
            raw[0:12] = b'\0' + b'\xff' * 10 + b'\0'
            bcd = lambda v: ((v // 10) << 4) | (v % 10)
            raw[12], raw[13], raw[14] = bcd(lba // 4500), bcd(lba // 75 % 60), bcd(lba % 75)
            raw[15] = 1
            seal(raw)
            self.file.write(raw)
        return first

    def write(self, lba, data):
        self.file.seek((lba - self.start) * RAW)
        raw = bytearray(self.file.read(RAW))
        if raw[15] != 1:
            raise ValueError(f'sector {lba}: not mode 1')
        raw[16:16 + BLOCK] = data.ljust(BLOCK, b'\0')
        seal(raw)
        self.file.seek((lba - self.start) * RAW)
        self.file.write(raw)


# ---- ISO 9660 -------------------------------------------------------------

def both32(v):
    return struct.pack('<I', v) + struct.pack('>I', v)


def records(track, extent, size):
    out = []
    for lba in range(extent, extent + size // BLOCK):
        b = track.read(lba)
        i = 0
        while i < BLOCK and b[i]:
            out.append(bytes(b[i:i + b[i]]))
            i += b[i]
    return out


def name_of(record):
    return record[33:33 + record[32]]


def iso_key(name):
    """ISO 9660's order: the name, then the extension, each padded"""
    text = name.split(b';')[0]
    stem, _, ext = text.partition(b'.')
    return (stem.ljust(32, b' '), ext.ljust(32, b' '))


def pack(recs):
    sectors = [bytearray()]
    for r in recs:
        if len(sectors[-1]) + len(r) > BLOCK:
            sectors.append(bytearray())
        sectors[-1] += r
    return sectors


def make_record(model, name, extent, size, directory=False):
    ident = name.encode() + (b'' if directory else b';1')
    pad = b'\0' if len(ident) % 2 == 0 else b''
    r = bytearray(33 + len(ident) + len(pad))
    r[0] = len(r)
    r[2:10] = both32(extent)
    r[10:18] = both32(size)
    r[18:25] = model[18:25]  # the date of a neighbour
    r[25] = 2 if directory else 0
    r[28:32] = model[28:32]  # volume sequence number
    r[32] = len(ident)
    r[33:33 + len(ident)] = ident
    return bytes(r)


def free_runs(gdi_path):
    out = subprocess.run([str(GDI), 'map', str(gdi_path)], capture_output=True, text=True,
                         check=True).stdout
    runs = []
    for line in out.splitlines():
        parts = line.split()
        if len(parts) >= 3 and parts[-1] == 'unreferenced':
            runs.append([int(parts[0]), int(parts[1])])
    # the last 150 sectors of the high-density area close the disc as the
    # original leaves them, unused: nothing goes there
    return [run for run in runs if run[0] + run[1] <= TAIL]


# where no free run holds a file, the track grows past the GD-ROM's size
# (ULTIMATE.md, disc space: the image is a GDI for emulators and optical
# drive emulators, which read it whole)
GROWN = []


def take(runs, count, track=None):
    for run in sorted(runs, key=lambda r: r[1]):
        if run[1] >= count:
            at = run[0]
            run[0] += count
            run[1] -= count
            return at
    if track is not None:
        at = track.grow(count)
        GROWN.append(count)
        return at
    raise ValueError(f'no free run of {count} sectors')


def main(argv=None):
    parser = argparse.ArgumentParser(prog='disc_add', description=__doc__.split('\n\n', maxsplit=1)[0])
    parser.add_argument('disc', type=Path, metavar='DISC_DIR')
    parser.add_argument('added', nargs='+', metavar='DIR/NAME=FILE')
    args = parser.parse_args(argv)
    disc_dir = args.disc
    adds = []
    for arg in args.added:
        target, equals, source = arg.partition('=')
        if not equals:
            parser.error(f'{arg}: give DIR/NAME=FILE')
        folder, _, name = target.rpartition('/')
        adds.append((folder.upper(), name.upper(), Path(source)))
    gdi_path = next(disc_dir.glob('*.gdi'), None)
    if gdi_path is None:
        raise SystemExit(f'disc_add: {disc_dir}: no .gdi')
    lines = gdi_path.read_text().splitlines()
    data_track = None
    for line in lines[1:]:
        m = re.match(r'\s*(\d+)\s+(\d+)\s+4\s+2352\s+"?([^"]+?)"?\s+0\s*$', line)
        if m and int(m.group(2)) >= 45000:
            data_track = (disc_dir / m.group(3), int(m.group(2)))
    runs = free_runs(gdi_path)
    with tempfile.TemporaryDirectory(dir=disc_dir) as scratch:
        working = Path(scratch) / data_track[0].name
        shutil.copyfile(data_track[0], working)
        track = Track(working, data_track[1])
        pvd = track.read(45016)
        root = pvd[156:156 + 34]
        root_extent, root_size = struct.unpack_from('<I', root, 2)[0], struct.unpack_from('<I', root, 10)[0]
        root_recs = records(track, root_extent, root_size)
        for folder in sorted({a[0] for a in adds}):
            entry = next(r for r in root_recs[2:] if name_of(r) == folder.encode())
            extent, size = struct.unpack_from('<I', entry, 2)[0], struct.unpack_from('<I', entry, 10)[0]
            recs = records(track, extent, size)
            dots, files = recs[:2], recs[2:]
            if [iso_key(name_of(r)) for r in files] != sorted(iso_key(name_of(r)) for r in files):
                raise ValueError(f'{folder}: records are not in the order this tool keeps')
            existing = {name_of(r).split(b';')[0] for r in files}
            for f, name, source in adds:
                if f != folder:
                    continue
                if name.encode() in existing:
                    raise ValueError(f'{folder}/{name} is on the disc already')
                body = source.read_bytes()
                count = max(1, -(-len(body) // BLOCK))
                at = take(runs, count, track)
                for i in range(count):
                    track.write(at + i, body[i * BLOCK:(i + 1) * BLOCK])
                files.append(make_record(files[0], name, at, len(body)))
                print(f'{folder}/{name}: {len(body)} bytes at {at}')
            files.sort(key=lambda r: iso_key(name_of(r)))
            sectors = pack(dots + files)
            new_size = len(sectors) * BLOCK
            new_extent = extent if new_size <= size else take(runs, len(sectors), track)
            # . names the directory itself
            sectors[0][2:10] = both32(new_extent)
            sectors[0][10:18] = both32(new_size)
            for i, s in enumerate(sectors):
                track.write(new_extent + i, bytes(s))
            if new_extent != extent or new_size != size:
                print(f'{folder}/: {size // BLOCK} sectors at {extent} -> {len(sectors)} at {new_extent}')
                # the parent's record of it
                for lba in range(root_extent, root_extent + root_size // BLOCK):
                    b = track.read(lba)
                    i = 0
                    while i < BLOCK and b[i]:
                        if b[i + 33:i + 33 + b[i + 32]] == folder.encode():
                            b[i + 2:i + 10] = both32(new_extent)
                            b[i + 10:i + 18] = both32(new_size)
                            track.write(lba, bytes(b))
                        i += b[i]
                # both path tables
                table_size = struct.unpack_from('<I', pvd, 132)[0]
                for at_off, fmt in ((140, '<I'), (144, '<I'), (148, '>I'), (152, '>I')):
                    lba = struct.unpack_from('<I' if at_off < 148 else '>I', pvd, at_off)[0]
                    if not lba:
                        continue
                    b = track.read(lba)
                    i = 0
                    while i < table_size:
                        n = b[i]
                        if struct.unpack_from(fmt, b, i + 2)[0] == extent:
                            struct.pack_into(fmt, b, i + 2, new_extent)
                        i += 8 + n + (n % 2)
                    track.write(lba, bytes(b))
                # its subdirectories' '..'
                for r in files:
                    if r[25] & 2:
                        sub = struct.unpack_from('<I', r, 2)[0]
                        b = track.read(sub)
                        second = b[0]
                        b[second + 2:second + 10] = both32(new_extent)
                        b[second + 10:second + 18] = both32(new_size)
                        track.write(sub, bytes(b))
        if GROWN:
            # the volume now reaches the track's new end
            pvd = track.read(45016)
            size = struct.unpack_from('<I', pvd, 80)[0]
            if track.end() > size:
                pvd[80:88] = both32(track.end())
                track.write(45016, bytes(pvd))
            print(f'grew the track by {sum(GROWN)} sectors, to {track.end()}')
        track.file.close()
        os.replace(working, data_track[0])
    # check: gdi reads each added file back as it was given
    with tempfile.TemporaryDirectory() as check:
        paths = [f'{f}/{n}' for f, n, _ in adds]
        subprocess.run([str(GDI), 'extract', str(gdi_path), check, *paths], check=True)
        for f, n, source in adds:
            if (Path(check) / f / n).read_bytes() != source.read_bytes():
                raise SystemExit(f'{f}/{n}: read back differs')
    print(f'{len(adds)} files added and read back')


if __name__ == '__main__':
    main()
