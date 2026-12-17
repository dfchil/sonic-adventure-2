"""tools/sequence_flows.py packs afx_mlt's flows of the sequences the game plays into the files the AICAflow layer
reads beside each MLT."""

from pathlib import Path
import struct

import sequence_flows
from support import TreeTest

# A stand-in for afx_mlt: its first argument is the directory it writes to,
# its second the MLT it converts, and any later one an MLT whose banks it may
# play. Like afx_mlt, it names each flow STEM_BANK_NUMBER.afx, and a song, a
# sequence that loops forever, STEM_BANK_NUMBER.afm. A flow of a
# sequence the game plays holds the first four bytes of the MLT and the count
# of arguments, and one of the shared MLT's goes beside an event's, which the
# event's file leaves out
AFX_MLT = '''#!/bin/sh
out=$1
name=$(basename "$2")
stem=${name%.*}
seen="$(head -c 4 "$2")$#"
case $stem in
E_TEST|e_test) printf low > "$out/${stem}_0_1.afx"; printf "$seen" > "$out/${stem}_0_50.afx" ;;
CHAO_SOUND_STD) printf "$seen" > "$out/${stem}_4_14.afx"; printf low > "$out/${stem}_4_15.afx" ;;
SE_AC_PH|se_ac_ph) printf low > "$out/${stem}_4_0.afx"; printf low > "$out/${stem}_5_49.afx"
   printf "$seen" > "$out/${stem}_4_53.afm"; printf "$seen" > "$out/${stem}_6_1.afx"; printf bank > "$out/${stem}_smpb4.afb" ;;
QUIET|TEXTURES) ;;
BROKEN) echo 'no program bank' >&2; exit 1 ;;
*) printf "$seen" > "$out/${stem}_4_0.afx"; printf low > "$out/${stem}_4_2.afx"
   printf shared > "$out/E_TEST_0_50.afx" ;;
esac
'''

