"""Convert the sequences the game plays as sequences into AICAflow flow files.

AICAforge's afx_mlt makes each sequence of an MLT file that plays a note an
AFX flow bound to the program banks it plays from, byte for byte as the game
uploads them, or where the sequence loops forever, an AFM song, which plays
until the game stops it. A flow file takes either. The game plays a sound of
its lists as a sequence where the sound's number is 50 or more, where its
bank is 6, or where its list flags it (src/sound/sound.c's sound_plays_as).
Two lists flag any: an event's flags sequence 0 of bank 4
(modules/event/loader.c), and the Chao world's flags sequences 0 to 14 of
bank 4, which CHAO_SOUND_STD.MLT holds (modules/chao/sound_banks.c). The
flows of those sequences go on the disc, and no others.

The disc holds the events' MLT files in SONIC2/EVENT, and the game's others
in SONIC2, packed as PRS files, which prskit unpacks. The game loads
E_TEST.MLT before each event (src/sound/sound.c's EVENT_FILE), and an
event's channels that select no bank play its bank 0, so each event's MLT
converts with E_TEST.MLT beside it. The sequences the game plays of any
other MLT play from its own banks, so it converts alone. The flows of one
MLT go into one flow file beside it, its name with .SQF in place of .MLT or
.PRS, in the layout engine/dc/aicaflow/sequences.h gives. An MLT without
notes gets an empty table so a missing file always signals a load failure.

The arguments are afx_mlt, prskit, the disc's SONIC2 directory and the
directory that takes its flow files.
"""

import argparse
import hashlib
from pathlib import Path
import re
import struct
import subprocess
import tempfile

from config import fail, save
from tool_process import run


MAGIC = b'SQF1'
HEAD = 8
RECORD = 12
ALIGN = 32
MAX_FLOWS = 128
WORK_BYTES = 2 * 1024 * 1024
EVENTS = 'EVENT'
SHARED = 'E_TEST.MLT'
# a PRS stream opens with a byte of flags, read from its lowest bit, one for
# each item after it, where 1 marks a byte as it is. nothing precedes its
# first four bytes for them to copy, so a PRS file of an MLT opens with four
# such flags and the MLT's magic
MLT_MAGIC = b'SMLT'
LITERALS = 0x0F
# src/sound/sound.c's SEQUENCE_NUMBER and SEQUENCE_BANK
SEQUENCE_NUMBER = 50
SEQUENCE_BANK = 6
# the other sequences that a list flags SOUND_SEQUENCE: an event's, and
# those of the MLTs named
EVENT_FLAGGED = frozenset({(4, 0)})
FLAGGED = {'CHAO_SOUND_STD': frozenset((4, number) for number in range(15))}
# afx_mlt's name for sequence NUMBER of sequence bank BANK of STEM.MLT: a
# flow, or a song
FLOW = re.compile(r'(?P<stem>.+)_(?P<bank>\d+)_(?P<number>\d+)\.af[xm]')
# sdMidiPlay's bank and sequence are signed bytes
MOST = 127


def aligned(offset):
    return offset + -offset % ALIGN


def pack(flows):
    """The flow file of flows, (bank, number, AFX or AFM bytes) each, by bank and number."""
    flows = sorted(flows)
    if len(flows) > MAX_FLOWS:
        raise ValueError('more than 128 sequences in one file')
    if len({(bank, number) for bank, number, _ in flows}) != len(flows):
        raise ValueError('two flows of one sequence')
    head = bytearray(MAGIC + struct.pack('<I', len(flows)))
    body = bytearray()
    start = aligned(HEAD + RECORD * len(flows))
    for bank, number, data in flows:
        if bank > MOST or number > MOST or not data:
            raise ValueError(f'sequence {number} of bank {bank}: not a flow the game can play')
        if start + len(body) + aligned(len(data)) > WORK_BYTES:
            raise ValueError('sequence file exceeds the 2 MiB work area')
        head += struct.pack('<BBHII', bank, number, 0, start + len(body), len(data))
        body += data + bytes(-len(data) % ALIGN)
    return bytes(head + bytes(start - len(head)) + body)


def flows_of(directory, stem):
    """The flows afx_mlt wrote to directory for the MLT of stem, whatever the case of its name."""
    found = []
    for path in sorted(directory.glob('*.af[xm]')):
        match = FLOW.fullmatch(path.name)
        if match is None:
            raise ValueError(f'{path}: not a name afx_mlt writes')
        if match['stem'].upper() == stem.upper():
            found.append((int(match['bank']), int(match['number']), path.read_bytes()))
    return found


