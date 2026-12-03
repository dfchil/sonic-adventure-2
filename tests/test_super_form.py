"""TOGGLE_SUPER_FORM: the draw's tables, the tuning, the stage test and the manager's life (tests/ultimate/super_form.c)."""
import subprocess
import tempfile
import unittest
from pathlib import Path
from support import ROOT, compile_host

TABLES = ROOT / 'build/gen/src/player/sonic'


class SuperForm(unittest.TestCase):
    def test_super_form(self):
        if not (TABLES / 'sonic_animations.inc').exists() or not (TABLES / 'shadow_animations.inc').exists():
            self.skipTest('build/gen has no Sonic animation tables: build 1st_read first')
        with tempfile.TemporaryDirectory() as directory:
            program = Path(directory) / 'super_form'
            compile_host(program, '-std=c99', '-O2', '-DNONMATCHING', '-I.', '-Isrc', '-Imodules',
                         '-Ibuild/gen/src', 'tests/ultimate/super_form.c',
                         'engine/dc/ultimate/super_form.c', 'engine/dc/ultimate/super_form_table.c')
            subprocess.run([program], check=True)


if __name__ == '__main__':
    unittest.main()
