"""tools/sequence_flows.py packs afx_mlt's flows into the files the AICAflow layer reads beside each event MLT."""

import contextlib
import io
from pathlib import Path
import struct

import sequence_flows
from support import TreeTest

# A stand-in for afx_mlt: its first argument is the directory it writes to,
# its second the MLT it converts, and any later one an MLT whose banks it may
# play. Like afx_mlt, it names each flow STEM_BANK_NUMBER.afx, and it writes
# one of the shared MLT's beside an event's, which the event's file leaves out
AFX_MLT = '''#!/bin/sh
out=$1
name=$(basename "$2")
stem=${name%.*}
case $stem in
E_TEST) printf shared > "$out/E_TEST_0_1.afx" ;;
QUIET) ;;
BROKEN) echo 'no program bank' >&2; exit 1 ;;
*) printf event > "$out/${stem}_4_0.afx"; printf other > "$out/${stem}_4_2.afx"
   printf shared > "$out/E_TEST_0_1.afx" ;;
esac
'''


def records(data):
    """The records of the flow file data, (bank, number, offset, bytes) each, after checking its head."""
    magic, count = struct.unpack_from('<4sI', data)
    if magic != b'SQF1':
        raise AssertionError(f'{magic!r}: not a flow file')
    found = []
    for index in range(count):
        bank, number, zero, offset, size = struct.unpack_from('<BBHII', data, 8 + 12 * index)
        if zero:
            raise AssertionError(f'record {index}: {zero} where 0 goes')
        found.append((bank, number, offset, size))
    return found


class PackTests(TreeTest):
    def test_flows_go_by_bank_and_number_each_at_a_32_byte_offset(self):
        data = sequence_flows.pack([(4, 2, b'b' * 40), (0, 7, b'a' * 5), (4, 0, b'c')])
        self.assertEqual(records(data), [(0, 7, 64, 5), (4, 0, 96, 1), (4, 2, 128, 40)])
        self.assertEqual(data[:8], b'SQF1\x03\x00\x00\x00')
        self.assertEqual(data[44:64], bytes(20))
        self.assertEqual(data[64:96], b'a' * 5 + bytes(27))
        self.assertEqual(data[128:], b'b' * 40 + bytes(24))

    def test_a_file_of_no_flows_is_its_head(self):
        self.assertEqual(sequence_flows.pack([]), b'SQF1' + bytes(4) + bytes(24))

    def test_a_sequence_takes_one_flow(self):
        with self.assertRaisesRegex(ValueError, 'two flows of one sequence'):
            sequence_flows.pack([(4, 0, b'a'), (4, 0, b'b')])

    def test_a_flow_the_game_cannot_play_is_refused(self):
        for flow in ((128, 0, b'a'), (4, 128, b'a'), (-1, 0, b'a'), (4, 0, b'')):
            with self.subTest(flow=flow[:2]):
                with self.assertRaisesRegex(ValueError, 'not a flow the game can play'):
                    sequence_flows.pack([flow])


class ConvertTests(TreeTest):
    def setUp(self):
        super().setUp()
        self.write('afx_mlt', AFX_MLT)
        Path('afx_mlt').chmod(0o755)
        self.afx_mlt = Path('afx_mlt').resolve()

    def test_each_event_converts_beside_the_shared_mlt_and_keeps_its_own_flows(self):
        for name in ('E_TEST.MLT', 'E0105.MLT', 'QUIET.MLT', 'E0105.PRS'):
            self.write(Path('event') / name, b'mlt')
        written = sequence_flows.convert(self.afx_mlt, Path('event'), Path('out'), 'SONIC2/EVENT')
        self.assertEqual(written, ['SONIC2/EVENT/E0105.SQF', 'SONIC2/EVENT/E_TEST.SQF'])
        self.assertEqual(sorted(path.name for path in Path('out').iterdir()), ['E0105.SQF', 'E_TEST.SQF'])
        event = Path('out/E0105.SQF').read_bytes()
        self.assertEqual(records(event), [(4, 0, 32, 5), (4, 2, 64, 5)])
        self.assertEqual(event[32:37] + event[64:69], b'event' + b'other')
        shared = Path('out/E_TEST.SQF').read_bytes()
        self.assertEqual(records(shared), [(0, 1, 32, 6)])

    def test_a_lower_case_extraction_converts_under_the_disc_name(self):
        for name in ('e_test.mlt', 'e0105.mlt'):
            self.write(Path('event') / name, b'mlt')
        written = sequence_flows.convert(self.afx_mlt, Path('event'), Path('out'), 'SONIC2/EVENT')
        self.assertEqual(written, ['SONIC2/EVENT/E0105.SQF', 'SONIC2/EVENT/E_TEST.SQF'])

    def test_the_events_need_the_shared_mlt(self):
        self.write('event/E0105.MLT', b'mlt')
        with self.assertRaisesRegex(ValueError, 'holds no E_TEST.MLT'):
            sequence_flows.convert(self.afx_mlt, Path('event'), Path('out'), 'SONIC2/EVENT')

    def test_a_conversion_that_fails_names_its_mlt_and_says_why(self):
        for name in ('E_TEST.MLT', 'BROKEN.MLT'):
            self.write(Path('event') / name, b'mlt')
        with self.assertRaisesRegex(ValueError, r'BROKEN\.MLT: afx_mlt failed\nno program bank'):
            sequence_flows.convert(self.afx_mlt, Path('event'), Path('out'), 'SONIC2/EVENT')

    def test_the_tool_prints_each_flow_file_on_the_disc(self):
        for name in ('E_TEST.MLT', 'E0105.MLT'):
            self.write(Path('event') / name, b'mlt')
        printed = io.StringIO()
        with contextlib.redirect_stdout(printed):
            sequence_flows.main([str(self.afx_mlt), 'event', 'out', 'SONIC2/EVENT'])
        self.assertEqual(printed.getvalue(), 'SONIC2/EVENT/E0105.SQF\nSONIC2/EVENT/E_TEST.SQF\n')
        Path('empty').mkdir()
        self.assertIn('holds no E_TEST.MLT', self.fails(sequence_flows.main, [str(self.afx_mlt), 'empty', 'out', 'X']))
