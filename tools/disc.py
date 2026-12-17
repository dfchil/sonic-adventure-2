"""Replace the programs on a retail GDI and verify the finished disc."""

import argparse
from contextlib import contextmanager
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
from subprocess import PIPE
import sys
import tempfile
from typing import NamedTuple

from config import fail, rows
from dc_iso import HIGH
from dc_manifest import DIGEST, replacements
import regions
from tool_process import run


SECTOR = 2048
RECEIPT = 'disc.txt'
PREVIOUS = '.previous'
FORMAT = 'sa2-gdi-1'
# the file a build writes first in its work, which marks the directory as
# work a later build of the same output may delete
MARK = 'dc-disc.work'
# The inventory lists the first 16 high-density sectors as IP.BIN.
CATALOG = regions.catalog()
BOOTSTRAP = 'IP.BIN'
# ISO paths in a release's file inventory have a single extension and use
# uppercase ASCII. Require this spelling before looking up a host file.
DISC_PATH = re.compile(r'(?:[A-Z0-9_]+/)*[A-Z0-9_]+\.[A-Z0-9]+')
# The two row forms written by build/gdi map. Paths can contain spaces.
NAMED = re.compile(r' *(\d+) +(\d+) +(\d+)  (.+?)( \(boot\))?')
UNNAMED = re.compile(r' *(\d+) +(\d+) {13}(\S.*)')
# a track's row in a .gdi, as gdi reads one: its number, first sector, type
# and sector's bytes, its file, quoted where the name holds a space, and the
# bytes before its first sector
TRACK = re.compile(r'[ \t]*\d+[ \t]+(\d+)[ \t]+\d+[ \t]+(\d+)[ \t]+(?:"([^"]+)"|([^ \t"]+))(?:[ \t]+(\d+))?[ \t]*')


class Extent(NamedTuple):
    start: int
    sectors: int
    size: int
    boot: bool


class Track(NamedTuple):
    start: int
    size: int
    path: Path
    offset: int


def gdi(*args):
    command = ['build/gdi', *args]
    result = run(command, stdout=PIPE, stderr=PIPE, text=True)
    if result.returncode:
        raise ValueError(result.stderr.strip() or f'{command[0]} {args[0]} failed')
    return result.stdout


def disc_map(original):
    files, free = {}, []
    for number, line in enumerate(gdi('map', original).splitlines(), 1):
        named = NAMED.fullmatch(line)
        if named:
            start, sectors, size = map(int, named.group(1, 2, 3))
            path = named[4]
            if not path.endswith('/'):
                if path in files:
                    raise ValueError(f'{original}: duplicate file {path}')
                files[path] = Extent(start, sectors, size, bool(named[5]))
            continue
        rest = UNNAMED.fullmatch(line)
        if not rest:
            raise ValueError(f'{original}: unreadable sector map at row {number}')
        if rest[3] == 'unreferenced':
            first, count = map(int, rest.group(1, 2))
            free.append((first, first + count))
    return files, free


def sector_count(size):
    return (size + SECTOR - 1) // SECTOR


def reserve(free, start, count):
    """Take [start, start + count) out of a single free extent."""
    for index, (low, high) in enumerate(free):
        if low <= start and start + count <= high:
            free[index:index + 1] = ([(low, start)] if low < start else []) + (
                [(start + count, high)] if start + count < high else [])
            return True
    return False


def placements(files, unreferenced, sizes):
    """Keep the boot file's exclusive end and existing starts where the new files fit."""
    boot = '1ST_READ.BIN'
    if [path for path in files if files[path].boot] != [boot] or boot not in sizes:
        raise ValueError(f'the disc and manifest must identify {boot} as the boot program')
    available = list(unreferenced)
    grow = []
    for path, size in sorted(sizes.items()):
        if path not in files or size < 1:
            raise ValueError(f'{path}: missing from the disc or empty replacement')
        old = files[path]
        count = sector_count(size)
        if path == boot or count > old.sectors:
            available.append((old.start, old.start + old.sectors))
            if path != boot:
                grow.append(path)
        elif count < old.sectors:
            available.append((old.start + count, old.start + old.sectors))
    free = []
    for low, high in sorted(available):
        if low == high:
            continue
        if free and free[-1][1] == low:
            free[-1] = (free[-1][0], high)
        else:
            free.append((low, high))
    count = sector_count(sizes[boot])
    old = files[boot]
    start = old.start + old.sectors - count
    if not reserve(free, start, count):
        raise ValueError(f'{boot}: {count} sectors do not fit before its fixed end {old.start + old.sectors}')
    moved = {boot: start} if start != old.start else {}
    # gdi requires an explicit placement whenever a file gains sectors,
    # including when free space immediately following it permits its old start.
    # Every growing file tries its old start before any moves, so a moved file can't take another's room.
    for path in grow:
        if reserve(free, files[path].start, sector_count(sizes[path])):
            moved[path] = files[path].start
    for path in grow:
        if path in moved:
            continue
        count = sector_count(sizes[path])
        start = next((low for low, high in free if high - low >= count), None)
        if start is None:
            raise ValueError(f'{path}: no free run for {count} sectors')
        reserve(free, start, count)
        moved[path] = start
    return moved


