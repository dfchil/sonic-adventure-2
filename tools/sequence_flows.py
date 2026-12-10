"""Convert the sequences of the event MLT files into AICAflow flow files.

AICAforge's afx_mlt makes each sequence that plays a note an AFX flow bound to
the program banks it plays from, byte for byte as the game uploads them. The
game loads E_TEST.MLT before each event (src/sound/sound.c's EVENT_FILE), and
an event's channels that select no bank play its bank 0, so each event's MLT
converts with E_TEST.MLT beside it. The flows of one MLT go into one flow file,
its name with .SQF in place of .MLT, in the layout
engine/dc/aicaflow/sequences.h gives. An MLT without a note writes none.

The arguments are afx_mlt, the disc's directory of the event MLT files, the
directory that takes the flow files, and their directory on the disc. The tool
prints each flow file's path on the disc, a line each.
"""

import argparse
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
SHARED = 'E_TEST.MLT'
# afx_mlt's name for sequence NUMBER of sequence bank BANK of STEM.MLT
FLOW = re.compile(r'(?P<stem>.+)_(?P<bank>\d+)_(?P<number>\d+)\.afx')
# sdMidiPlay's bank and sequence are signed bytes
MOST = 127


def aligned(offset):
    return offset + -offset % ALIGN


def pack(flows):
    """The flow file of flows, (bank, number, AFX bytes) each, by bank and number."""
    flows = sorted(flows)
    if len({(bank, number) for bank, number, _ in flows}) != len(flows):
        raise ValueError('two flows of one sequence')
    head = bytearray(MAGIC + struct.pack('<I', len(flows)))
    body = bytearray()
    start = aligned(HEAD + RECORD * len(flows))
    for bank, number, data in flows:
        if not 0 <= bank <= MOST or not 0 <= number <= MOST or not data:
            raise ValueError(f'sequence {number} of bank {bank}: not a flow the game can play')
        head += struct.pack('<BBHII', bank, number, 0, start + len(body), len(data))
        body += data + bytes(-len(data) % ALIGN)
    return bytes(head + bytes(start - len(head)) + body)


def flows_of(directory, stem):
    """The flows afx_mlt wrote to directory for the MLT of stem, whatever the case of its name."""
    found = []
    for path in sorted(directory.glob('*.afx')):
        match = FLOW.fullmatch(path.name)
        if match is None:
            raise ValueError(f'{path}: not a name afx_mlt writes')
        if match['stem'].upper() == stem.upper():
            found.append((int(match['bank']), int(match['number']), path.read_bytes()))
    return found


def convert(afx_mlt, source, output, place):
    """Write output/STEM.SQF for each MLT of source with a note, and return their paths on the disc under place."""
    mlts = {path.name.upper(): path for path in source.iterdir() if path.suffix.upper() == '.MLT'}
    if SHARED not in mlts:
        raise ValueError(f'{source}: holds no {SHARED}, which each event plays from')
    written = []
    with tempfile.TemporaryDirectory() as scratch:
        for name, path in sorted(mlts.items()):
            into = Path(scratch) / name
            into.mkdir()
            inputs = [path] if name == SHARED else [path, mlts[SHARED]]
            result = run([afx_mlt, into, *inputs], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            if result.returncode:
                raise ValueError(f'{path}: afx_mlt failed\n{result.stderr.decode(errors="replace").rstrip()}')
            stem = Path(name).stem
            flows = flows_of(into, stem)
            if flows:
                save(output / f'{stem}.SQF', pack(flows))
                written.append(f'{place}/{stem}.SQF')
    return written


def main(argv=None):
    parser = argparse.ArgumentParser(prog='sequence_flows', description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('afx_mlt', type=Path)
    parser.add_argument('source', type=Path, help="the disc's directory of the event MLT files")
    parser.add_argument('output', type=Path, help='the directory that takes the flow files')
    parser.add_argument('place', help='their directory on the disc, such as SONIC2/EVENT')
    args = parser.parse_args(argv)
    try:
        for path in convert(args.afx_mlt, args.source, args.output, args.place):
            print(path)
    except (OSError, ValueError) as error:
        fail(error)


if __name__ == '__main__':
    main()
