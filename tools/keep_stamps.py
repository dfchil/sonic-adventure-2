"""Finish GNU make 4.3's uncertain stamp comparisons before it updates targets.

make 4.3 can keep the final newline of a long $(file <...) read (Savannah
#58497), so the Makefile can't trust a stamp's text that it finds changed.
It writes the new text beside the stamp instead, as a proposal: a file at
the stamp's path with BATCH's file name appended. BATCH lists each such
stamp, one to a line. A proposal that holds its stamp's bytes is removed,
and any other replaces its stamp. BATCH is then removed. A file that can't
be read, replaced or removed fails, naming it.

BATCH is build/.stamps.*, as the Makefile's mktemp names it, and each
stamp lies under build/, its links followed. Any other fails, naming it,
before anything changes.
"""

import argparse
import os
from pathlib import Path

from config import content, fail

BUILD = Path('build')


def finish(batch):
    if batch.parent != BUILD or not batch.name.startswith('.stamps.'):
        fail(f'{batch}: not a batch of stamps, build/.stamps.*')
    # make ends each path with LF, so the bytes split there before os.fsdecode decodes them.
    # str.splitlines would also end a path at a character such as U+2028.
    # os.fsdecode turns any bytes into a name that open() encodes back to them.
    names = (os.fsdecode(name) for name in content(batch).split(b'\n') if name)
    # a Path drops ./ and doubled slashes, so a stamp listed in two spellings is finished once
    stamps = list(dict.fromkeys(Path(name) for name in names))
    build = BUILD.resolve()
    outside = [stamp for stamp in stamps
               if build not in stamp.resolve().parents
               or (stamp.parent.resolve() != build and build not in stamp.parent.resolve().parents)]
    if outside:
        fail(*(f'{stamp}: not under {BUILD}/' for stamp in outside))
    for stamp in stamps:
        proposed = stamp.with_name(stamp.name + batch.name)
        if content(proposed) == content(stamp):
            proposed.unlink()
        else:
            proposed.replace(stamp)
    batch.unlink()


def main():
    parser = argparse.ArgumentParser(prog='keep_stamps', description=__doc__.split('\n\n')[0])
    parser.add_argument('batch', metavar='BATCH', type=Path, help='the list of stamps, as the Makefile writes it')
    args = parser.parse_args()
    try:
        finish(args.batch)
    except OSError as error:
        fail(error)


if __name__ == '__main__':
    main()
