"""Sector placement and readback of a rebuilt disc, using a small ISO9660 fixture."""

import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile
from unittest import mock

import disc
import regions
from support import CC, ROOT, TreeTest


def compile_disc_tool(name):
    Path('build').mkdir(exist_ok=True)
    source = ROOT / 'tools' / name
    subprocess.run([*CC, '-std=c11', source / 'main.c', source / (name + '.c'), '-o', Path('build') / name],
                   check=True)


def compile_gdi():
    compile_disc_tool('gdi')


def compile_prskit():
    compile_disc_tool('prskit')


def compress_prs(data):
    with tempfile.TemporaryDirectory() as directory:
        raw, packed = Path(directory) / 'file.bin', Path(directory) / 'file.prs'
        raw.write_bytes(data)
        subprocess.run(['build/prskit', 'compress', raw, packed], check=True)
        return packed.read_bytes()


def loads_table(test, name, form, room):
    """Write test's tree a config/loads.txt of one load, which reads the
    disc's file name as form into a room of room bytes, and the headers and
    source the table reads."""
    test.write('sdk/include/shinobi.h', '#define GDD_FS_SCTSIZE 2048\n')
    test.write('src/system/areas.h', '#define WORK_AREA ((Uint8 *)0x8c300000)\n'
                                     f'#define WORK_AREA_END ((Uint8 *)0x8c500000)\n#define FILE_BYTES {room}\n')
    test.write('src/load.c', 'FILE_BYTES\n')
    test.write('config/loads.txt', f'{name}  {form}  within  src/system/areas.h  FILE_BYTES  src/load.c  the file\n')


def as_us_release(test, program, bootstrap):
    """Use the fixture as the US disc and give the Japanese boot files distinct hashes."""
    ours = Path(disc.CATALOG).read_text()
    test.write(regions.catalog('us'), ours)
    test.write(disc.CATALOG, ours.replace(program, '0' * 64).replace(bootstrap, '1' * 64))
    test.write('SHA256SUMS', Path('SHA256SUMS').read_text().replace(program, '0' * 64)
               + f'{"2" * 64}  {regions.LINK}\n')
    test.write(regions.TABLE, f'jp  0  Japanese  HDR-0165  {"2" * 64}\nus  1  US  MK-51117  {"3" * 64}\n')


def fixture(directory):
    """One Katana data track with a boot program, an overlay and an adjoining sound file."""
    directory.mkdir()
    base, block = 45000, disc.SECTOR
    track = bytearray(32 * block)

    def put(sector, offset, data):
        start = sector * block + offset
        track[start:start + len(data)] = data

    def both(code, value):
        return struct.pack('<' + code, value) + struct.pack('>' + code, value)

    def entry(name, sector, size, flags=0):
        length = 33 + len(name) + (len(name) % 2 == 0)
        record = bytearray(length)
        record[0] = length
        record[2:10] = both('I', base + sector)
        record[10:18] = both('I', size)
        record[25] = flags
        record[28:32] = both('H', 1)
        record[32] = len(name)
        record[33:33 + len(name)] = name
        return record

    put(0, 0, b'SEGA SEGAKATANA ')
    put(0, 0x38, b'0000000 ')
    put(0, 0x60, b'1ST_READ.BIN    ')
    put(16, 0, b'\x01CD001\x01')
    put(17, 0, b'\xffCD001\x01')
    put(16, 80, both('I', 32))
    put(16, 128, both('H', block))
    put(16, 132, both('I', 10))
    for sector, order, at in ((18, '<', 140), (19, '>', 148)):
        put(16, at, struct.pack(order + 'I', base + sector))
        put(sector, 0, struct.pack(order + 'BBIHBB', 1, 0, base + 20, 1, 0, 0))
    root = entry(b'\0', 20, block, 2)
    put(16, 156, root)
    records = root + entry(b'\1', 20, block, 2)
    payloads = {'STAGE.PRS': compress_prs(b'stage'), 'MUSIC.ADX': b'keep', '1ST_READ.BIN': b'boot'}
    for (name, data), sector in zip(payloads.items(), (22, 23, 28)):
        records += entry(name.encode() + b';1', sector, len(data))
        put(sector, 0, data)
    put(20, 0, records)
    (directory / 'track1.bin').write_bytes(bytes(block))
    (directory / 'audio.raw').write_bytes(b'x' * 2352)
    (directory / 'track 3.bin').write_bytes(track)
    image = directory / 'test.gdi'
    image.write_text('3\n1 0 4 2048 track1.bin 0\n2 1 0 2352 audio.raw 0\n3 45000 4 2048 "track 3.bin" 0\n')
    return image, payloads


