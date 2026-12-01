"""The leaderboards' uploads (engine/dc/ultimate/lboard/upload.c)."""
import subprocess
import tempfile
import unittest
from pathlib import Path

from support import compile_host


class Uploads(unittest.TestCase):
    """The save's bests by board, tainted bests held back, LB_SUBMIT's frame,
    the resend after a drop, nothing offline."""

    def test_entries_and_submits(self):
        with tempfile.TemporaryDirectory() as directory:
            program = Path(directory) / 'lboard-upload'
            compile_host(program, '-std=gnu99', '-O1', '-I.', '-Isrc', '-Imodules',
                         'tests/ultimate/lboard_upload.c')
            subprocess.run([program], check=True)


if __name__ == '__main__':
    unittest.main()
