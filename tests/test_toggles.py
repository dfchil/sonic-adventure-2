"""VMU defaults, latches, room overrides, record taint and overlay lifetime."""
import subprocess
import tempfile
import unittest
from pathlib import Path
from support import compile_host

class Toggles(unittest.TestCase):
    def test_storage_and_lifecycle(self):
        with tempfile.TemporaryDirectory() as directory:
            program = Path(directory) / 'toggles'
            compile_host(program, '-std=c99', '-O2', '-DNONMATCHING', '-I.',
                         '-Isrc', '-Imodules', 'tests/save/ultres_toggles.c',
                         'engine/dc/ultimate/toggles.c',
                         'engine/dc/ultimate/toggles_taint.c',
                         'engine/dc/ultimate/toggles_stage.c',
                         'engine/dc/ultimate/toggles_page.c',
                         'engine/dc/ultimate/toggles_room.c')
            subprocess.run([program], check=True)

    def test_simple_toggles(self):
        """Upgrade masks, lives, the story total, quick restart and costumes."""
        with tempfile.TemporaryDirectory() as directory:
            program = Path(directory) / 'toggles_simple'
            compile_host(program, '-std=c99', '-O2', '-DNONMATCHING', '-I.',
                         '-Isrc', '-Imodules', 'tests/ultimate/toggles_simple.c',
                         'engine/dc/ultimate/toggles.c',
                         'engine/dc/ultimate/toggles_simple.c', '-lm')
            subprocess.run([program], check=True)

    def test_player_toggles(self):
        """Character select's picker and gate, the light dash button, the mech rows and Full Story's chaining."""
        with tempfile.TemporaryDirectory() as directory:
            program = Path(directory) / 'player_toggles'
            compile_host(program, '-std=c99', '-O2', '-DNONMATCHING', '-I.',
                         '-Isrc', '-Imodules', 'tests/ultimate/player_toggles.c',
                         'engine/dc/ultimate/toggles.c',
                         'engine/dc/ultimate/player_toggles.c',
                         'src/system/sequence.c')
            subprocess.run([program], check=True)
