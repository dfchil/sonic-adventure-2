"""Prepare the matching build's checksums for a retail release.

    python3 tools/regions.py REGION SUMS
    python3 tools/regions.py --whose FILE [--for REGION]

The first form writes SUMS and prints the byte to compile into src/main.c.
The second identifies a boot executable from another release.
"""

import argparse
import hashlib
import re
from collections import namedtuple
from pathlib import Path

from config import content, fail, rows, save

TABLE = Path('config/regions.txt')
SUMS = Path('SHA256SUMS')
DEFAULT = 'jp'
BOOT = '1ST_READ.BIN'
LINK = 'build/link/1st_read/src/main.bin'
NAME = re.compile(r'[a-z]{2}')
VALUE = re.compile(r'[0-9]|[1-9][0-9]{0,2}')
DIGEST = re.compile(r'[0-9a-f]{64}')

Region = namedtuple('Region', 'name value release product link')


def regions(path=TABLE):
    """Read config/regions.txt in file order, keyed by region name."""
    found = {}
    for where, fields in rows(path):
        if len(fields) != 5:
            fail(f'{where}: not a row: REGION VALUE RELEASE PRODUCT LINK_SHA256')
        name, value, release, product, link = fields
        if not NAME.fullmatch(name):
            fail(f'{where}: {name}: not a name of two lowercase letters')
        if not VALUE.fullmatch(value) or int(value) > 255:
            fail(f'{where}: {value}: not a value game_state.region holds, 0 to 255')
        if not DIGEST.fullmatch(link):
            fail(f"{where}: {link}: not the SHA-256 of {LINK}")
        if name in found or any(int(value) == other.value for other in found.values()):
            fail(f'{where}: {name} or its value {value} has a row already')
        found[name] = Region(name, int(value), release, product, link)
    if DEFAULT not in found:
        fail(f'{path}: no row for {DEFAULT}, the release {SUMS} records')
    return found


def region(name):
    found = regions()
    if name not in found:
        fail(f'REGION={name}: {TABLE} names no such release; it names {", ".join(found)}')
    return found[name]


def catalog(name=DEFAULT):
    return Path(f'config/{name}-disc.sha256')


def described(name):
    """Format the release name and product number for diagnostics."""
    found = regions().get(name) if TABLE.is_file() else None
    return f'the {found.release} release, {found.product}' if found else f'the release {name}'


def boot_hash(name):
    for where, fields in rows(catalog(name)):
        if len(fields) == 2 and fields[1] == BOOT and DIGEST.fullmatch(fields[0]):
            return fields[0]
    fail(f'{catalog(name)}: no line for {BOOT}')


def sums(name):
    """Return SHA256SUMS with the boot executable and main link hashes for this release."""
    if name == DEFAULT:
        return content(SUMS).decode()
    replaced = {f'orig/{BOOT}': boot_hash(name), LINK: region(name).link}
    lines = content(SUMS).decode().splitlines()
    counts = {path: sum(line.endswith(f'  {path}') for line in lines) for path in replaced}
    missing = [path for path, count in counts.items() if count != 1]
    if missing:
        fail(*(f'{SUMS}: {counts[path]} lines for {path}, which {described(name)} takes its own hash for, and not 1'
               for path in missing))
    return ''.join(f'{replaced.get(line[66:], line[:64])}  {line[66:]}\n' for line in lines)


def originals(name=DEFAULT):
    """Map original disc paths to their expected SHA-256 hashes."""
    found = {}
    for number, line in enumerate(sums(name).splitlines(), 1):
        fields = line.split()
        if len(fields) != 2 or not DIGEST.fullmatch(fields[0]):
            fail(f'{SUMS}:{number}: not a line: a SHA-256, two spaces and a path')
        if fields[1].startswith('orig/'):
            if fields[1][5:] in found:
                fail(f'{SUMS}:{number}: a second line for {fields[1]}')
            found[fields[1][5:]] = fields[0]
    return found


def whose(digest, file=BOOT):
    """Identify a release by its boot executable or bootstrap hash. Return None for an unknown hash."""
    if not TABLE.is_file():
        return None
    for name in regions():
        if catalog(name).is_file() and any(fields == [digest, file] for _, fields in rows(catalog(name))):
            return name
    return None


def other(digest, name, file=BOOT):
    """Suggest the matching REGION setting if the file belongs to another known release."""
    found = whose(digest, file)
    if found is None or found == name:
        return ''
    return (f'it is {file} of {described(found)}, and this build is of {described(name)}: '
            f'give make REGION={found} for that disc')


def main(argv=None):
    parser = argparse.ArgumentParser(prog='regions', description=__doc__.split('\n\n')[0])
    parser.add_argument('region', metavar='REGION', nargs='?', help='a release the table names')
    parser.add_argument('sums', metavar='SUMS', nargs='?', type=Path, help="where to write the release's sums")
    parser.add_argument('--whose', metavar='FILE', type=Path, help="name the release FILE is the program of")
    parser.add_argument('--for', dest='built', metavar='REGION', default=DEFAULT,
                        help='with --whose, the release the build is of, jp unless given')
    args = parser.parse_args(argv)
    if args.whose is not None:
        if args.region is not None or not args.whose.is_file():
            parser.error('--whose takes one FILE, and no REGION')
        said = other(hashlib.sha256(content(args.whose)).hexdigest(), args.built)
        if said:
            print(f'{args.whose}: {said}')
        return
    if args.region is None or args.sums is None:
        parser.error('give REGION and SUMS, or --whose FILE')
    value = region(args.region).value
    text = sums(args.region).encode()
    if not args.sums.is_file() or args.sums.read_bytes() != text:
        save(args.sums, text)
    print(value)


if __name__ == '__main__':
    main()