# A stand-in for prskit: its decompress drops the PRS's first byte, the flags
# of an MLT's magic, and fails for BAD.PRS
PRSKIT = '''#!/bin/sh
test "$1" = decompress || exit 2
case $(basename "$2") in
BAD.PRS) echo 'stream ends early' >&2; exit 1 ;;
esac
tail -c +2 "$2" > "$3"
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


def flows(path):
    """The flows of the flow file at path, (bank, number, AFX bytes) each."""
    data = Path(path).read_bytes()
    return [(bank, number, data[offset:offset + size]) for bank, number, offset, size in records(data)]


def written():
    """The flow files convert wrote to out, by their paths there."""
    return sorted(path.relative_to('out').as_posix() for path in Path('out').rglob('*.SQF'))


class PackTests(TreeTest):
    def test_flows_go_by_bank_and_number_each_at_a_32_byte_offset(self):
        data = sequence_flows.pack([(4, 2, b'b' * 40), (0, 7, b'a' * 5), (4, 0, b'c')])
        self.assertEqual(records(data), [(0, 7, 64, 5), (4, 0, 96, 1), (4, 2, 128, 40)])
        self.assertEqual(data[:8], b'SQF1\x03\x00\x00\x00')
        self.assertEqual(data[44:64], bytes(20))
        self.assertEqual(data[64:96], b'a' * 5 + bytes(27))
        self.assertEqual(data[128:], b'b' * 40 + bytes(24))

    def test_a_sequence_takes_one_flow(self):
        with self.assertRaisesRegex(ValueError, 'two flows of one sequence'):
            sequence_flows.pack([(4, 0, b'a'), (4, 0, b'b')])

    def test_a_flow_the_game_cannot_play_is_refused(self):
        for flow in ((128, 0, b'a'), (4, 128, b'a'), (4, 0, b'')):
            with self.subTest(flow=flow[:2]):
                with self.assertRaisesRegex(ValueError, 'not a flow the game can play'):
                    sequence_flows.pack([flow])


class PlaysTests(TreeTest):
    def test_a_sequence_plays_as_one_from_50_in_bank_6_or_where_flagged(self):
        flagged = frozenset({(4, 0)})
        for bank, number, plays in ((0, 50, True), (5, 127, True), (6, 0, True), (4, 0, True), (0, 49, False),
                                    (4, 1, False), (3, 0, False)):
            with self.subTest(bank=bank, number=number):
                self.assertEqual(sequence_flows.plays_as_sequence(bank, number, flagged), plays)


class ConvertTests(TreeTest):
    def setUp(self):
        super().setUp()
        for name, script in (('afx_mlt', AFX_MLT), ('prskit', PRSKIT)):
            self.write(name, script)
            Path(name).chmod(0o755)
        self.afx_mlt = Path('afx_mlt').resolve()
        self.prskit = Path('prskit').resolve()

    def convert(self, source='SONIC2'):
        return sequence_flows.convert(self.afx_mlt, self.prskit, Path(source), Path('out'))

    def test_each_event_converts_beside_the_shared_mlt_and_keeps_the_sequences_the_game_plays(self):
        for name in ('E_TEST.MLT', 'E0105.MLT', 'QUIET.MLT', 'E0105.PRS'):
            self.write(Path('SONIC2/EVENT') / name, b'SMLT')
        self.convert()
        self.assertEqual(written(), ['EVENT/E0105.SQF', 'EVENT/E_TEST.SQF', 'EVENT/QUIET.SQF'])
        self.assertEqual(flows('out/EVENT/QUIET.SQF'), [])
        self.assertEqual(flows('out/EVENT/E0105.SQF'), [(4, 0, b'SMLT3')])
        self.assertEqual(flows('out/EVENT/E_TEST.SQF'), [(0, 50, b'SMLT2')])

    def test_packed_size_and_count_fit_the_runtime(self):
        sequence_flows.pack([(0, 0, bytes(2097152 - 32))])
        with self.assertRaisesRegex(ValueError, 'work area'):
            sequence_flows.pack([(0, 0, bytes(2097152 - 31))])
        with self.assertRaisesRegex(ValueError, '128'):
            sequence_flows.pack([(i // 100, i % 100, b'x') for i in range(129)])

    def test_inventory_covers_deletion_truncation_and_replacement(self):
        self.write('SONIC2/EVENT/E_TEST.MLT', b'SMLT')
        package = Path('package')
        root = package / 'disc'
        for change in (None, b'', bytes(64)):
            sequence_flows.publish(self.afx_mlt, self.prskit, Path('SONIC2'), package)
            expected = (package / 'flows.txt').read_bytes()
            self.assertEqual(sequence_flows.inventory(root), expected)
            path = root / 'SONIC2/EVENT/E_TEST.SQF'
            if change is None:
                path.unlink()
            else:
                path.write_bytes(change)
            self.assertNotEqual(sequence_flows.inventory(root), expected)

    def test_a_packed_mlt_unpacks_and_converts_alone(self):
        self.write('SONIC2/EVENT/E_TEST.MLT', b'SMLT')
        self.write('SONIC2/SE_AC_PH.PRS', b'\x0fSMLT')
        self.write('SONIC2/CHAO_SOUND_STD.PRS', b'\xffSMLT')
        self.write('SONIC2/TEXTURES.PRS', b'\xffGJTL')
        self.write('SONIC2/COPIED.PRS', b'\x07SMLT')
        self.write('SONIC2/SHORT.PRS', b'\x0fSML')
        self.write('SONIC2/QUIET.PRS', b'\x0fSMLT')
        self.convert()
        self.assertEqual(written(), ['CHAO_SOUND_STD.SQF', 'EVENT/E_TEST.SQF', 'QUIET.SQF', 'SE_AC_PH.SQF'])
        # a song goes in as a flow does, and a bank afx_mlt writes stays out
        self.assertEqual(flows('out/SE_AC_PH.SQF'), [(4, 53, b'SMLT2'), (6, 1, b'SMLT2')])
        self.assertEqual(flows('out/CHAO_SOUND_STD.SQF'), [(4, 14, b'SMLT2')])

    def test_a_lower_case_extraction_converts_under_the_disc_names(self):
        for name in ('event/e_test.mlt', 'event/e0105.mlt', 'se_ac_ph.prs'):
            self.write(Path('sonic2') / name, b'\x0fSMLT' if name.endswith('.prs') else b'SMLT')
        self.convert('sonic2')
        self.assertEqual(written(), ['EVENT/E0105.SQF', 'EVENT/E_TEST.SQF', 'SE_AC_PH.SQF'])
        self.assertEqual(flows('out/EVENT/E_TEST.SQF'), [(0, 50, b'SMLT2')])

    def test_the_events_need_their_directory_and_the_shared_mlt(self):
        Path('SONIC2').mkdir()
        with self.assertRaisesRegex(ValueError, 'holds no EVENT directory'):
            self.convert()
        self.write('SONIC2/EVENT/E0105.MLT', b'SMLT')
        with self.assertRaisesRegex(ValueError, 'holds no E_TEST.MLT'):
            self.convert()

    def test_a_tool_that_fails_names_the_file_and_says_why(self):
        self.write('SONIC2/EVENT/E_TEST.MLT', b'SMLT')
        self.write('SONIC2/EVENT/BROKEN.MLT', b'SMLT')
        with self.assertRaisesRegex(ValueError, r'BROKEN\.MLT: afx_mlt failed\nno program bank'):
            self.convert()
        self.write('SONIC2/BAD.PRS', b'\x0fSMLT')
        with self.assertRaisesRegex(ValueError, r'BAD\.PRS: prskit failed\nstream ends early'):
            self.convert()