def sha256(path):
    digest = hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda: stream.read(1 << 20), b''):
            digest.update(block)
    return digest.hexdigest()


def inventory(path):
    expected = {}
    for where, fields in rows(path):
        if len(fields) != 2 or not DIGEST.fullmatch(fields[0]) or not DISC_PATH.fullmatch(fields[1]):
            raise ValueError(f'{where}: expected SHA256 DISC_PATH')
        digest, name = fields
        if name in expected:
            raise ValueError(f'{where}: duplicate disc file {name}')
        expected[name] = digest
    if BOOTSTRAP not in expected:
        raise ValueError(f'{path}: missing bootstrap {BOOTSTRAP}')
    return expected


def tracks(image):
    """The tracks the .gdi at image names, as Tracks, each its file's path as gdi reads it: beside the file a link at
    image names."""
    folder = image.resolve().parent
    found = []
    for line in [line for line in image.read_text(errors='replace').splitlines() if line.strip()][1:]:
        row = TRACK.fullmatch(line)
        if row is None:
            raise ValueError(f'{image}: unreadable track row {line.strip()!r}')
        found.append(Track(int(row[1]), int(row[2]), folder / (row[3] or row[4]), int(row[5] or 0)))
    return found


def identity(image, sources):
    """The SHA-256 of image, a .gdi, and of each of sources, its Tracks, by the name a rebuild gives its copy."""
    return {image.name: sha256(image), **{track.path.name: sha256(track.path) for track in sources}}


def bootstrap(track):
    """The 16 sectors that open track, a high-density Track, as an extraction's IP.BIN holds them: each sector's
    2,048 bytes of data, which a raw sector holds from byte 16 in mode 1 and from byte 24 in mode 2."""
    with track.path.open('rb') as stream:
        stream.seek(track.offset)
        raw = stream.read(16 * track.size)
    sectors = [raw[at:at + track.size] for at in range(0, len(raw), track.size)]
    if track.size == SECTOR:
        return b''.join(sectors)
    return b''.join(sector[16 if sector[15:16] == b'\1' else 24:][:SECTOR] for sector in sectors)


def retail_hashes(region=regions.DEFAULT):
    """Return the expected retail hash for each program on the selected disc."""
    return regions.originals(region)


def foreign(path, found, catalog, region):
    """Report a bootstrap mismatch and name the matching release when known."""
    said = regions.other(found, region, BOOTSTRAP)
    return ValueError(f'{path}: bootstrap differs from {BOOTSTRAP} in {catalog}' + (f': {said}' if said else ''))


def check_rooms(directory):
    """Hold the disc's files in directory to the rooms config/loads.txt gives their loads, as tools/dc_loads.py
    DIRECTORY does, naming each that its load would refuse."""
    result = run([sys.executable, Path(__file__).resolve().with_name('dc_loads.py'), directory], stdout=PIPE,
                 stderr=PIPE, text=True)
    if result.returncode:
        raise ValueError(result.stderr.strip() or f'dc_loads.py {directory}: exit {result.returncode}')


def check_payloads(image, expected, scratch, rooms=False):
    """Check the actual ISO9660 payloads independently of the rebuilder's placement report, and with rooms, hold
    them to their loads' rooms as check_rooms() does."""
    with tempfile.TemporaryDirectory(dir=scratch) as directory:
        gdi('extract', image, directory, *sorted(expected))
        for path, digest in expected.items():
            if sha256(Path(directory) / path) != digest:
                raise ValueError(f'{image}: {path} SHA-256 differs from its expected disc hash')
        if rooms:
            check_rooms(Path(directory))


def check_output(out):
    """A prior disc can be rebuilt in place only when its directory still holds its own files."""
    if os.path.lexists(out):
        check_published(out)


