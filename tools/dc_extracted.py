"""Build a GDI from an extracted retail disc and verify the finished data track."""

import argparse
import hashlib
from pathlib import Path

from config import fail
from dc_iso import HIGH, SECTOR, write_disc
from dc_manifest import replacements
from disc import (BOOTSTRAP, CATALOG, check_inputs, check_rooms, disc_map, foreign, inventory, receipt, retail_hashes,
                  sha256, staged_disc)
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


def build(manifest, original, out, region=regions.DEFAULT):
    check_inputs(out, manifest, original)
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
    with staged_disc(out) as staged:
        staged.mkdir()
        extents = write_disc(staged, files, expected, bootstrap)
        mapped = verify_track(staged, extents, expected, bootstrap)
        if sha256(manifest) != manifest_hash:
            raise ValueError(f'{manifest}: changed during the disc build')
        if sha256(listing) != catalog_hash:
            raise ValueError(f'{listing}: changed during the disc build')
        programs = {name: digest for name, (_, digest) in products.items()}
        source = {'catalog_sha256': catalog_hash, 'file_count': len(expected), 'bootstrap_sha256': bootstrap_hash}
        receipt(staged, staged / 'disc.gdi', manifest_hash, mapped, programs, 'extracted', source, region)


def main(argv=None):
    parser = argparse.ArgumentParser(prog='dc_extracted', description=__doc__)
    parser.add_argument('manifest', type=Path)
    parser.add_argument('directory', type=Path, help='extracted retail disc including IP.BIN')
    parser.add_argument('output', type=Path)
    parser.add_argument('--region', default=regions.DEFAULT, help="the release the extraction is of, jp unless given")
    args = parser.parse_args(argv)
    try:
        build(args.manifest, args.directory, args.output, args.region)
    except (OSError, ValueError) as error:
        fail(error)


if __name__ == '__main__':
    main()