def plays_as_sequence(bank, number, flagged):
    """Whether the game plays sequence number of bank as a sequence, where its list flags those of flagged."""
    return number >= SEQUENCE_NUMBER or bank == SEQUENCE_BANK or (bank, number) in flagged


def named(directory, suffix):
    """The files of directory whose names end in suffix, whatever their case, by their names in upper case."""
    return {path.name.upper(): path for path in directory.iterdir()
            if path.suffix.upper() == suffix and path.is_file()}


def subdirectory(directory, name):
    """The directory of directory called name, whatever its case."""
    for path in directory.iterdir():
        if path.name.upper() == name and path.is_dir():
            return path
    raise ValueError(f'{directory}: holds no {name} directory')


def packs_mlt(path):
    """Whether the PRS file at path packs an MLT."""
    with path.open('rb') as file:
        head = file.read(1 + len(MLT_MAGIC))
    return len(head) == 1 + len(MLT_MAGIC) and head[0] & LITERALS == LITERALS and head[1:] == MLT_MAGIC


def checked(argv, what):
    """Run argv, and fail where it fails, naming what with its complaint."""
    result = run(argv, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if result.returncode:
        raise ValueError(f'{what}: {Path(argv[0]).name} failed\n{result.stderr.decode(errors="replace").rstrip()}')


def played(afx_mlt, scratch, inputs, flagged):
    """The flows of the sequences the game plays as sequences of the first of inputs, converted beside the others."""
    with tempfile.TemporaryDirectory(dir=scratch) as into:
        checked([afx_mlt, into, *inputs], inputs[0])
        return [(bank, number, data) for bank, number, data in flows_of(Path(into), inputs[0].stem)
                if plays_as_sequence(bank, number, flagged)]


def convert(afx_mlt, prskit, source, output):
    """Write output/STEM.SQF for each MLT of source, the disc's SONIC2, and output/EVENT/STEM.SQF for each
    event's."""
    events = subdirectory(source, EVENTS)
    event_mlts = named(events, '.MLT')
    if SHARED not in event_mlts:
        raise ValueError(f'{events}: holds no {SHARED}, which each event plays from')

    def write(flows, where):
        save(output / where, pack(flows))

    with tempfile.TemporaryDirectory() as scratch:
        for name, path in sorted(named(source, '.PRS').items()):
            if packs_mlt(path):
                stem = Path(name).stem
                mlt = Path(scratch) / f'{stem}.MLT'
                checked([prskit, 'decompress', path, mlt], path)
                write(played(afx_mlt, scratch, [mlt], FLAGGED.get(stem, frozenset())), f'{stem}.SQF')
        for name, path in sorted(event_mlts.items()):
            inputs = [path] if name == SHARED else [path, event_mlts[SHARED]]
            write(played(afx_mlt, scratch, inputs, EVENT_FLAGGED), f'{EVENTS}/{Path(name).stem}.SQF')


def inventory(root):
    """The lengths and SHA-256 hashes of a complete generation of disc additions."""
    if not root.is_dir():
        raise ValueError(f'{root}: missing sequence directory')
    rows = []
    for path in sorted(root.rglob('*')):
        if path.is_file():
            data = path.read_bytes()
            rows.append(f'{path.relative_to(root).as_posix()} {len(data)} {hashlib.sha256(data).hexdigest()}\n')
    return ''.join(rows).encode()


def publish(afx_mlt, prskit, source, package):
    """Only replace a previous conversion once all files and the inventory are ready."""
    package.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=package.parent) as scratch:
        ready = Path(scratch) / 'ready'
        previous = Path(scratch) / 'previous'
        root = ready / 'disc'
        (root / 'SONIC2').mkdir(parents=True)
        convert(afx_mlt, prskit, source, root / 'SONIC2')
        save(ready / 'flows.txt', inventory(root))
        if package.exists():
            package.rename(previous)
        try:
            ready.rename(package)
        except OSError:
            if previous.exists():
                previous.rename(package)
            raise


def main(argv=None):
    parser = argparse.ArgumentParser(prog='sequence_flows', description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('afx_mlt', type=Path)
    parser.add_argument('prskit', type=Path)
    parser.add_argument('source', type=Path, help="the disc's SONIC2 directory")
    parser.add_argument('output', type=Path, help='the directory that takes its flow files')
    parser.add_argument('--package', action='store_true', help='publish a disc tree with its inventory')
    args = parser.parse_args(argv)
    try:
        action = publish if args.package else convert
        action(args.afx_mlt, args.prskit, args.source, args.output)
    except (OSError, ValueError) as error:
        fail(error)


if __name__ == '__main__':
    main()