class DiscTests(TreeTest):
    def test_boot_keeps_its_end_and_cannot_take_an_occupied_sector(self):
        files = {'1ST_READ.BIN': disc.Extent(500000, 2, 3000, True)}
        self.assertEqual(disc.placements(files, [], {'1ST_READ.BIN': 1}), {'1ST_READ.BIN': 500001})
        self.assertEqual(disc.placements(files, [(499998, 500000)], {'1ST_READ.BIN': 4100}), {'1ST_READ.BIN': 499999})
        with self.assertRaisesRegex(ValueError, 'fixed end'):
            disc.placements(files, [], {'1ST_READ.BIN': 4100})

    def test_growing_files_try_their_own_starts_before_any_moves(self):
        files = {'1ST_READ.BIN': disc.Extent(100, 1, 1, True), 'A.PRS': disc.Extent(10, 1, 1, False),
                 'B.PRS': disc.Extent(20, 1, 1, False)}
        sizes = {'1ST_READ.BIN': 1, 'A.PRS': 2 * disc.SECTOR, 'B.PRS': 3 * disc.SECTOR}
        self.assertEqual(disc.placements(files, [(21, 23), (30, 32)], sizes), {'A.PRS': 30, 'B.PRS': 20})

    def test_an_output_cannot_take_a_name_another_output_reserves(self):
        for name in ('alpha.previous', '.alpha.work'):
            with self.assertRaisesRegex(ValueError, 'reserves this name'):
                with disc.staged_disc(Path('release') / name):
                    pass
        self.assertFalse(Path('release').exists())

    def test_the_original_cannot_lie_in_a_directory_a_build_deletes(self):
        out = Path('release/alpha')
        for directory in (out, disc.previous(out)):
            self.write(directory / 'track.bin', directory.name)
            self.write(directory / disc.RECEIPT, json.dumps({'format': disc.FORMAT, 'files': ['track.bin']}))
        self.write(disc.work(out) / 'game.gdi', 'original')
        for directory in (out, disc.previous(out), disc.work(out)):
            with self.assertRaisesRegex(ValueError, f'{directory}: a build of {out} can delete this directory, '
                                                    f'which holds its input {directory}/game.gdi'):
                disc.build(Path('manifest.txt'), directory / 'game.gdi', out)
        self.assertEqual(set(out.parent.iterdir()), {out, disc.previous(out), disc.work(out)})

    def test_a_build_reclaims_the_work_a_killed_build_left(self):
        out = Path('release/alpha')
        self.write('release/.alpha.work/disc/track.bin', b'abandoned')
        self.write(f'release/.alpha.work/{disc.MARK}', b'')
        self.write('release/.alpha-unrelated/track.bin', b'kept')
        with disc.staged_disc(out) as staged:
            self.write(staged / 'track.bin', b'new')
        self.assertEqual(set(out.parent.iterdir()),
                         {out, out.parent / '.alpha.lock', out.parent / '.alpha-unrelated'})
        self.assertEqual((out / 'track.bin').read_bytes(), b'new')
        # a build killed before it marked its work left it empty
        out = Path('release/beta')
        disc.work(out).mkdir()
        with disc.staged_disc(out) as staged:
            self.write(staged / 'track.bin', b'new')
        self.assertEqual((out / 'track.bin').read_bytes(), b'new')
        self.assertFalse(disc.work(out).exists())

    def test_a_build_keeps_a_work_directory_no_build_marked(self):
        out = Path('release/alpha')
        self.write('release/.alpha.work/retail/IP.BIN', b'kept')
        with self.assertRaisesRegex(ValueError, 'release/.alpha.work: holds no work of a build of release/alpha'):
            with disc.staged_disc(out):
                pass
        self.assertEqual(Path('release/.alpha.work/retail/IP.BIN').read_bytes(), b'kept')
        self.assertFalse(out.exists())

    def release(self):
        """Write a small Japanese disc, its catalog, and two programs that
        replace its own, with their manifest. Return the disc's descriptor,
        its files and the manifest."""
        compile_gdi()
        compile_prskit()
        image, originals = fixture(Path('original disc'))
        catalog = {name: hashlib.sha256(data).hexdigest() for name, data in originals.items()}
        system_area = (image.parent / 'track 3.bin').read_bytes()[:16 * disc.SECTOR]
        catalog[disc.BOOTSTRAP] = hashlib.sha256(system_area).hexdigest()
        self.write(disc.CATALOG, ''.join(f'{digest}  {name}\n' for name, digest in sorted(catalog.items())))
        programs = {'1ST_READ.BIN': b'new boot', 'STAGE.PRS': hashlib.shake_256(b'points').digest(2200)}
        self.write('SHA256SUMS', ''.join(f'{catalog[name]}  orig/{name}\n' for name in programs))
        manifest = Path('build/dc/manifest.txt')
        records = []
        for name, data in programs.items():
            ident = Path(name).stem.lower()
            self.image(ident, f'file {name}\nP 0x8c500000 0x8c500100\n')
            optical = compress_prs(data) if name.endswith('.PRS') else data
            self.write(manifest.parent / name, optical)
            elf = manifest.parent / 'images' / (ident + '.elf')
            self.write(elf, b'linked test program')
            digest = hashlib.sha256(data).hexdigest()
            records.append(f'{ident}  {disc.sha256(elf)}  {digest}  {hashlib.sha256(optical).hexdigest()}  {name}\n')
        self.write(manifest, ''.join(records))
        loads_table(self, 'MUSIC.ADX', 'file', 2048)
        return image, originals, manifest

    def test_rebuild_with_real_gdi_preserves_media_and_checks_programs(self):
        image, originals, manifest = self.release()
        source_track = disc.sha256(image.parent / 'track 3.bin')
        out = manifest.parent / 'disc'
        disc.build(manifest, image.parent, out)
        record = json.loads((out / disc.RECEIPT).read_text())
        self.assertEqual(record['manifest_sha256'], disc.sha256(manifest))
        self.assertEqual(record['region'], 'jp')
        self.assertEqual(record['source_identity']['files_sha256'],
                         {path.name: disc.sha256(path) for path in image.parent.iterdir()})
        self.assertEqual(disc.sector_count(record['programs']['STAGE.PRS']['bytes']), 2)
        self.assertEqual(record['programs']['STAGE.PRS']['lba'], 45021)
        self.assertEqual(record['programs']['1ST_READ.BIN']['lba'], 45028)
        self.assertEqual((out / 'audio.raw').read_bytes(), (image.parent / 'audio.raw').read_bytes())
        disc.check_payloads(out / image.name, {'MUSIC.ADX': hashlib.sha256(b'keep').hexdigest()}, out.parent)
        disc.build(manifest, image, out)
        track = disc.sha256(out / 'track 3.bin')
        run_gdi = disc.gdi

        def corrupt_readback(operation, source, *args):
            result = run_gdi(operation, source, *args)
            if operation == 'extract' and source != image:
                (Path(args[0]) / 'STAGE.PRS').write_bytes(b'corrupt')
            return result

        with mock.patch.object(disc, 'gdi', side_effect=corrupt_readback):
            with self.assertRaisesRegex(ValueError, 'STAGE.PRS SHA-256'):
                disc.build(manifest, image, out)
        self.assertEqual(disc.sha256(out / 'track 3.bin'), track)
        # a source whose program is another than SHA256SUMS and the catalog name
        stage = hashlib.sha256(originals['STAGE.PRS']).hexdigest()
        for path in ('SHA256SUMS', disc.CATALOG):
            self.write(path, Path(path).read_text().replace(stage, '0' * 64))
        with self.assertRaisesRegex(ValueError, 'STAGE.PRS SHA-256'):
            disc.build(manifest, image, out)
        self.assertEqual(disc.sha256(image.parent / 'track 3.bin'), source_track)

    def test_a_disc_of_another_release_builds_as_its_region_and_is_named_under_any_other(self):
        image, originals, manifest = self.release()
        out = manifest.parent / 'disc'
        system_area = (image.parent / 'track 3.bin').read_bytes()[:16 * disc.SECTOR]
        as_us_release(self, hashlib.sha256(originals['1ST_READ.BIN']).hexdigest(),
                      hashlib.sha256(system_area).hexdigest())
        with self.assertRaisesRegex(ValueError, r'/original disc/track 3\.bin: bootstrap differs from IP\.BIN in '
                                                r'config/jp-disc\.sha256: it is IP\.BIN of the US release, '
                                                r'MK-51117, and this build is of the Japanese release, HDR-0165: '
                                                r'give make REGION=us for that disc$'):
            disc.build(manifest, image, out)
        self.assertFalse(out.exists())
        disc.build(manifest, image, out, 'us')
        record = json.loads((out / disc.RECEIPT).read_text())
        self.assertEqual(record['region'], 'us')
        self.assertEqual((out / 'track 3.bin').read_bytes()[:len(system_area)], system_area)

    def test_a_disc_whose_other_bytes_differ_is_not_published(self):
        image, _, manifest = self.release()
        out = manifest.parent / 'disc'
        disc.build(manifest, image, out)
        published = disc.sha256(out / 'track 3.bin')
        track, audio = image.parent / 'track 3.bin', image.parent / 'audio.raw'
        source = track.read_bytes()
        # an asset changed where it lies, and the bootstrap past the boot
        # file's name, which gdi doesn't read
        for offset, error in ((23 * disc.SECTOR, 'MUSIC.ADX SHA-256 differs'),
                              (0x200, 'track 3.bin: bootstrap differs from IP.BIN')):
            with self.subTest(error=error):
                damaged = bytearray(source)
                damaged[offset] ^= 1
                track.write_bytes(damaged)
                with self.assertRaisesRegex(ValueError, error):
                    disc.build(manifest, image, out)
                self.assertEqual(disc.sha256(out / 'track 3.bin'), published)
        track.write_bytes(source)
        run_gdi = disc.gdi

        def rebuild_then(change):
            def then(operation, original, *args):
                result = run_gdi(operation, original, *args)
                if operation == 'rebuild':
                    change(Path(args[0]))
                return result
            return then

        # the audio the rebuild copied, or its source, other than the source
        # was as the build began
        for change, error in ((lambda staged: (staged / 'audio.raw').write_bytes(b'y' * 2352),
                               'audio.raw: differs from the file it copies'),
                              (lambda _: audio.write_bytes(b'y' * 2352), 'changed during the disc build')):
            with self.subTest(error=error), mock.patch.object(disc, 'gdi', side_effect=rebuild_then(change)):
                with self.assertRaisesRegex(ValueError, error):
                    disc.build(manifest, image, out)
                self.assertEqual(disc.sha256(out / 'track 3.bin'), published)
                audio.write_bytes(b'x' * 2352)
        disc.build(manifest, image, out)

    def test_a_disc_whose_file_outgrows_its_room_is_not_published(self):
        image, _, manifest = self.release()
        out = manifest.parent / 'disc'
        loads_table(self, 'MUSIC.ADX', 'file', 1024)
        with self.assertRaisesRegex(ValueError, 'MUSIC.ADX: its 4 bytes take 1 sectors, past its room at '
                                                'config/loads.txt:1, FILE_BYTES, 1024 bytes'):
            disc.build(manifest, image, out)
        self.assertFalse(out.exists())
        loads_table(self, 'MUSIC.ADX', 'file', 2048)
        disc.build(manifest, image, out)