def check_published(out):
    """Raise ValueError, naming what differs, unless out is a directory that holds its receipt and each file the
    receipt names, and no other entry, each a file and not a link."""
    if out.is_dir() and not out.is_symlink() and (out / RECEIPT).is_file():
        record = json.loads((out / RECEIPT).read_text())
        if isinstance(record, dict) and record.get('format') == FORMAT:
            declared = record.get('files')
            if isinstance(declared, list) and all(isinstance(name, str) for name in declared) and RECEIPT not in declared:
                entries = {entry.name: entry for entry in out.iterdir()}
                named = {RECEIPT, *declared}
                faults = [f'{out / name}: named by {RECEIPT}, and missing' for name in sorted(named - entries.keys())]
                faults += [f'{entry}: not named by {RECEIPT}' if name not in named else f'{entry}: not a file'
                           for name, entry in sorted(entries.items())
                           if name not in named or not entry.is_file() or entry.is_symlink()]
                if faults:
                    raise ValueError('\n'.join(faults))
                return
    raise ValueError(f'{out}: holds no dc-disc output')


def published(out):
    """Fail, naming what differs, unless out, a path, holds a disc as a build publishes it, whole. make accept
    sums its files."""
    try:
        check_published(Path(out))
    except (OSError, ValueError) as error:
        fail(error)


def previous(out):
    """Where publishing out keeps its earlier disc until the new one is in place."""
    return out.with_name(out.name + PREVIOUS)


def work(out):
    """Where a build of out stages its disc, reclaimed by the next build if one is killed."""
    return out.with_name('.' + out.name + '.work')


def check_inputs(out, *inputs):
    """Refuse a build of out that reads one of inputs, paths, from a directory the build deletes or replaces:
    out, previous(out) or work(out)."""
    for removed in (out, previous(out), work(out)):
        held = removed.resolve()
        for path in inputs:
            whole = path.resolve()
            if held == whole or held in whole.parents:
                raise ValueError(f'{removed}: a build of {out} can delete this directory, which holds its input {path}')


@contextmanager
def staged_disc(out):
    """Publish a completed generation; restore a previous one left by an interruption."""
    # A build of NAME adopts NAME.previous and deletes .NAME.work beside it, where a build's mark shows it made it, so
    # no output may take either form of name.
    if out.name.startswith('.') or out.name.endswith(PREVIOUS):
        raise ValueError(f'{out}: a build of another output reserves this name')
    out.parent.mkdir(parents=True, exist_ok=True)
    # Parallel make invocations can share one output. Keep the last checked disc
    # available throughout verification and restore it if installing the new one fails.
    with (out.parent / ('.' + out.name + '.lock')).open('a') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        backup = previous(out)
        if os.path.lexists(backup):
            check_output(backup)
            if not os.path.lexists(out):
                backup.rename(out)
        check_output(out)
        scratch = work(out)
        if os.path.lexists(scratch):
            # a build killed before it marked its work leaves the directory empty
            if (scratch.is_symlink() or not scratch.is_dir()
                    or not (scratch / MARK).is_file() and any(scratch.iterdir())):
                raise ValueError(f'{scratch}: holds no work of a build of {out}, which would delete it; move it away')
            shutil.rmtree(scratch)
        scratch.mkdir()
        (scratch / MARK).touch()
        try:
            if backup.exists():
                # An interruption after installing the new image left both generations.
                backup.rename(scratch / 'interrupted')
            staged = scratch / 'disc'
            yield staged
            if out.exists():
                out.rename(backup)
            try:
                staged.rename(out)
            except BaseException:
                if backup.exists():
                    backup.rename(out)
                raise
            if backup.exists():
                backup.rename(scratch / 'previous')
        finally:
            shutil.rmtree(scratch)


def receipt(directory, image, manifest_hash, files, expected, edition, source_identity, region=regions.DEFAULT,
            additions=None):
    """Write the publication receipt of the GDI at image in directory: the programs of expected, a dict of their
    disc paths to their SHA-256, and those of additions, files the retail disc lacks, where the build adds any,
    each at its extent in files."""
    def placed(held):
        return {path: {'lba': files[path].start, 'bytes': files[path].size, 'sha256': held[path]}
                for path in sorted(held)}

    record = {'format': FORMAT, 'manifest_sha256': manifest_hash, 'gdi': image.name, 'region': region,
              'source': edition, 'source_identity': source_identity,
              'files': sorted(entry.name for entry in directory.iterdir()),
              'programs': placed(expected)}
    if additions:
        record['additions'] = placed(additions)
    with (directory / RECEIPT).open('x') as stream:
        json.dump(record, stream, indent=2)
        stream.write('\n')


