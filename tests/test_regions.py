"""Check release metadata against the disc inventories and matching-build hashes."""

import contextlib
import hashlib
import io
import os
import re
import unittest
from pathlib import Path

import regions
from disc import BOOTSTRAP, inventory
from support import ROOT, TreeTest

JP_LINK, US_LINK = 'a' * 64, 'b' * 64
TABLE = f'jp  0  Japanese  HDR-0165  {JP_LINK}\nus  1  US  MK-51117  {US_LINK}  # the US\n'
JP_BOOT, US_BOOT, STAGE = 'c' * 64, 'd' * 64, 'e' * 64
SUMS = f'{JP_LINK}  {regions.LINK}\n{"f" * 64}  build/link/stg13/a.bin\n{JP_BOOT}  orig/1ST_READ.BIN\n' \
       f'{STAGE}  orig/SONIC2/STG13.PRS\n'


class Releases(TreeTest):
    def tree(self):
        self.write(regions.TABLE, TABLE)
        self.write(regions.SUMS, SUMS)
        self.write(regions.catalog('jp'), f'{JP_BOOT}  1ST_READ.BIN\n{"1" * 64}  IP.BIN\n{STAGE}  SONIC2/STG13.PRS\n')
        self.write(regions.catalog('us'), f'{US_BOOT}  1ST_READ.BIN\n{"2" * 64}  IP.BIN\n{STAGE}  SONIC2/STG13.PRS\n')

    def test_reads_each_release_in_the_tables_order(self):
        self.tree()
        self.assertEqual(list(regions.regions().values()),
                         [regions.Region('jp', 0, 'Japanese', 'HDR-0165', JP_LINK),
                          regions.Region('us', 1, 'US', 'MK-51117', US_LINK)])
        self.assertEqual(regions.region('us').value, 1)
        self.assertTrue(self.fails(regions.region, 'uk').endswith(
            ': REGION=uk: config/regions.txt names no such release; it names jp, us'))

    def test_refuses_a_row_out_of_form_and_a_table_without_the_trees_own_release(self):
        row = f'us  1  US  MK-51117  {US_LINK}\n'
        for table, said in ((TABLE + 'eu  2  European\n', 'config/regions.txt:3: not a row: REGION VALUE RELEASE '
                                                              'PRODUCT LINK_SHA256'),
                            (TABLE + row.replace('us', 'USA'), 'config/regions.txt:3: USA: not a name of two '
                                                                 'lowercase letters'),
                            (TABLE + row.replace('us  1', 'eu  256'), 'config/regions.txt:3: 256: not a value '
                                                                       'game_state.region holds, 0 to 255'),
                            (TABLE + row.replace(US_LINK, 'b' * 63), f'config/regions.txt:3: {"b" * 63}: not the '
                                                                       f'SHA-256 of {regions.LINK}'),
                            (TABLE + row, 'config/regions.txt:3: us or its value 1 has a row already'),
                            (TABLE + row.replace('us', 'eu'), 'config/regions.txt:3: eu or its value 1 has a row '
                                                               'already'),
                            (row, 'config/regions.txt: no row for jp, the release SHA256SUMS records')):
            with self.subTest(said):
                self.write(regions.TABLE, table)
                self.assertTrue(self.fails(regions.regions).endswith(f': {said}'), self.fails(regions.regions))

    def test_gives_another_release_sha256sums_with_its_own_two_lines(self):
        self.tree()
        self.assertEqual(regions.sums('jp'), SUMS)
        self.assertEqual(regions.sums('us'), SUMS.replace(JP_LINK, US_LINK).replace(JP_BOOT, US_BOOT))
        self.assertEqual(regions.originals(), {'1ST_READ.BIN': JP_BOOT, 'SONIC2/STG13.PRS': STAGE})
        self.assertEqual(regions.originals('us'), {'1ST_READ.BIN': US_BOOT, 'SONIC2/STG13.PRS': STAGE})

    def test_refuses_sums_that_lack_a_line_another_release_takes_its_own_hash_for(self):
        self.tree()
        for path in (regions.LINK, 'orig/1ST_READ.BIN'):
            with self.subTest(path):
                self.write(regions.SUMS, ''.join(line for line in SUMS.splitlines(True)
                                                 if not line.endswith(f'  {path}\n')))
                self.assertNotIn(path, regions.sums('jp'))
                self.assertTrue(self.fails(regions.sums, 'us').endswith(
                    f'SHA256SUMS: 0 lines for {path}, which the US release, MK-51117 takes its own hash for, and '
                    'not 1'))
        self.write(regions.catalog('us'), f'{STAGE}  SONIC2/STG13.PRS\n')
        self.write(regions.SUMS, SUMS)
        self.assertTrue(self.fails(regions.sums, 'us').endswith('config/us-disc.sha256: no line for 1ST_READ.BIN'))

    def test_names_the_release_a_program_or_a_bootstrap_is_and_the_region_that_builds_it(self):
        self.tree()
        self.assertEqual(regions.whose(US_BOOT), 'us')
        self.assertEqual(regions.whose('2' * 64, BOOTSTRAP), 'us')
        self.assertIsNone(regions.whose(STAGE))
        self.assertEqual(regions.other(US_BOOT, 'jp'),
                         'it is 1ST_READ.BIN of the US release, MK-51117, and this build is of the Japanese release, '
                         'HDR-0165: give make REGION=us for that disc')
        self.assertEqual((regions.other(US_BOOT, 'us'), regions.other('0' * 64, 'jp')), ('', ''))
        Path(regions.TABLE).unlink()
        self.assertIsNone(regions.whose(US_BOOT))
        self.assertEqual(regions.described('jp'), 'the release jp')

    def run_main(self, *argv):
        said = io.StringIO()
        with contextlib.redirect_stdout(said):
            regions.main([str(arg) for arg in argv])
        return said.getvalue()

    def test_writes_a_release_s_sums_once_and_prints_its_value(self):
        self.tree()
        out = Path('build/sums/us.txt')
        self.assertEqual(self.run_main('us', out), '1\n')
        self.assertEqual(out.read_text(), regions.sums('us'))
        # An unchanged sums file must keep its timestamp for incremental builds.
        os.utime(out, (1, 1))
        self.assertEqual(self.run_main('us', out), '1\n')
        self.assertEqual(out.stat().st_mtime, 1)
        self.write(regions.SUMS, SUMS.replace(STAGE, '0' * 64))
        self.run_main('us', out)
        self.assertEqual(out.read_text(), regions.sums('us'))
        self.assertNotEqual(out.stat().st_mtime, 1)
        self.assertTrue(self.fails(regions.main, ['uk', 'build/sums/uk.txt']).endswith('names jp, us'))
        self.assertFalse(Path('build/sums/uk.txt').exists())

    def test_whose_names_another_release_s_program_and_says_nothing_of_any_other_file(self):
        self.tree()
        self.write('program', b'the US program')
        self.write('stage', b'a stage')
        digest = hashlib.sha256(b'the US program').hexdigest()
        self.write(regions.catalog('us'), f'{digest}  1ST_READ.BIN\n')
        self.assertEqual(self.run_main('--whose', 'program'),
                         'program: it is 1ST_READ.BIN of the US release, MK-51117, and this build is of the Japanese '
                         'release, HDR-0165: give make REGION=us for that disc\n')
        self.assertEqual(self.run_main('--whose', 'program', '--for', 'us'), '')
        self.assertEqual(self.run_main('--whose', 'stage'), '')


