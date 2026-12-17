"""Build a GDI from an extracted retail disc and verify the finished data track."""

import argparse
import hashlib
from pathlib import Path

from config import fail
from dc_iso import HIGH, SECTOR, write_disc
from dc_manifest import replacements
from disc import (BOOTSTRAP, CATALOG, DISC_PATH, check_inputs, check_rooms, disc_map, foreign, inventory, receipt,
                  retail_hashes, sha256, staged_disc)
import regions


def verify_track(directory, extents, expected, bootstrap):
    """Use the independent GDI reader's ISO extents to read back every stored file."""
    mapped, _ = disc_map(directory / 'disc.gdi')
    if ({name: (extent.start, extent.size) for name, extent in mapped.items()} != extents
            or mapped.keys() != expected.keys()
            or '1ST_READ.BIN' not in mapped or not mapped['1ST_READ.BIN'].boot):
        raise ValueError('rebuilt ISO directory or boot entry differs from its placement plan')
    with (directory / 'track03.bin').open('rb') as track:
        if track.read(len(bootstrap)) != bootstrap:
            raise ValueError('high-density bootstrap differs from IP.BIN')
        for name, entry in sorted(mapped.items(), key=lambda pair: pair[1].start):
            track.seek((entry.start - HIGH) * SECTOR)
            digest = hashlib.sha256()
            remaining = entry.size
            while remaining:
                block = track.read(min(1 << 20, remaining))
                if not block:
                    raise ValueError(f'{name}: truncated in high-density track')
                digest.update(block)
                remaining -= len(block)
            if digest.hexdigest() != expected[name]:
                raise ValueError(f'{name}: high-density track differs from its expected SHA-256')
    return mapped


def additions_of(directory, catalog):
    """The files under directory, each by its path there, which is its path on the disc, as a dict of those paths to
    the files. Each must be a disc path none of catalog's names is, whatever their case."""
    if not directory.is_dir():
        raise ValueError(f'{directory}: missing additions directory')
    held = {name.upper() for name in catalog}
    added = {}
    for path in sorted(directory.rglob('*')):
        if path.is_dir() and not path.is_symlink():
            continue
        name = path.relative_to(directory).as_posix()
        if not path.is_file():
            raise ValueError(f'{path}: not a file the disc can hold')
        if not DISC_PATH.fullmatch(name):
            raise ValueError(f'{path}: {name} is not a disc path, such as SONIC2/EVENT/E0105.SQF')
        if name.upper() in held:
            raise ValueError(f'{path}: the disc holds {name} already')
        added[name] = path
    return added


def build(manifest, original, out, region=regions.DEFAULT, additions=None):
    """Build out's GDI from original's extraction with the manifest's programs in place of the disc's own, and with
    the files under additions, each at its path there, beside them."""
    check_inputs(out, manifest, original, *([additions] if additions else []))
    manifest_hash = sha256(manifest)
    products = replacements(manifest)
    check_inputs(out, *(source for source, _ in products.values()))
    retail = retail_hashes(region)
    listing = regions.catalog(region)
    catalog_hash = sha256(listing)
    expected = inventory(listing)
    if products.keys() != retail.keys() or any(expected.get(name) != digest for name, digest in retail.items()):
        raise ValueError(f'program inventory differs between the manifest, SHA256SUMS and the disc catalog, {listing}')
    files = {name: original / name for name in expected}
    # Read one extra byte to catch oversized bootstraps. Check the region
    # before reporting files absent from this release.
    if not files[BOOTSTRAP].is_file():
        raise ValueError(f'{files[BOOTSTRAP]}: missing from the extraction, whose bootstrap it holds')
    with files[BOOTSTRAP].open('rb') as stream:
        bootstrap = stream.read(16 * SECTOR + 1)
    bootstrap_hash = hashlib.sha256(bootstrap).hexdigest()
    if bootstrap_hash != expected[BOOTSTRAP]:
        raise foreign(files[BOOTSTRAP], bootstrap_hash, listing, region)
    for name, path in files.items():
        if not path.is_file():
            raise ValueError(f'{path}: missing file of the disc of {regions.described(region)}')
    check_inputs(out, *files.values())
    # The copied files are checked as they are written. Check the originals of
    # the programs separately, since their replacements supply those sectors.
    for name, (source, digest) in products.items():
        if sha256(files[name]) != retail[name]:
            raise ValueError(f'{files[name]}: differs from the original program of {regions.described(region)}')
        files[name] = source
        expected[name] = digest
    check_rooms(original)
    count = len(expected)
    added = additions_of(additions, expected) if additions else {}
    check_inputs(out, *added.values())
    for name, path in added.items():
        files[name] = path
        expected[name] = sha256(path)
    with staged_disc(out) as staged:
        staged.mkdir()
        extents = write_disc(staged, files, expected, bootstrap)
        mapped = verify_track(staged, extents, expected, bootstrap)
        if sha256(manifest) != manifest_hash:
            raise ValueError(f'{manifest}: changed during the disc build')
        if sha256(listing) != catalog_hash:
            raise ValueError(f'{listing}: changed during the disc build')
        programs = {name: digest for name, (_, digest) in products.items()}
        source = {'catalog_sha256': catalog_hash, 'file_count': count, 'bootstrap_sha256': bootstrap_hash}
        receipt(staged, staged / 'disc.gdi', manifest_hash, mapped, programs, 'extracted', source, region,
                {name: expected[name] for name in added})


def main(argv=None):
    parser = argparse.ArgumentParser(prog='dc_extracted', description=__doc__)
    parser.add_argument('manifest', type=Path)
    parser.add_argument('directory', type=Path, help='extracted retail disc including IP.BIN')
    parser.add_argument('output', type=Path)
    parser.add_argument('--region', default=regions.DEFAULT, help="the release the extraction is of, jp unless given")
    parser.add_argument('--additions', type=Path,
                        help='a directory of files the disc holds beside its own, each at its path there')
    parser.add_argument('--inventory', type=Path, help='expected contents of the additions directory')
    args = parser.parse_args(argv)
    try:
        if args.inventory:
            from sequence_flows import inventory as flow_inventory
            if not args.additions or flow_inventory(args.additions) != args.inventory.read_bytes():
                raise ValueError(f'{args.inventory}: sequence files changed or missing, remove this inventory to rebuild')
        build(args.manifest, args.directory, args.output, args.region, args.additions)
    except (OSError, ValueError) as error:
        fail(error)


if __name__ == '__main__':
    main()
