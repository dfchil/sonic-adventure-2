"""A scan's store gives back its findings while the files they read hold, and only then."""
import os
from pathlib import Path
from unittest import mock

import body_inputs
import scan_cache
from scan_cache import Store
from support import TreeTest

# a time long past, which the tests give the tree's files and directories so
# that nothing in the tree changed lately, and give again as it was
PAST = 1_000_000_000


def age(*paths):
    """Give the files or directories at paths PAST as their times."""
    for path in paths:
        os.utime(path, (PAST, PAST))


def age_tree():
    """Give each directory of the tree PAST as its time."""
    age(*(top for top, _, _ in os.walk('.')))


class ScanCache(TreeTest):
    store = Path('build/test.scan')

    def setUp(self):
        super().setUp()
        # build/ itself is in the tree's top directory, which the store reads
        Path('build').mkdir()
        self.write('src/a.c', '#include "a.h"\n')
        self.write('src/a.h', 'int a;\n')
        age('src/a.c', 'src/a.h')
        age_tree()

    def put(self, *read):
        """Keep the finding 'found' for src/a.c, found by reading the files
        at the paths read."""
        store = Store(self.store)
        store.put('src/a.c', 'found', read)
        store.write()

    def test_a_finding_holds_while_its_files_do(self):
        self.put('src/a.c', Path('src/a.h'))
        self.assertEqual(Store(self.store).get('src/a.c'), 'found')

    def test_a_change_to_a_file_it_read_drops_a_finding(self):
        self.put('src/a.c', 'src/a.h')
        self.write('src/a.h', 'int a, b;\n')
        age('src/a.h')
        self.assertIsNone(Store(self.store).get('src/a.c'))

    def test_a_change_of_time_alone_keeps_a_finding(self):
        self.put('src/a.c', 'src/a.h')
        os.utime('src/a.h')
        self.assertEqual(Store(self.store).get('src/a.c'), 'found')

    def test_a_racy_time_leaves_the_digest_to_decide(self):
        # a second change within the clock's tick keeps the size and the time
        os.utime('src/a.h')
        then = os.stat('src/a.h').st_mtime_ns
        self.put('src/a.c', 'src/a.h')
        self.write('src/a.h', 'int b;\n')
        os.utime('src/a.h', ns=(then, then))
        self.assertIsNone(Store(self.store).get('src/a.c'))

    def test_a_new_file_in_the_tree_drops_every_finding(self):
        self.put('src/a.c', 'src/a.h')
        self.write('src/b.h', 'int b;\n')
        os.utime('src', (PAST + 1, PAST + 1))
        self.assertIsNone(Store(self.store).get('src/a.c'))

    def test_a_directory_changed_lately_has_no_time_a_later_run_matches(self):
        self.put('src/a.c', 'src/a.h')
        os.utime('src')
        self.assertIsNone(Store(self.store).get('src/a.c'))

    def test_a_change_to_the_scanning_code_drops_every_finding(self):
        self.write('tools/scan.py', 'SCAN = 1\n')
        age('tools/scan.py')
        age_tree()
        self.put('src/a.c', 'src/a.h')
        self.write('tools/scan.py', 'SCAN = 2\n')
        age('tools/scan.py')
        self.assertIsNone(Store(self.store).get('src/a.c'))

    def test_a_file_that_was_missing_drops_a_finding_once_it_is_there(self):
        self.put('src/a.c', 'offsets/src/a.bindings')
        self.assertEqual(Store(self.store).get('src/a.c'), 'found')
        # the tree's new directories would drop the store too: hold its shape
        with mock.patch.object(scan_cache, 'tree', return_value=scan_cache.tree()):
            self.write('offsets/src/a.bindings', 'text NAME 4\n')
            self.assertIsNone(Store(self.store).get('src/a.c'))

    def test_an_unreadable_store_is_empty(self):
        self.write(self.store, b'\xff, no JSON')
        self.assertIsNone(Store(self.store).get('src/a.c'))

    def test_a_run_keeps_only_what_it_got_or_put(self):
        store = Store(self.store)
        store.put('src/a.c', 'found', ['src/a.c'])
        store.put('src/gone.c', 'gone', ['src/a.c'])
        store.write()
        store = Store(self.store)
        self.assertEqual(store.get('src/a.c'), 'found')
        store.write()
        self.assertIsNone(Store(self.store).get('src/gone.c'))


class BodyInputs(TreeTest):
    def test_a_second_scan_reads_no_source_and_writes_the_same_rules(self):
        Path('build').mkdir()
        self.image('1st_read', 'file 1ST_READ.BIN\nD 0x00001000 0x00001010\nsrc/grid.c D 0x00001000 0x00001010\n')
        self.write('src/grid.c', 'static int first[2] = {\n#include "grid/first.inc"\n};\n')
        age('src/grid.c', 'config/1st_read/splits.txt')
        age_tree()
        rules = Path('build/body-inputs/sources.mk')
        body_inputs.write_rules(rules, [Path('src/grid.c')])
        first = rules.read_bytes()
        with mock.patch.object(body_inputs, 'source_inputs', side_effect=AssertionError('scanned again')):
            body_inputs.write_rules(rules, [Path('src/grid.c')])
        self.assertEqual(rules.read_bytes(), first)
