"""Read complete routes, a wrapped timer and pictures already in flight at the start of a recording."""
import struct
import tempfile
import unittest
from pathlib import Path

import pictures
from test_sh_elf import BSS, ET_EXEC, GLOBAL_OBJECT, elf


def dump(main=(), irq=(), peak=0):
    # Use the game's event numbers independently of the reader. Every event
    # updates its totals, including those that have since left either ring.
    data = bytearray(pictures.SIZE)
    marks = [0] * 11
    decisions = [0] * 12
    holds = [0] * 9
    selections = [0] * 3
    late = 0
    for events, base, size in ((main, 0, 32), (irq, 32, 64)):
        for i, event in enumerate(events):
            _, mark, _, detail = event
            kind = mark & 255
            marks[kind] += 1
            if kind == 4:
                decisions[detail & 255] += 1
                late += (detail >> 8) != 0
            elif kind == 9:
                selections[detail] += 1
            elif kind == 10:
                holds[detail & 255] += 1
            pictures.RECORD.pack_into(data, pictures.HEADER.size + (base + i % size) * 20, i + 1, *event)
    pictures.HEADER.pack_into(data, 0, 4, len(main), len(irq), pictures.MAGIC, marks[1], marks[2], marks[4],
                             decisions[1], late, marks[5], *selections, *holds, peak, *decisions, marks[3], *marks[6:9])
    return data


def blanks(*outcomes):
    return [event for tick, outcome in enumerate(outcomes)
            for event in ((tick, 5, 0, 8), (tick, *outcome))]


class Pictures(unittest.TestCase):
    def test_only_the_complete_picture_reaches_the_rate(self):
        # Picture 6 finishes just after the blank. Selection is at the following blank, after timer wrap.
        data = dump(main=[(0xfffffff0, 1, 9, 0x201), (0xfffffff8, 2, 6, 9)],
                    irq=[(0xfffffffa, 5, 5, 8), (0xfffffffb, 10, 5, 0), (0xfffffffc, 5, 5, 8), (0xfffffffd, 10, 5, 1),
                         (0xfffffffe, 5, 5, 12), (0, 10, 5, 0x105), (1, 8, 6, 1600), (10, 5, 5, 8),
                         (11, 9, 6, 0), (12, 5, 6, 8), (13, 9, 7, 1), (16, 5, 7, 8), (17, 9, 8, 2)], peak=1)
        lines = '\n'.join(pictures.report(data))
        self.assertIn('render end pending', lines)
        self.assertIn('render  also writing', lines)
        self.assertIn('picture 6  slot 0  complete  presentation step 9  age 19', lines)
        self.assertIn('6 blanks, 1 field skip, 1 countdown skip', lines)
        self.assertIn('1 selection from 4 display checks, 1 overflow, 1 recovery, 1 hold', lines)

    def test_route_difference_excludes_earlier_peak_and_events(self):
        main = [(i, 1, i, 0x201) for i in range(50)] + [(i, 2, i, i) for i in range(42)]
        main += [(i, 4, i, reason) for i, reason in enumerate((1, 2, 5))]
        prior = [(9, i, 0) for i in range(39)] + [(10, 38, 4)] * 3
        start = dump(main, blanks(*prior), peak=3)
        main += [(i, 1, i, 0x202) for i in range(50, 55)] + [(i, 2, i, i) for i in range(42, 45)]
        main += [(55, 4, 55, 1), (56, 4, 56, 4)]
        route = [(9, i, 0) for i in range(39, 43)] + [(10, 42, 8), (10, 42, 1)]
        end = dump(main, blanks(*prior, *route), peak=3)
        lines = '\n'.join(pictures.report(end, start))
        self.assertIn('5 steps, 2 frames, 1 split, 0 late frames, 3 requests', lines)
        self.assertIn('step count 1', lines)
        self.assertIn('4 selections from 5 display checks', lines)
        self.assertIn('writing 1', lines)
        self.assertNotIn('longest', lines)
        with self.assertRaisesRegex(SystemExit, 'backwards'):
            list(pictures.report(start, end))

    def test_an_overwritten_request_has_no_invented_age(self):
        main = [(i, 2, i, i) for i in range(1, 35)]
        data = dump(main=main, irq=[(34, 5, 1, 8), (35, 9, 2, 0)])
        self.assertNotIn(' age ', '\n'.join(pictures.report(data)))
        # The writer can invalidate only the slot it is about to overwrite.
        struct.pack_into('<I', data, pictures.HEADER.size + 2 * 20, 35)
        self.assertEqual(len(pictures.decode(data)[2]), 33)
        struct.pack_into('<I', data, pictures.HEADER.size + 3 * 20, 36)
        with self.assertRaisesRegex(SystemExit, 'expected sequence'):
            pictures.decode(data)

    def test_no_rate_from_a_torn_snapshot(self):
        data = dump(irq=[(4, 5, 1, 8)])
        self.assertIn('incomplete counters', '\n'.join(pictures.report(data)))
        with self.assertRaisesRegex(SystemExit, 'incomplete counters'):
            list(pictures.report(data, dump()))
        with self.assertRaisesRegex(SystemExit, 'expected .* bytes'):
            pictures.decode(data[:-1])
        with self.assertRaisesRegex(SystemExit, 'header'):
            pictures.decode(bytes(len(data)))

    def test_counters_advance_before_publication_in_both_rings(self):
        for word in (4, 35, 36, 37, 38):
            data = dump()
            struct.pack_into('<I', data, word * 4, 1)
            with self.assertRaisesRegex(SystemExit, 'incomplete counters'):
                list(pictures.report(data, dump()))

    def test_locate_uses_the_linked_address_and_size(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / '1st_read.elf'
            for size in (2076, 2080):
                path.write_bytes(elf([('_port_pictures', 0x8c020000, size, GLOBAL_OBJECT, BSS)], ET_EXEC))
                if size == 2076:
                    self.assertEqual(pictures.locate(path), 'dump binary memory pictures.bin 0x8c020000 0x8c02081c')
                else:
                    with self.assertRaisesRegex(SystemExit, 'expected 2076'):
                        pictures.locate(path)
