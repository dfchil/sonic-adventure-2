"""The ULTIMATE page's Chao toggles over the Chao's own code: CHAO LIFE, CHAO GROWTH and CHAO LIFESPAN."""

import subprocess
import tempfile
import unittest
from pathlib import Path

from csource import GCC, code, parse
from support import ROOT, compile_host

STATICS = (('modules/chao/cocoon.c', 'can_reincarnate'), ('modules/chao/intention.c', 'score_death'))


class ChaoToggles(unittest.TestCase):
    def test_death_growth_and_lifespan(self):
        bodies = []
        for path, name in STATICS:
            source = code(ROOT / path, GCC)
            found = [block for block in parse(source).blocks if block.name == name]
            self.assertEqual(len(found), 1, name)
            block = found[0]
            bodies.append(' '.join(token.text for token in block.head) + ' ' +
                          source[block.opening.start:block.closing.end])
        with tempfile.TemporaryDirectory() as directory:
            scratch = Path(directory)
            (scratch / 'toggles.inc').write_text('\n'.join(bodies) + '\n')
            program = scratch / 'chao-toggles'
            compile_host(program, '-std=c89', '-O2', '-Dinline=__inline__', '-D_builtin_fabsf=__builtin_fabsf',
                         '-I', scratch, '-I.', '-Isrc', '-Imodules', 'tests/chao/toggles.c', 'modules/chao/life.c',
                         '-lm')
            subprocess.run([program], check=True)


if __name__ == '__main__':
    unittest.main()
