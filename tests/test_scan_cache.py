"""A scan's store gives back its findings while the files they read hold, and only then."""
import json
import os
from pathlib import Path
from unittest import mock

import body_inputs
import scan_cache
from scan_cache import Store
from support import TreeTest

# a time long past, which the tests give the tree's files so that none of
# them changed lately
PAST = 1_000_000_000


def age(*paths):
    """Give the files or directories at paths PAST as their times."""
    for path in paths:
        os.utime(path, (PAST, PAST))


class ScanCache(TreeTest):
    store = Path('build/test.scan')

    def setUp(self):
        super().setUp()
        # build/ itself is in the tree's top directory, which the store reads
        Path('build').mkdir()
        self.write('src/a.c', '#include "a.h"\n')
        self.write('src/a.h', 'int a;\n')
        age('src/a.c', 'src/a.h')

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
        self.put('src/a.c', 'src/a.h')
        os.utime('src/a.h')
        then = os.stat('src/a.h').st_mtime_ns
        store = Store(self.store)
        self.assertEqual(store.get('src/a.c'), 'found')
        store.write()
        self.write('src/a.h', 'int b;\n')
        os.utime('src/a.h', ns=(then, then))
        self.assertIsNone(Store(self.store).get('src/a.c'))
        # A later run must not trust the racy timestamp either.
        with mock.patch.object(scan_cache.time, 'time_ns', return_value=then + 2 * scan_cache.RACY_NS):
            self.assertIsNone(Store(self.store).get('src/a.c'))

    def test_save_during_scan_prevents_caching(self):
        store = Store(self.store)
        # Simulate a save after the scanner reads the header.
        self.write('src/a.h', 'int a, b;\n')
        store.put('src/a.c', 'found', ['src/a.c', 'src/a.h'])
        store.write()
        self.assertIsNone(Store(self.store).get('src/a.c'))

    def test_recent_save_before_scan_is_cached(self):
        self.put('src/a.c', 'src/a.h')
        self.write('src/a.h', 'int c;\n')
        store = Store(self.store)
        self.assertIsNone(store.get('src/a.c'))
        store.put('src/a.c', 'found again', ['src/a.c', 'src/a.h'])
        store.write()
        self.assertEqual(Store(self.store).get('src/a.c'), 'found again')

    def test_second_save_during_rescan_prevents_caching(self):
        self.put('src/a.c', 'src/a.h')
        self.write('src/a.h', 'int c;\n')
        store = Store(self.store)
        self.assertIsNone(store.get('src/a.c'))
        self.write('src/a.h', 'int d;\n')
        store.put('src/a.c', 'found again', ['src/a.c', 'src/a.h'])
        store.write()
        self.assertIsNone(Store(self.store).get('src/a.c'))

    def test_touch_only_rehashes_once(self):
        self.put('src/a.c', 'src/a.h')
        os.utime('src/a.h', (PAST + 1, PAST + 1))
        store = Store(self.store)
        self.assertEqual(store.get('src/a.c'), 'found')
        store.write()
        with mock.patch.object(scan_cache, 'digest', side_effect=AssertionError('read again')):
            self.assertEqual(Store(self.store).get('src/a.c'), 'found')

    def test_a_new_file_in_the_tree_drops_every_finding(self):
        self.put('src/a.c', 'src/a.h')
        self.write('src/b.h', 'int b;\n')
        self.assertIsNone(Store(self.store).get('src/a.c'))

    def test_a_renamed_file_drops_every_finding(self):
        # one the finding didn't read: an include could now find it
        self.write('src/b.h', 'int b;\n')
        self.put('src/a.c', 'src/a.h')
        os.rename('src/b.h', 'src/c.h')
        self.assertIsNone(Store(self.store).get('src/a.c'))

    def test_a_file_written_again_in_place_of_itself_keeps_every_finding(self):
        # as git and editors do: a new file renamed over the old, which
        # changes the directory's time and not its names
        self.put('src/a.c', 'src/a.h')
        self.write('src/a.h.new', 'int a;\n')
        os.replace('src/a.h.new', 'src/a.h')
        self.assertEqual(Store(self.store).get('src/a.c'), 'found')

    def test_a_change_to_the_scanning_code_drops_every_finding(self):
        self.write('tools/scan.py', 'SCAN = 1\n')
        age('tools/scan.py')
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

    def test_malformed_cache_entries_are_misses(self):
        self.put('src/a.c', 'src/a.h')
        held = json.loads(self.store.read_bytes())
        for finding in ({'value': 'found'}, {'read': []}, {'value': 'found', 'read': 1},
                        {'value': 'found', 'read': [['src/a.h']]}, {'value': 'found', 'read': [['src/a.h', [0]]]},
                        {'value': 'found', 'read': [[1, None]]}, ['found'], 'found'):
            with self.subTest(finding=finding):
                held['findings'] = {'src/a.c': finding}
                self.write(self.store, json.dumps(held))
                self.assertIsNone(Store(self.store).get('src/a.c'))
        held['findings'] = [['src/a.c', 'found']]
        self.write(self.store, json.dumps(held))
        self.assertIsNone(Store(self.store).get('src/a.c'))

    def test_unreadable_tree_preserves_existing_cache(self):
        self.put('src/a.c', 'src/a.h')
        held = self.store.read_bytes()
        Path('tools').mkdir()
        # Emacs creates a dangling symlink while editing scan.py.
        os.symlink('nobody@nowhere.1', 'tools/.#scan.py')
        store = Store(self.store)
        self.assertIsNone(store.get('src/a.c'))
        store.put('src/a.c', 'found', ['src/a.c'])
        store.write()
        self.assertEqual(self.store.read_bytes(), held)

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
        rules = Path('build/body-inputs/sources.mk')
        body_inputs.write_rules(rules, [Path('src/grid.c')])
        first = rules.read_bytes()
        with mock.patch.object(body_inputs, 'source_inputs', side_effect=AssertionError('scanned again')):
            body_inputs.write_rules(rules, [Path('src/grid.c')])
        self.assertEqual(rules.read_bytes(), first)

    def test_next_run_matches_clean_scan_after_source_edit(self):
        Path('build').mkdir()
        self.image('1st_read', 'file 1ST_READ.BIN\nD 0x00001000 0x00001010\nsrc/grid.c D 0x00001000 0x00001010\n')
        self.write('src/grid.c', 'static int first[2] = {\n#include "grid/first.inc"\n};\n')
        age('src/grid.c', 'config/1st_read/splits.txt')
        rules = Path('build/body-inputs/sources.mk')
        scan = body_inputs.source_inputs

        def saved(source, **given):
            found = scan(source, **given)
            self.write('src/grid.c', 'static int first[2] = {\n#include "grid/second.inc"\n};\n')
            return found

        with mock.patch.object(body_inputs, 'source_inputs', side_effect=saved):
            body_inputs.write_rules(rules, [Path('src/grid.c')])
        body_inputs.write_rules(rules, [Path('src/grid.c')])
        kept = rules.read_bytes()
        rules.with_name(rules.name + '.scan').unlink()
        body_inputs.write_rules(rules, [Path('src/grid.c')])
        self.assertEqual(kept, rules.read_bytes())
        self.assertIn(b'grid/second.inc', kept)
