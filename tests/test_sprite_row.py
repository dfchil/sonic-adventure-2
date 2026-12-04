"""Draw a row of sprites that ends on the last of its cells, and read no cell past them."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from support import ROOT, compile_host


class SpriteRow(unittest.TestCase):
    def test_reads_no_cell_past_the_last(self):
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            subprocess.run([sys.executable, 'tools/body_data.py', '--stub', 'advertise',
                            'modules/advertise/menu_draw.c', work], cwd=ROOT, check=True)
            program = work / 'sprite-row'
            # gnu89, not c89, for the host's MAP_ANON. -O0 keeps each read the source spells, so a read of the
            # cell past the last faults even where nothing uses its width
            compile_host(program, '-std=gnu89', '-O0', '-I.', '-Isrc', '-Imodules', '-I', work / 'modules',
                         'tests/advertise/sprite_row.c')
            subprocess.run([program], check=True, timeout=10)