class Tree(unittest.TestCase):
    """Check the repository's release table and disc inventories."""

    # File count and SHA-256 of each complete inventory.
    CATALOGS = {'jp': (2568, '6aa182e69856ba8cfbfb017fe7b7c7b6c879c02693faf2dcef106b38e008f9ef'),
                'us': (2573, '7f84c3bd1f4c7f60154d0a270f697e5d5d9cd98049b81abb506feec66694dfa7'),
                'eu': (2595, 'dd2d6c59cd4fb17d714dc395b1820250898f91e84bb6f40e1e93247d2ce60f7c')}

    def setUp(self):
        home = os.getcwd()
        self.addCleanup(os.chdir, home)
        os.chdir(ROOT)

    def test_the_table_gives_each_release_the_value_the_game_s_header_names(self):
        header = (ROOT / 'src/system/game_state.h').read_text()
        named = {name: int(value) for name, value in re.findall(r'^#define REGION_([A-Z]+) (\d+)$', header, re.M)}
        self.assertEqual(named, {'JAPAN': 0, 'US': 1, 'EUROPE': 2})
        self.assertEqual({found.release: found.value for found in regions.regions().values()},
                         {'Japanese': named['JAPAN'], 'US': named['US'], 'European': named['EUROPE']})
        self.assertEqual(list(regions.regions()), ['jp', 'us', 'eu'])
        main = (ROOT / 'src/main.c').read_text()
        self.assertIn('#ifndef REGION\n#define REGION REGION_JAPAN\n#endif\n', main)
        self.assertIn('    REGION, /* region */\n', main)

    def test_each_release_has_its_inventory_whole(self):
        for name, (count, digest) in self.CATALOGS.items():
            with self.subTest(name):
                path = regions.catalog(name)
                self.assertEqual(len(inventory(path)), count)
                self.assertEqual(hashlib.sha256(path.read_bytes()).hexdigest(), digest)
        self.assertEqual(set(self.CATALOGS), set(regions.regions()))

    def test_sha256sums_records_the_japanese_release(self):
        text = (ROOT / 'SHA256SUMS').read_text()
        self.assertEqual(regions.sums('jp'), text)
        self.assertIn(f'{regions.region("jp").link}  {regions.LINK}\n', text)
        self.assertIn(f'{regions.boot_hash("jp")}  orig/{regions.BOOT}\n', text)

    def test_another_release_s_sums_differ_in_its_program_and_main_c_s_link_alone(self):
        ours = (ROOT / 'SHA256SUMS').read_text().splitlines()
        for name in ('us', 'eu'):
            with self.subTest(name):
                theirs = regions.sums(name).splitlines()
                self.assertEqual(len(theirs), len(ours))
                self.assertEqual([(a[66:], b[66:]) for a, b in zip(ours, theirs) if a != b],
                                 [(regions.LINK,) * 2, (f'orig/{regions.BOOT}',) * 2])
                self.assertIn(f'{regions.region(name).link}  {regions.LINK}', theirs)
                self.assertIn(f'{regions.boot_hash(name)}  orig/{regions.BOOT}', theirs)

    def test_the_discs_differ_in_the_program_the_bootstrap_and_the_browser_s_files_alone(self):
        catalogs = {name: inventory(regions.catalog(name)) for name in regions.regions()}
        names = sorted(catalogs)
        for index, one in enumerate(names):
            for two in names[index + 1:]:
                with self.subTest(one=one, two=two):
                    differing = {path for path in catalogs[one].keys() | catalogs[two].keys()
                                 if catalogs[one].get(path) != catalogs[two].get(path)}
                    self.assertLessEqual({regions.BOOT, BOOTSTRAP}, differing)
                    self.assertEqual({path for path in differing
                                      if path not in (regions.BOOT, BOOTSTRAP, '2_DP.BIN')
                                      and not path.startswith('DP')}, set())
        shared = [path for path in catalogs['jp'] if path.startswith('SONIC2/')]
        self.assertEqual(len(shared), 2484)


if __name__ == '__main__':
    unittest.main()