def build(manifest, original, out, region=regions.DEFAULT):
    if original.is_dir():
        images = sorted(path for path in original.iterdir() if path.is_file() and path.suffix.lower() == '.gdi')
        if len(images) != 1:
            raise ValueError(f'{original}: expected one original .gdi and its tracks, found {len(images)}')
        original = images[0]
    # gdi accepts only sibling track names, beside the descriptor a link names
    check_inputs(out, manifest, original, original.resolve().parent)
    manifest_hash = sha256(manifest)
    products = replacements(manifest)
    originals = retail_hashes(region)
    listing = regions.catalog(region)
    catalog = inventory(listing)
    if products.keys() != originals.keys() or any(catalog.get(path) != digest for path, digest in originals.items()):
        raise ValueError(f'program inventory differs between the manifest, SHA256SUMS and the disc catalog, {listing}')
    sizes = {path: source.stat().st_size for path, (source, _) in products.items()}
    expected = {path: digest for path, (_, digest) in products.items()}
    files, free = disc_map(original)
    sources = tracks(original)
    if original.name == RECEIPT or any(track.path.name == RECEIPT for track in sources):
        raise ValueError(f'{original}: reserves {RECEIPT} for the publication receipt')
    check_inputs(out, *(source for source, _ in products.values()), *(track.path for track in sources))
    high = next((track for track in sources if track.start == HIGH), None)
    if high is None:
        raise ValueError(f'{original}: names no track at sector {HIGH}')
    # Check the bootstrap first so a wrong release gets a useful diagnostic.
    found = hashlib.sha256(bootstrap(high)).hexdigest()
    if found != catalog[BOOTSTRAP]:
        raise foreign(high.path, found, listing, region)
    if files.keys() != catalog.keys() - {BOOTSTRAP}:
        raise ValueError(f'{original}: files differ from the disc catalog of {regions.described(region)}, {listing}')
    stored = {**{path: catalog[path] for path in files}, **expected}
    places = placements(files, free, sizes)
    edits = []
    for path in sorted(products):
        edits.extend(('--replace', path, products[path][0]))
        if path in places:
            edits.extend(('--place', path, str(places[path])))
    # the rebuild's input, which the hashes after it show unchanged: gdi
    # holds each input's size and change time throughout its own run
    source_files = identity(original, sources)
    with staged_disc(out) as staged:
        scratch = staged.parent
        check_payloads(original, originals, scratch)
        gdi('rebuild', original, staged, *edits)
        image = staged / original.name
        check_payloads(image, stored, scratch, rooms=True)
        if hashlib.sha256(bootstrap(high._replace(path=staged / high.path.name))).hexdigest() != catalog[BOOTSTRAP]:
            raise ValueError(f'{staged / high.path.name}: bootstrap differs from {BOOTSTRAP} in {listing}')
        rebuilt, _ = disc_map(image)
        planned = dict(files)
        for path, size in sizes.items():
            old = files[path]
            planned[path] = Extent(places.get(path, old.start), sector_count(size), size, old.boot)
        if rebuilt != planned:
            raise ValueError(f'{image}: rebuilt file extents disagree with the plan')
        if sha256(manifest) != manifest_hash:
            raise ValueError(f'{manifest}: changed during the disc build')
        # gdi recreates the descriptor and each track it names under the same
        # names, and copies each but the high-density track unchanged
        if sorted(entry.name for entry in staged.iterdir()) != sorted(source_files):
            raise ValueError(f'{staged}: rebuilt files differ from those {original} names')
        for name, digest in source_files.items():
            if name != high.path.name and sha256(staged / name) != digest:
                raise ValueError(f'{staged / name}: differs from the file it copies')
        if identity(original, sources) != source_files:
            raise ValueError(f'{original}: a file of the disc changed during the disc build')
        receipt(staged, image, manifest_hash, rebuilt, expected, 'gdi', {'files_sha256': source_files}, region)


def main(argv=None):
    parser = argparse.ArgumentParser(prog='disc', description=__doc__)
    parser.add_argument('manifest', type=Path)
    parser.add_argument('gdi', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--region', default=regions.DEFAULT, help="the release the disc is, jp unless given")
    args = parser.parse_args(argv)
    try:
        build(args.manifest, args.gdi, args.output, args.region)
    except (OSError, ValueError) as error:
        fail(error)


if __name__ == '__main__':
    main()
