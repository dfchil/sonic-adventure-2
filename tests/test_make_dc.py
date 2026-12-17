"""make dc and make dc-check: their host checks, the compile of each source
by its route, the split of inline bodies, each image's census, the sums,
SH4ZAM's files and the toolchain's receipt. Each test runs make or make -n
in a scratch tree of its own, with a toolchain, build/shckit and
tools/census.py stood in, and needs no disc, no SHC and no GCC, but
Checkouts', which runs where SH_ELF names a toolchain."""

import hashlib
import os
import re
import shlex
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

import split
from support import MAKE, ROOT, SH_ELF as TOOLCHAIN
from test_make import (COMMANDS, COMPILERS, DEFINED, LINUX, MACS, MOVED, PORT_GOALS, RAN, RELEASES, append, checkout,
                       host, macos_sha256sum, make, placing, replace, settle, stand_in, touch)

# the toolchain's files make dc's stamps hash and its checks look for, by
# their paths in SH_ELF
LIBEXEC = 'libexec/gcc/sh-elf/16.2.0'
LIBGCC = 'lib/gcc/sh-elf/16.2.0/libgcc.a'
SH_ELF_FILES = ('bin/sh-elf-ld', f'{LIBEXEC}/cc1', *(f'{LIBEXEC}/{name}' for name in (
    'lto1', 'lto-wrapper', 'collect2', 'liblto_plugin.so')), 'lib/gcc/sh-elf/16.2.0/include/stddef.h')
# A GCC that writes the .d file -MF names, a rule of -MT's target and its
# inputs, and writes to -o's file each of its inputs, those an @ file lists
# among them, one after another: an object holds its C, and a census's link
# its objects. A flag's argument is no input
GCC = '''#!/bin/sh
out= d= t= in=
while [ $# -gt 0 ]; do
    case $1 in
        -MF) d=$2; shift;; -MT) t=$2; shift;; -o) out=$2; shift;;
        -isystem|-idirafter|-iquote) shift;;
        @*) in="$in $(cat "${1#@}")";;
        -*) ;;
        *) in="$in $1";;
    esac
    shift
done
[ -z "$d" ] || echo "$t: $in" > "$d"
cat $in > "$out"
'''
# GNU as and shckit's translate copy their input, and the archiver writes
# its members' names
AS = '#!/bin/sh\nwhile [ $# -gt 1 ]; do [ "$1" = -o ] && out=$2; shift; done\ncp "$1" "$out"\n'
SHCKIT = '#!/bin/sh\n[ "$1" = translate ] && [ "$2" = -o ] && cp "$4" "$3"\n'
AR = '#!/bin/sh\nshift\nout=$1\nshift\nprintf "%s\\n" "$@" > "$out"\n'
# objcopy copies its input to its output, the last two of its arguments,
# and treats a single-file in-place invocation (e.g. --localize-symbol) as a no-op
OBJCOPY = '#!/bin/sh\nwhile [ $# -gt 2 ]; do shift; done\ncase $1 in -*) exit 0;; esac\ncp "$1" "$2"\n'
# a census that writes the NAME of each line of the link that reads U NAME,
# the stood-in sources' way to leave NAME undefined
CENSUS = ('import sys\nfrom pathlib import Path\n'
          "lines = Path(sys.argv[1]).read_text().splitlines()\n"
          "Path(sys.argv[2]).write_text(''.join(line[2:] + '\\n' for line in lines if line.startswith('U ')))\n")
# SH4ZAM's library as its fetch leaves it: its guide for agents and its
# LICENSE, documents the build neither compiles nor archives, a header, and
# the SH-4 back end's C and assembly, which the build compiles, and the
# software back end's C, which it leaves out. tools/SHA256SUMS gives each
# file its line, and the fetch's record holds those lines
LIBRARY = {f'tools/sh4zam/{path}': f'{path}\n' for path in ('AGENTS.md', 'LICENSE', 'include/sh4zam/a.h',
                                                            'source/sh4/a.c', 'source/sh4/b.s', 'source/sw/c.c')}


def pinned(library):
    """tools/SHA256SUMS's line for each file of library, a pin of SH4ZAM's."""
    return ''.join(f'{hashlib.sha256(text.encode()).hexdigest()}  {path}\n' for path, text in library.items())


SUMS = pinned(LIBRARY)
# engine/dc/divide.s's stand-in, which a stood-in GNU as copies to its object, and GNU as assembles to an object of
# no symbol
DIVIDE = '! the wrappers\n'
# what make dc needs beyond a checkout(): the stood-in toolchain under
# sh-elf/, build/shckit, which settle() dates after its sources, the census,
# an empty config/imports.txt, which make dc-check reads, a
# config/addresses.txt of no rows, which make dc and dc-check read, SH4ZAM's
# files, the division's wrappers, a comment GNU as reads, which dc.mk
# assembles and archives for every link, and the repository's dc.mk and
# config/gcc.mk, which read the toolchain through SH_ELF
NEEDS = {
    **{f'sh-elf/{path}': '' for path in SH_ELF_FILES}, f'sh-elf/{LIBGCC}': 'libgcc\n',
    'sh-elf/bin/sh-elf-gcc': GCC, 'sh-elf/bin/sh-elf-as': AS, 'sh-elf/bin/sh-elf-ar': AR,
    'sh-elf/bin/sh-elf-objcopy': OBJCOPY,
    'build/shckit': SHCKIT, 'build/tools/vendored.ok': '', 'tools/census.py': CENSUS, 'config/imports.txt': '',
    'config/addresses.txt': '# file  start  end  count  disposition, then the reason\n',
    **LIBRARY, 'tools/SHA256SUMS': SUMS, 'tools/sh4zam/fetched.txt': SUMS, 'engine/dc/divide.s': DIVIDE,
    'dc.mk': (ROOT / 'dc.mk').read_text(), 'config/gcc.mk': (ROOT / 'config/gcc.mk').read_text(),
    'config/dc_links.mk': (ROOT / 'config/dc_links.mk').read_text(),
    'config/dreamcast.mk': 'DC_REPLACED :=\nDC_ADDED :=\n',
}
# make dc's settings in a test: the stood-in toolchain
SH_ELF = 'SH_ELF=sh-elf'
# a source of one inline body, on GCC's side, and one whose body a guard
# keeps for SHC
INLINE = '/* @asm open: a sum */\n#pragma inline_asm(twice)\nint twice(int x)\n{\n        RTS\n        ADD R4,R4\n}\n'
# the three sources, each of which a stood-in GCC or GNU as copies to its
# object
SOURCES = {'src/main.c': 'main\n', 'modules/shared/a.c': 'a\n', 'modules/stg13/b.src': 'b\n'}
SHCS = ('#ifdef NONMATCHING\nint twice(int x) { return x + x; }\n#else\n'
        '/* @asm open: a sum */\n#pragma inline_asm(twice)\nint twice(int x)\n{\n        RTS\n        ADD R4,R4\n}\n'
        '#endif\n')


def retaining(root, wanted):
    """Has the Makefile in root read the file at wanted back with its final
    newline, as make 4.3 can a long file (Savannah #58497), whatever make
    runs it: under --eval=MAKE_VERSION := 4.3, keep then takes the file's
    text for changed, and batches it."""
    source = root / 'Makefile'
    before, line = source.read_text().split('keep = ', 1)
    rule, after = line.split('\n', 1)
    retained = '$(if $(filter ' + wanted + ',$1),$(retained_newline))'
    source.write_text(before + 'define retained_newline\n\n\nendef\nkeep = '
                      + rule.replace('$(file <$1)', '$(file <$1)' + retained) + '\n' + after)


def stood_in(files=None):
    """A checkout() with NEEDS and files, its scripts executable."""
    every = {**NEEDS, **(files or {})}
    tree = checkout(every)

    class Tree:
        def __enter__(self):
            root = tree.__enter__()
            for path, text in every.items():
                if isinstance(text, str) and text.startswith('#!'):
                    (root / path).chmod(0o755)
            settle(root)
            return root

        def __exit__(self, *raised):
            return tree.__exit__(*raised)
    return Tree()


def sums(root):
    """The hash of each named product in the disc-free receipt."""
    result = {}
    for line in (root / 'build/dc/check.txt').read_text().splitlines():
        digest, path = line.split('  ')
        result[path] = digest
    return result


def fetches(output):
    """The file of SH4ZAM's that each fetch make -n prints would write."""
    return re.findall(r"'fetch' '(tools/sh4zam/[^']*)'", output)


def commands(output):
    """Each GCC or GNU as command make -n prints, as its shell's words, by
    the file its -o writes."""
    found = {}
    for line in output.splitlines():
        for command in line.split(' && '):
            words = shlex.split(command.split(' > ')[0]) if 'sh-elf/bin/sh-elf-' in command else []
            if '-o' in words:
                found[words[words.index('-o') + 1]] = words
    return found


class Host(unittest.TestCase):
    def test_final_link_requires_the_resident_layout_only_when_requested(self):
        final_rules = {'config/images.mk': (ROOT / 'config/images.mk').read_text()}
        with stood_in({**SOURCES, **final_rules}) as root:
            status, output = make(root, SH_ELF, 'dc-images')
            self.assertNotEqual(status, 0, output)
            self.assertIn('dc-images needs the resident startup objects and layout', output)
            status, output = make(root, SH_ELF, 'dc-check')
            self.assertEqual(status, 0, output)
            self.assertFalse((root / 'build/dc/images').exists())

    def test_links_the_resident_only_beside_an_empty_census(self):
        # a census rule of no recipe stands in for one that wrote nothing:
        # make takes it as made, so the guard alone must refuse the missing
        # census, as it does one that names a symbol
        driver = ('MAIN_LAYOUT := layout.o\nMAIN_CENSUS := census\nDC_MAIN := 1st_read\nDC_IMAGES := 1st_read\n'
                  'dc_terminal = $1.o\ninclude config/images.mk\ncensus.txt:\n')
        ld = '#!/bin/sh\nwhile [ "$1" != -o ]; do shift; done\n: > "$2"\n'
        files = {'driver.mk': driver, 'config/images.mk': (ROOT / 'config/images.mk').read_text(),
                 'config/1st_read/image.ld': '', '1st_read.o': '', 'sh-elf/bin/sh-elf-ld': ld}
        resident = 'build/dc/images/1st_read.elf'
        with checkout(files) as root:
            (root / 'sh-elf/bin/sh-elf-ld').chmod(0o755)
            for census, linked in (('', True), ('stray\n', False), (None, False)):
                with self.subTest(census=census):
                    (root / resident).unlink(missing_ok=True)
                    if census is None:
                        (root / 'census.txt').unlink()
                    else:
                        (root / 'census.txt').write_text(census)
                    status, output = make(root, '-f', 'driver.mk', SH_ELF, resident)
                    self.assertEqual((status == 0, (root / resident).exists()), (linked, linked), output)
                    if census:
                        self.assertIn('stray', output)

    def test_packs_an_image_once_each_state_that_holds_it_keeps_the_memory_contract(self):
        # the first two overrides stand in for the resident's census, which no
        # stood-in link writes. The third empties the memory contract's
        # sources, which the tree lacks. With or without them, make -n prints
        # the same commands
        files = {**SOURCES, 'config/images.mk': (ROOT / 'config/images.mk').read_text(),
                 **{path: '' for path in ('config/1st_read/image.ld', 'config/overlay.ld', 'build/prskit')}}
        settings = (SH_ELF, '--eval=override MAIN_LAYOUT := main.ld',
                    '--eval=override MAIN_CENSUS := build/dc/census/1st_read',
                    '--eval=override DC_MEMORY_SOURCES :=', '-n')

        def run(image):
            return f'python3 tools/dc_memory.py {image} build/dc'

        with stood_in(files) as root:
            for goal, image, states in (('build/dc/SONIC2/STG13.PRS', 'stg13', ['stg13']),
                                        ('build/dc/1ST_READ.BIN', '1st_read', ['1st_read', 'stg13'])):
                with self.subTest(goal=goal):
                    status, output = make(root, *settings, goal)
                    self.assertEqual(status, 0, output)
                    lines = output.splitlines()
                    pack = lines.index(f'python3 tools/dc_publish.py {image} build/dc')
                    self.assertEqual([line for line in lines[:pack] if 'dc_memory.py' in line],
                                     [run(state) for state in states])
            status, output = make(root, *settings, 'dc-images')
            self.assertEqual(status, 0, output)
            self.assertIn(run('1st_read'), output.splitlines())
            self.assertIn(run('stg13'), output.splitlines())

    def test_holds_the_final_steps_to_config_images_mks_text_but_its_comments(self):
        # build/dc/rules/config/images.mk.txt takes the makefile's place among each final step's prerequisites, as
        # an ordinary one: make -p prints an order-only one after a |, and its date rebuilds nothing. make leaves it,
        # date and all, for a comment, and rewrites it for a changed command
        record = 'build/dc/rules/config/images.mk.txt'
        targets = ('build/dc/images/1st_read.elf', 'build/dc/images/stg13.elf', 'build/dc/memory/stg13.txt',
                   'build/dc/receipts/stg13.txt', 'build/dc/manifest.txt')
        manifest = replace('config/images.mk', 'tools/dc_manifest.py $@', 'tools/dc_manifest.py -- $@')
        with stood_in(IMAGES) as root:
            status, rules = make(root, '-n', '-p', 'dc-images', SH_ELF)
            self.assertEqual(status, 0, rules)
            for target in targets:
                lines = re.findall(rf'^{re.escape(target)}: (.*)$', rules, re.M)
                self.assertTrue(lines, target)
                needs = ' '.join(line.split('|')[0] for line in lines).split()
                self.assertEqual((record in needs, 'config/images.mk' in needs), (True, False), target)
            text = (root / record).read_text()
            self.assertIn('$(DC_RESIDENT):', text)
            self.assertNotIn('Final SH-4 programs', text)
            for name, edit, kept in (('a comment', append('config/images.mk', '# a comment\n'), True),
                                     ("the manifest's command", manifest, False)):
                with self.subTest(name):
                    before = ((root / record).stat().st_mtime_ns, (root / record).read_text())
                    edit(root)
                    status, output = make(root, '-n', 'dc-images', SH_ELF)
                    self.assertEqual(status, 0, output)
                    after = ((root / record).stat().st_mtime_ns, (root / record).read_text())
                    self.assertEqual(after == before, kept, (before, after))

    def test_disc_asset_reaches_the_terrain_link_only_in_the_playable_build(self):
        files = {**SOURCES, 'config/stg13/symbols.txt': '0x8c500200 menu_cells\n',
                 'config/stg13/data.txt': '# layout comment\n0x8c500200 layout menu#cells\n',
                 'layouts/menu.txt': 'menu_cells texanims 1\n',
                 'config/terrain.ld': (ROOT / 'config/terrain.ld').read_text(),
                 'config/dreamcast.mk': NEEDS['config/dreamcast.mk'] + 'DC_TERRAIN_LAYOUT := config/terrain.ld\n'}
        with stood_in(files) as root:
            append('config/stg13/splits.txt', 'D 0x8c500200 0x8c500214\ndisc D 0x8c500200 0x8c500214\n')(root)
            status, output = make(root, SH_ELF, '-n', 'dc-check')
            self.assertEqual(status, 0, output)
            self.assertIn('--content stg13', output)
            # the report waits on the content's inventory, as the content does, so an input that leaves reaches it
            status, rules = make(root, SH_ELF, '-n', '-p', 'dc-check')
            self.assertEqual(status, 0, rules)
            needs = ' '.join(re.findall(r'^build/dc/check/census/stg13\.txt: (.*)$', rules, re.M)).split()
            self.assertIn('build/dc/content/stg13.in', needs)
            receipt = (root / 'build/dc/check/objects.txt').read_text().split()
            self.assertIn('build/dc/check/census/stg13-terrain.o', receipt)
            self.assertNotIn('build/dc/census/stg13-terrain.o', receipt)
            self.assertNotIn('build/dc/check/census/stg13.o', receipt)
            self.assertNotIn('tools/content.py stg13 build/orig/', output)
            asset = 'build/dc/content/stg13.o'
            self.assertNotIn(asset, (root / 'build/dc/check/census/stg13.in').read_text().split())
            self.assertIn(asset, (root / 'build/dc/census/stg13.in').read_text().split())
            # Supply the source prerequisite for make -n, which prints the
            # authenticated decode and actual link without reading this file.
            (root / 'orig/SONIC2').mkdir(parents=True, exist_ok=True)
            (root / 'orig/SONIC2/STG13.PRS').touch()
            status, output = make(root, SH_ELF, '-n', 'build/dc/census/stg13-terrain.o')
            self.assertEqual(status, 0, output)
            self.assertIn('tools/content.py stg13 build/orig/SONIC2/STG13.BIN', output)
            self.assertIn('-T config/terrain.ld -o build/dc/census/stg13-terrain.o build/dc/census/stg13.o', output)
            (root / 'layouts/menu.txt').unlink()
            status, output = make(root, SH_ELF, '-n', 'build/dc/content/stg13.s')
            self.assertNotEqual(status, 0)
            self.assertIn('layouts/menu.txt', output)

    def test_an_edit_to_the_link_rules_links_the_terrain_and_takes_the_census_again(self):
        # config/dc_links.mk holds both recipes, and each depends on the file's text but its comment lines: a
        # change to either command reaches both, and a comment neither
        terrain, report = 'build/dc/census/stg13-terrain.o', 'build/dc/census/stg13.txt'
        files = {**SOURCES, 'config/terrain.ld': '', 'sh-elf/bin/sh-elf-ld': AS,
                 'config/dreamcast.mk': NEEDS['config/dreamcast.mk'] + 'DC_TERRAIN_LAYOUT := config/terrain.ld\n'}
        linked = replace('config/dc_links.mk', '-EL -r -T $(DC_TERRAIN_LAYOUT)', '-EL -r -s -T $(DC_TERRAIN_LAYOUT)')
        counted = replace('config/dc_links.mk', '$$(python_cmd) tools/census.py',
                          '$$(python_cmd) -B tools/census.py')
        edits = [('a comment', append('config/dc_links.mk', '# a comment\n'), False),
                 ("the terrain's link", linked, True), ("the census's command", counted, True)]
        for name, edit, runs in edits:
            with self.subTest(name), stood_in(files) as root:
                status, output = make(root, terrain, report, SH_ELF)
                self.assertEqual(status, 0, output)
                settle(root)
                edit(root)
                status, output = make(root, '-n', terrain, report, SH_ELF)
                self.assertEqual(status, 0, output)
                self.assertEqual(f'-o {terrain} build/dc/census/stg13.o' in output, runs, output)
                self.assertEqual(f'tools/census.py {terrain} {report}' in output, runs, output)

    def test_check_checks_each_data_table_without_the_disc(self):
        files = {**SOURCES, 'config/stg13/symbols.txt': '0x8c500200 menu_cells\n',
                 'config/stg13/data.txt': '0x8c500200 menu_cells texanims 1\n'}
        with stood_in(files) as root:
            append('config/stg13/splits.txt', 'D 0x8c500200 0x8c500214\ndisc D 0x8c500200 0x8c500214\n')(root)
            status, output = make(root, SH_ELF, 'dc-check')
            self.assertEqual(status, 0, output)
            replace('config/stg13/data.txt', 'texanims 1', 'texanims 2')(root)
            status, output = make(root, SH_ELF, 'dc-check')
            self.assertNotEqual(status, 0, output)
            self.assertIn('config/stg13/data.txt:1: menu_cells must fit within one disc C, D or DATA range', output)

    def test_imported_optical_object_depends_on_its_provider_layout(self):
        files = {**SOURCES, 'config/stg13/symbols.txt': '0x8c500200 model\n',
                 'config/stg13/data.txt': 'import 1st_read model#prize\n',
                 'config/1st_read/data.txt': '0x8c500200 layout prize\n',
                 'config/1st_read/symbols.txt': '0x8c500200 model\n'}
        with stood_in(files) as root:
            (root / 'orig/SONIC2').mkdir(parents=True, exist_ok=True)
            (root / 'orig/SONIC2/STG13.PRS').touch()
            status, output = make(root, SH_ELF, '-n', 'build/dc/content/stg13.s')
            self.assertNotEqual(status, 0)
            self.assertIn('layouts/prize.txt', output)

    def test_names_each_command_dc_lacks_before_any_step(self):
        # with neither SH4ZAM's files nor the toolchain in place, make dc downloads both, and builds the toolchain
        lacking = ('sha256sum', 'curl', 'tar', 'gzip', 'xz', 'c++')
        with checkout({'dc.mk': NEEDS['dc.mk'], 'config/gcc.mk': '', 'config/dreamcast.mk': '',
                       'tools/SHA256SUMS': SUMS}) as root, host(*lacking) as path:
            for goal in ('dc', 'dc-check'):
                with self.subTest(goal=goal):
                    status, output = make(root, goal, 'CC=no-such-cc', path=path)
                    self.assertNotEqual(status, 0, output)
                    self.assertIn('*** no-such-cc sha256sum curl tar gzip xz c++: not found; see README.md#build',
                                  output)
                    self.assertFalse((root / 'build/dc').exists())

    def test_needs_no_download_command_once_its_tools_are_in_place(self):
        with stood_in() as root, host(*COMMANDS[2:], 'xz', 'c++') as path:
            status, output = make(root, '-n', 'dc', SH_ELF, path=path)
        self.assertEqual(status, 0, output)

    def test_takes_sh4zams_files_from_a_whole_copy_without_curl_and_names_curl_where_the_copy_fails(self):
        copy = {f'copy/{path[len("tools/sh4zam/"):]}': text for path, text in LIBRARY.items()}
        for name, altered, fails in (('all match', {}, False), ('one differs', {'copy/LICENSE': 'other\n'}, True)):
            with self.subTest(name), stood_in({**copy, **altered, 'tools/sh4zam/fetched.txt': ''}) as root, \
                    host('curl') as path:
                for library in LIBRARY:
                    (root / library).unlink()
                status, output = make(root, 'dc', SH_ELF, 'SH4ZAM=copy', path=path)
                self.assertEqual(status != 0, fails, output)
                self.assertNotIn('curl: not found', output)
                self.assertEqual('tools/sh4zam/LICENSE: SH4ZAM holds no copy that matches its line of '
                                 'tools/SHA256SUMS, and its fetch needs curl' in output, fails, output)


class Compile(unittest.TestCase):
    def test_compiles_each_source_by_its_route_and_assembles_each_src_file(self):
        with stood_in({'config/compilers.mk': COMPILERS + MOVED}) as root:
            status, output = make(root, '-n', 'dc', SH_ELF)
        self.assertEqual(status, 0, output)
        built = commands(output)
        main, shared = built['build/dc/src/main.o'], built['build/dc/modules/shared/a.o']
        # each searches its route's directories, as SHC does, then the root, and carries GCC's intermediate code
        for words, source in ((main, 'src/main.c'), (shared, 'modules/shared/a.c')):
            self.assertEqual([word for word in words if word.startswith('-I')],
                             ['-Isdk/include', '-Isrc', '-Imodules', '-I.'])
            self.assertIn(f'-frandom-seed={source}', words)
            self.assertIn('-flto', words)
            self.assertEqual(words[-1], source)
        # SHC's -optimize=0 does not force GCC to -O0 unless GCC_NOOPT names the source
        self.assertEqual([word for word in main if word.startswith('-O')], ['-Os'])
        self.assertEqual([word for word in shared if word.startswith('-O')], ['-Os'])
        self.assertIn('build/shckit translate -o build/dc/modules/stg13/b.s modules/stg13/b.src', output)
        self.assertEqual(built['build/dc/modules/stg13/b.o'][1:],
                         ['--isa=sh4', '--fatal-warnings', '--little', '--no-pad-sections', '-o',
                          'build/dc/modules/stg13/b.o', 'build/dc/modules/stg13/b.s'])

    def test_defines_for_gcc_what_a_source_s_route_defines_for_shc_but_dreamcast(self):
        eu_link = bytes([2]) * 64
        eu_program = bytes([2]) * 64
        files = {**RELEASES, 'config/compilers.mk': COMPILERS + DEFINED,
                 'config/regions.txt': (RELEASES['config/regions.txt']
                                        + f'eu  2  EU  MK-51117-50  {hashlib.sha256(eu_link).hexdigest()}\n'),
                 'config/eu-disc.sha256': f'{hashlib.sha256(eu_program).hexdigest()}  1ST_READ.BIN\n',
                 'SHA256SUMS': f'{"0" * 64}  build/link/1st_read/src/main.bin\n{"0" * 64}  orig/1ST_READ.BIN\n'}
        with stood_in(files) as root:
            for given, defined in (((), []), (('REGION=jp',), []), (('REGION=us',), ['-DREGION=1']),
                                   (('REGION=eu',), ['-DREGION=2'])):
                with self.subTest(given=given):
                    status, output = make(root, '-n', '-B', 'dc', SH_ELF, *given)
                    self.assertEqual(status, 0, output)
                    built = commands(output)
                    regions = {path: [word for word in words if word.startswith('-DREGION')]
                               for path, words in built.items() if path.endswith('.o')}
                    self.assertEqual(regions.pop('build/dc/src/main.o'), defined)
                    self.assertEqual({path for path, words in regions.items() if words}, set())
                    self.assertEqual(built['build/dc/src/main.o'].count('-DDREAMCAST'), 1)

    def test_compiles_a_noopt_source_at_o0(self):
        # GCC_NOOPT pins sources that must remain unoptimized (such as rfiber.c's
        # non-volatile setjmp locals) to -O0 while other -optimize=0 routes stay at -Os
        files = {'config/compilers.mk': COMPILERS + MOVED,
                 'config/gcc.mk': NEEDS['config/gcc.mk'] + 'GCC_NOOPT := src/main.c\n'}
        with stood_in(files) as root:
            status, output = make(root, '-n', 'dc', SH_ELF)
        self.assertEqual(status, 0, output)
        self.assertEqual([word for word in commands(output)['build/dc/src/main.o'] if word.startswith('-O')],
                         ['-O0'])
        # the tree's own list names sources the tree holds
        noopt = re.search(r'^GCC_NOOPT := (.*)$', (ROOT / 'config/gcc.mk').read_text(), re.M).group(1).split()
        self.assertEqual([name for name in noopt if not (ROOT / name).is_file()], [])

    def test_compiles_each_hot_source_at_o2(self):
        hot = {'config/1st_read/splits.txt': ('file 1ST_READ.BIN\nP 0x8c010000 0x8c010200\n'
                                              'src/main.c P 0x8c010000 0x8c010040\n'
                                              'src/system/util.c P 0x8c010040 0x8c010080\n'),
               'src/system/util.c': ''}
        with stood_in(hot) as root:
            status, output = make(root, '-n', 'dc', SH_ELF)
        self.assertEqual(status, 0, output)
        self.assertEqual([word for word in commands(output)['build/dc/src/system/util.o'] if word.startswith('-O')],
                         ['-O2'])

    def test_splits_a_source_of_inline_bodies_and_compiles_its_c_with_the_intermediate_code(self):
        with stood_in({'src/main.c': INLINE}) as root:
            status, output = make(root, 'dc', SH_ELF)
            self.assertEqual(status, 0, output)
            self.assertIn('  gcc    src/main.c (split)\n', output)
            c = (root / 'build/dc/src/main.c').read_text()
            self.assertIn('.include \\"build/dc/src/main_inline.s\\"', c)
            self.assertIn('_twice:', (root / 'build/dc/src/main_inline.s').read_text())
            # the object is the split C, and its compile finds the source's quoted includes in src/
            self.assertEqual((root / 'build/dc/src/main.o').read_text(), c)
            status, output = make(root, '-n', '-W', 'src/main.c', 'dc', SH_ELF)
        words = commands(output)['build/dc/src/main.o']
        self.assertEqual(words[words.index('-iquote') + 1], 'src')
        self.assertIn('-frandom-seed=src/main.c', words)

    def test_records_the_assembly_and_the_split_in_each_objects_command(self):
        with stood_in({**SOURCES, 'src/main.c': INLINE}) as root:
            status, output = make(root, '-n', 'dc', SH_ELF)
            self.assertEqual(status, 0, output)
            assembled = (root / 'build/dc/modules/stg13/b.cmd').read_text()
            split_c = (root / 'build/dc/src/main.cmd').read_text()
        for text in (assembled, split_c):
            self.assertIn('$(python_cmd) tools/tags.py --abi', text)
        self.assertIn('build/shckit translate -o build/dc/$*.s $<', assembled)
        self.assertIn('$(python_cmd) tools/split.py', split_c)

    def test_translates_no_text_where_every_body_is_shcs(self):
        with stood_in({'src/main.c': SHCS}) as root:
            status, output = make(root, 'dc', SH_ELF)
            self.assertEqual(status, 0, output)
            self.assertEqual((root / 'build/dc/src/main_inline.src').read_text(), '')
            self.assertFalse((root / 'build/dc/src/main_inline.s').exists())
            self.assertNotIn('.include', (root / 'build/dc/src/main.c').read_text())

    def test_checks_each_piece_of_assembly_gcc_may_call_before_it_splits_or_assembles_it(self):
        # twice changes R8, which GCC's callers keep, and b.src's function is tagged abi
        unsafe = INLINE.replace('ADD R4,R4', 'MOV R4,R8')
        tagged = ('        .EXPORT     _b\n        .SECTION    P,CODE,ALIGN=4\n; void b(void)\n'
                  '; @asm abi: stack-written, at 0x8c500000\n_b:\n        RTS\n        NOP\n')
        with stood_in({'src/main.c': unsafe, 'modules/stg13/b.src': tagged}) as root:
            status, output = make(root, '-k', 'dc', SH_ELF)
            self.assertNotEqual(status, 0, output)
            self.assertIn('tags: src/main.c:2: twice: it returns at line 6 with R8 changed, which its GCC callers '
                          'keep, and no --contract names twice:R8', output)
            self.assertIn('tags: modules/stg13/b.src:5: b: its @asm tag is abi, and no --contract names b:abi', output)
            self.assertFalse((root / 'build/dc/src/main.o').exists())
            self.assertFalse((root / 'build/dc/modules/stg13/b.o').exists())
            # a row of CONTRACTS answers each, and each object's command holds its source's
            append('config/gcc.mk', 'CONTRACTS += src/main.c:twice:R8 modules/stg13/b.src:b:abi\n')(root)
            status, output = make(root, 'dc', SH_ELF)
            self.assertEqual(status, 0, output)
            status, output = make(root, '-n', '-W', 'src/main.c', '-W', 'modules/stg13/b.src', 'dc', SH_ELF)
        self.assertIn('python3 tools/tags.py --abi --contract twice:R8 src/main.c', output)
        self.assertIn('python3 tools/tags.py --abi --contract b:abi modules/stg13/b.src', output)

    def test_compiles_a_source_its_images_data_list_gains_in_its_order_and_relinks_that_image_alone(self):
        # a.c joins stg13's own list after a build: its object compiles again under GCC_DATA_FLAGS, which keep
        # each datum of it, in its order, and stg13's census links again. main.c, on no list, builds nothing
        with stood_in() as root:
            status, output = make(root, 'dc', SH_ELF)
            self.assertEqual(status, 0, output)
            settle(root)
            (root / 'config/stg13/data_sources.txt').write_text('modules/shared/a.c\n')
            status, output = make(root, '-n', 'dc', SH_ELF)
        self.assertEqual(status, 0, output)
        built = commands(output)
        self.assertEqual({path[len('build/dc/'):] for path in built}, {'modules/shared/a.o', 'census/stg13.o'}, output)
        self.assertIn('-fno-toplevel-reorder', built['build/dc/modules/shared/a.o'])

    def test_fails_each_compile_and_each_census_link_on_a_warning(self):
        with stood_in() as root:
            status, output = make(root, '-n', 'dc', SH_ELF)
        self.assertEqual(status, 0, output)
        built = commands(output)
        for target in ('build/dc/src/main.o', 'build/dc/sh4zam/sh4/a.o', 'build/dc/census/stg13.o'):
            self.assertIn('-Werror', built[target], target)

    def test_builds_nothing_again_once_built(self):
        with stood_in() as root:
            status, output = make(root, 'dc', SH_ELF)
            self.assertEqual(status, 0, output)
            status, output = make(root, 'dc', SH_ELF)
        self.assertEqual((status, output), (0, f"{Path(MAKE).name}: Nothing to be done for 'dc'.\n"))

    def test_builds_again_what_an_edit_reaches_and_nothing_else(self):
        # a route's flags reach its sources' objects, a .src file's its object, the warnings every C object, and
        # each reaches the censuses of the images that place what it rebuilds
        edits = [
            ("a route's flags", replace('config/compilers.mk', '-cpu=sh4 -speed', '-cpu=sh4 -define=EXTRA'), (),
             {'src/main.o', 'modules/shared/a.o', 'census/1st_read.o', 'census/stg13.o'}),
            ('a .src file', append('modules/stg13/b.src', '; more\n'), (), {'modules/stg13/b.o', 'census/stg13.o'}),
            ('the warnings', replace('config/gcc.mk', '-Wno-switch ', ''), (),
             {'src/main.o', 'modules/shared/a.o', 'sh4zam/sh4/a.o', 'census/1st_read.o', 'census/stg13.o'}),
            ('a comment in config/gcc.mk', append('config/gcc.mk', '# a comment\n'), (), set()),
            ('a comment in the Makefile', append('Makefile', '# a comment\n'), (), set()),
            ('a comment in dc.mk', append('dc.mk', '# a comment\n'), (), set()),
        ]
        for name, edit, given, rebuilt in edits:
            with self.subTest(name), stood_in() as root:
                status, output = make(root, 'dc', SH_ELF)
                self.assertEqual(status, 0, output)
                settle(root)
                edit(root)
                status, output = make(root, '-n', 'dc', SH_ELF, *given)
                self.assertEqual(status, 0, output)
                self.assertEqual({path[len('build/dc/'):] for path in commands(output)}, rebuilt, output)


# GCC's flags that set how it takes floats
FLOAT_FLAG = re.compile(r'-f(no-)?(fast-math|finite-math-only|fp-contract=.*|math-errno|trapping-math|rounding-math|'
                        r'unsafe-math-optimizations|associative-math|reciprocal-math|signed-zeros|cx-limited-range)$'
                        r'|-m(no-)?ieee$')
# game C's float flags, in their order
GAME_FLOATS = ['-ffast-math', '-ffp-contract=fast', '-mno-ieee']


def link_time(words):
    """Whether a compile's words put its object in the link-time compile: the last of -flto, -flto=COUNT or
    -flto=MODE and -fno-lto decides, as it does for GCC. -flto-partition= and its kin choose how a link-time
    compile is cut, and put no object in one."""
    on = False
    for word in words:
        if word == '-flto' or word.startswith('-flto='):
            on = True
        elif word == '-fno-lto':
            on = False
    return on


class Floats(unittest.TestCase):
    def test_compiles_game_c_data_and_each_images_link_under_game_floats_and_sh4zam_under_its_own(self):
        # game C's objects, a data source's, which stays out of the link-time compile, the code that compile writes
        # for each image, and SH4ZAM's archive all take -ffast-math -ffp-contract=fast -mno-ieee. SH4ZAM's archive
        # also places each function and datum in its own section
        with stood_in({'config/data_sources.txt': 'modules/shared/a.c\n'}) as root:
            status, output = make(root, '-n', 'dc', SH_ELF)
        self.assertEqual(status, 0, output)
        built = commands(output)
        for target in ('modules/shared/a.o', 'src/main.o', 'census/1st_read.o', 'census/stg13.o', 'sh4zam/sh4/a.o'):
            self.assertEqual([word for word in built[f'build/dc/{target}'] if FLOAT_FLAG.match(word)], GAME_FLOATS,
                             target)
        self.assertEqual((link_time(built['build/dc/src/main.o']), link_time(built['build/dc/modules/shared/a.o'])),
                         (True, False))
        self.assertIn('-ffunction-sections', built['build/dc/sh4zam/sh4/a.o'])
        self.assertIn('-fdata-sections', built['build/dc/sh4zam/sh4/a.o'])

    def test_compiles_a_source_gcc_unfused_names_with_no_contraction_outside_the_link_time_compile(self):
        # a producer whose products must round apart turns fast-math and contraction off after game C's set, and
        # its object stays out of the link-time compile, which would inline it under its callers' contraction
        files = {'engine/dc/apart.c': '',
                 'config/dreamcast.mk': 'DC_REPLACED :=\nDC_ADDED := 1st_read:engine/dc/apart.c\n',
                 'config/gcc.mk': NEEDS['config/gcc.mk'] + 'GCC_UNFUSED := engine/dc/apart.c\n'}
        with stood_in(files) as root:
            status, output = make(root, '-n', 'dc', SH_ELF)
        self.assertEqual(status, 0, output)
        built = commands(output)
        apart = built['build/dc/engine/dc/apart.o']
        self.assertEqual([word for word in apart if FLOAT_FLAG.match(word)],
                         [*GAME_FLOATS, '-fno-fast-math', '-ffp-contract=off'])
        self.assertEqual((link_time(apart), link_time(built['build/dc/src/main.o'])), (False, True))
        # the tree's own list names sources the tree holds
        unfused = re.search(r'^GCC_UNFUSED := (.*)$', (ROOT / 'config/gcc.mk').read_text(), re.M).group(1).split()
        self.assertEqual([name for name in unfused if not (ROOT / name).is_file()], [])

    def test_reads_the_link_time_compile_as_gcc_does(self):
        # the last of -flto, with or without a count or a mode, and -fno-lto decides. a partition option alone
        # leaves an object out, so game C that lost -flto for one would fail the checks above
        for words, taken in ((['-flto'], True), (['-flto=1'], True), (['-flto=auto'], True),
                             (['-flto', '-fno-lto'], False), (['-fno-lto', '-flto=jobserver'], True),
                             (['-flto-partition=one'], False), (['-flto-partition=one', '-flto'], True),
                             (['-O2'], False)):
            with self.subTest(words=words):
                self.assertEqual(link_time(words), taken)

    def test_takes_an_object_into_the_link_time_compile_by_an_lto_option_with_a_count_or_a_mode(self):
        # a data source's object or a GCC_UNFUSED source's that takes -flto with a count or a mode holds GCC's
        # intermediate code, and joins the link-time compile as one that takes -flto alone does
        for flag in ('-flto=1', '-flto=auto'):
            files = {'engine/dc/apart.c': '', 'config/data_sources.txt': 'modules/shared/a.c\n',
                     'config/dreamcast.mk': 'DC_REPLACED :=\nDC_ADDED := 1st_read:engine/dc/apart.c\n',
                     'config/gcc.mk': NEEDS['config/gcc.mk'] + 'GCC_UNFUSED := engine/dc/apart.c\n'
                     f'GCC_UNFUSED_FLAGS += {flag}\nGCC_DATA_FLAGS += {flag}\n'}
            with self.subTest(flag=flag), stood_in(files) as root:
                status, output = make(root, '-n', 'dc', SH_ELF)
                self.assertEqual(status, 0, output)
                built = commands(output)
                for target in ('engine/dc/apart.o', 'modules/shared/a.o'):
                    self.assertIn(flag, built[f'build/dc/{target}'], target)
                    self.assertTrue(link_time(built[f'build/dc/{target}']), target)


class Census(unittest.TestCase):
    def test_compiles_each_images_objects_whole_and_writes_what_they_leave_undefined(self):
        with stood_in({**SOURCES, 'modules/shared/a.c': 'a\nU stray\n'}) as root:
            status, output = make(root, 'dc', SH_ELF)
            self.assertEqual(status, 0, output)
            census = root / 'build/dc/census'
            self.assertEqual((census / '1st_read.in').read_text(), 'build/dc/src/main.o\n')
            self.assertEqual((census / 'stg13.in').read_text(),
                             'build/dc/modules/shared/a.o build/dc/modules/stg13/b.o\n')
            # each image's link takes its objects, SH4ZAM's archive, the division's and libgcc.a
            archive = 'build/dc/sh4zam/sh4/a.o\nbuild/dc/sh4zam/sh4/b.o\nbuild/dc/engine/dc/divide.o\n'
            self.assertEqual((census / 'stg13.o').read_text(), f'a\nU stray\nb\n{archive}libgcc\n')
            self.assertEqual((census / '1st_read.o').read_text(), f'main\n{archive}libgcc\n')
            self.assertEqual((census / 'stg13.txt').read_text(), 'stray\n')
            self.assertEqual((census / '1st_read.txt').read_text(), '')
            status, output = make(root, '-n', '-W', 'src/main.c', '-W', 'modules/stg13/b.src', 'dc', SH_ELF)
        # the stage's census takes the main executable's names, and the main executable's census takes none
        self.assertIn('python3 tools/census.py build/dc/census/stg13.o build/dc/census/stg13.txt --main '
                      'build/dc/census/1st_read.o --symbols config/1st_read/symbols.txt\n', output)
        self.assertIn('python3 tools/census.py build/dc/census/1st_read.o build/dc/census/1st_read.txt\n', output)
        # GCC_LTO_LINK ends with the wrap of each routine GCC_WRAPPED names, and the link takes the wrappers' archive
        # between SH4ZAM's and libgcc.a
        link = commands(output)['build/dc/census/stg13.o']
        self.assertEqual(link[link.index('-g0') + 1:], ['-Wl,--wrap=__sdivsi3_i4i', '-Wl,--wrap=__udivsi3_i4i', '-r',
                                                       '-nostdlib', '-flinker-output=nolto-rel', '-o',
                                                       'build/dc/census/stg13.o', '@build/dc/census/stg13.in',
                                                       'build/dc/sh4zam/libsh4zam.a', 'build/dc/engine/dc/libdivide.a',
                                                       'sh-elf/lib/gcc/sh-elf/*/libgcc.a'])
        self.assertIn('-flto-partition=balanced', link)


    def test_assembles_and_archives_the_wrappers_again_once_their_command_changes_and_on_no_other_edit(self):
        # build/dc/engine/dc/divide.cmd holds GAS_CHECKS and the text of dc_divide_as, and libdivide.cmd the text of
        # dc_divide_ar. A census links again once the archive does, and once GCC_WRAPPED, which GCC_LTO_LINK takes,
        # names another routine
        assembled, archive, linked = 'build/dc/engine/dc/divide.o', 'build/dc/engine/dc/libdivide.a', \
            'build/dc/census/stg13.o'
        edits = [('a comment in dc.mk', append('dc.mk', '# a comment\n'), False, False, False),
                 ('a comment in config/gcc.mk', append('config/gcc.mk', '# a comment\n'), False, False, False),
                 ("GNU as's checks", replace('config/gcc.mk', 'GAS_CHECKS := --isa=sh4 ', 'GAS_CHECKS := --isa=sh4a '),
                  True, True, True),
                 ("the archive's command", replace('dc.mk', 'rcsD $@ $(DC_DIVIDE_OBJ)', 'rcsDv $@ $(DC_DIVIDE_OBJ)'),
                  False, True, True),
                 ('the wrapped routines', replace('config/gcc.mk', 'GCC_WRAPPED := __sdivsi3_i4i __udivsi3_i4i',
                                                  'GCC_WRAPPED := __sdivsi3_i4i'), False, False, True)]
        for name, edit, assembles, archives, links in edits:
            with self.subTest(name), stood_in(SOURCES) as root:
                status, output = make(root, 'dc', SH_ELF)
                self.assertEqual(status, 0, output)
                settle(root)
                edit(root)
                status, output = make(root, '-n', 'dc', SH_ELF)
                self.assertEqual(status, 0, output)
                built = commands(output)
                self.assertEqual(assembled in built, assembles, output)
                self.assertEqual(bool(re.search(rf'sh-elf-ar \S+ {re.escape(archive)} ', output)), archives, output)
                self.assertEqual(linked in built, links, output)

    def test_lto_budget_reaches_the_terminal_link(self):
        target = 'build/dc/census/stg13.o'
        with stood_in(SOURCES) as root:
            gcc = root / 'sh-elf/bin/sh-elf-gcc'
            # Only the actual terminal invocation has a response file.
            (root / 'pool.mk').write_text('all: ; @:\n')
            watch = ('case " $* " in *" @"*) printf "%s\\n" "$MAKEFLAGS" "$*" >> lto-runs; '
                     'if test -n "$MAKEFLAGS"; then "$MAKE" --no-print-directory -f pool.mk > pool-log 2>&1 '
                     '|| exit 1; fi ;; esac\n')
            gcc.write_text(gcc.read_text().replace('#!/bin/sh\n', '#!/bin/sh\n' + watch))
            seen = root / 'lto-runs'
            status, output = make(root, '-j2', SH_ELF, target)
            self.assertEqual(status, 0, output)
            flags, args = seen.read_text().splitlines()
            self.assertIn('--jobserver-', flags)
            # GNU make itself verifies that the descriptor or FIFO works.
            self.assertNotIn('jobserver unavailable', (root / 'pool-log').read_text())
            self.assertIn('-flto=1', args.split())
            seen.unlink()
            for mode, expected in (('-n', 0), ('-q', 1), ('-t', 0)):
                with self.subTest(mode=mode):
                    status, output = make(root, '-j2', mode, '-W', 'build/dc/modules/shared/a.o', SH_ELF, target)
                    self.assertEqual(status, expected, output)
                    self.assertFalse(seen.exists(), output)

            status, output = make(root, '-j2', SH_ELF, 'DC_LTO_JOBS=2', target)
            self.assertEqual(status, 0, output)
            flags, args = seen.read_text().splitlines()
            self.assertEqual(flags, '')
            self.assertIn('-flto=2', args.split())
            seen.unlink()
            status, output = make(root, '-j2', SH_ELF, 'DC_LTO_JOBS=2', target)
            self.assertEqual(status, 0, output)
            self.assertFalse(seen.exists(), output)
            status, output = make(root, SH_ELF, 'DC_LTO_JOBS=auto', target)
            self.assertNotEqual(status, 0, output)
            self.assertIn('positive decimal worker count', output)

    def test_disc_free_census_tracks_the_data_schema_and_filename_provider(self):
        provider = 'modules/shared/a'
        report = 'build/dc/check/census/stg13.txt'
        census = f'python3 tools/census.py build/dc/check/census/stg13.o {report}'
        files = {**SOURCES, 'config/bodies.mk': (ROOT / 'config/bodies.mk').read_text(),
                 f'{provider}.c': '#include "names.h"\nconst char names[4] = {\n#include "shared/a/names.inc"\n};\n',
                 'modules/shared/names.h': 'extern const char names[4];\n',
                 f'offsets/{provider}.bindings': '',
                 f'offsets/{provider}.txt': 'datum names C 0x00000000 4\n',
                 'config/stg13/data.txt': f'0x8c500200 names land_filenames {provider}.c 4\n',
                 'config/stg13/symbols.txt': '0x8c500200 names\n'}
        with stood_in(files) as root:
            append('config/stg13/splits.txt', f'C 0x8c500200 0x8c500204\n{provider}.c C 0x8c500200 0x8c500204\n')(root)
            status, output = make(root, SH_ELF, report)
            self.assertEqual(status, 0, output)
            # make --trace reports the exact stale prerequisite when an unchanged link runs.
            # Record both inventories before the dry run: make updates them while reading the rules.
            link = root / 'build/dc/check/census/stg13.o'
            stamps = (link.with_suffix('.in'), link.with_suffix('.cmd'))

            def identities():
                return [(path.name, path.stat().st_mtime_ns, path.read_bytes()) for path in stamps]

            before = identities()
            status, output = make(root, '--trace', '-n', SH_ELF, report)
            self.assertEqual(status, 0, output)
            if census in output:
                output += (f'\nStage link mtime (ns): {link.stat().st_mtime_ns}\n'
                           f'Inventory and command before: {before!r}\nAfter: {identities()!r}')
            self.assertNotIn(census, output)
            for source in ('tools/land_data.py', 'tools/cart_data.py', 'tools/chunk_poses.py', 'tools/layout.py',
                           'modules/shared/names.h', f'offsets/{provider}.txt', f'offsets/{provider}.bindings'):
                with self.subTest(source=source):
                    status, output = make(root, '-n', '-W', source, SH_ELF, report)
                    self.assertEqual(status, 0, output)
                    self.assertIn(census, output)
            (root / f'offsets/{provider}.bindings').unlink()
            status, output = make(root, '-n', SH_ELF, report)
            self.assertEqual(status, 0, output)
            self.assertIn(census, output)
            (root / f'offsets/{provider}.txt').unlink()
            status, output = make(root, SH_ELF, report)
            self.assertNotEqual(status, 0, output)
            self.assertIn(f'offsets/{provider}.txt', output)

    def test_generates_the_content_again_once_an_optional_table_leaves(self):
        provider = 'modules/shared/a'
        content, decoded = 'tools/content.py stg13', 'build/orig/SONIC2/STG13.BIN'
        files = {**SOURCES, 'config/bodies.mk': (ROOT / 'config/bodies.mk').read_text(),
                 f'{provider}.c': 'const char names[4];\n', f'offsets/{provider}.txt': 'datum names C 0x00000000 4\n',
                 'config/stg13/data.txt': f'0x8c500200 names land_filenames {provider}.c 4\n',
                 'config/stg13/symbols.txt': '0x8c500200 names\n', 'orig/SONIC2/STG13.PRS': ''}
        with stood_in(files) as root:
            status, output = make(root, SH_ELF, '-n', '-o', decoded, 'build/dc/content/stg13.s')
            self.assertEqual(status, 0, output)
            self.assertIn(content, output)
            (root / 'build/dc/content').mkdir(parents=True, exist_ok=True)
            (root / 'build/dc/content/stg13.s').write_text('')
            settle(root)
            status, output = make(root, SH_ELF, '-n', '-o', decoded, 'build/dc/content/stg13.s')
            self.assertEqual(status, 0, output)
            self.assertNotIn(content, output)
            (root / f'offsets/{provider}.txt').unlink()
            status, output = make(root, SH_ELF, '-n', '-o', decoded, 'build/dc/content/stg13.s')
        self.assertEqual(status, 0, output)
        self.assertIn(content, output)

    def test_assembles_the_content_again_once_its_command_changes_and_on_no_other_edit(self):
        # build/dc/content/stg13.cmd holds GAS_CHECKS and the text of dc_content_as
        provider = 'modules/shared/a'
        decoded, assembled = 'build/orig/SONIC2/STG13.BIN', 'build/dc/content/stg13.o'
        files = {**SOURCES, 'config/bodies.mk': (ROOT / 'config/bodies.mk').read_text(),
                 f'{provider}.c': 'const char names[4];\n', f'offsets/{provider}.txt': 'datum names C 0x00000000 4\n',
                 'config/stg13/data.txt': f'0x8c500200 names land_filenames {provider}.c 4\n',
                 'config/stg13/symbols.txt': '0x8c500200 names\n', 'orig/SONIC2/STG13.PRS': ''}
        edits = [('a comment in dc.mk', append('dc.mk', '# a comment\n'), False),
                 ('a comment in config/gcc.mk', append('config/gcc.mk', '# a comment\n'), False),
                 ("GNU as's checks", replace('config/gcc.mk', 'GAS_CHECKS := --isa=sh4 ', 'GAS_CHECKS := --isa=sh4a '),
                  True)]
        for name, edit, assembles in edits:
            with self.subTest(name), stood_in(files) as root:
                status, output = make(root, SH_ELF, '-n', '-o', decoded, assembled)
                self.assertEqual(status, 0, output)
                (root / 'build/dc/content/stg13.s').write_text('')
                settle(root)
                status, output = make(root, SH_ELF, '-o', decoded, assembled)
                self.assertEqual(status, 0, output)
                settle(root)
                edit(root)
                status, output = make(root, SH_ELF, '-n', '-o', decoded, assembled)
                self.assertEqual(status, 0, output)
                self.assertEqual(assembled in commands(output), assembles, output)

    def test_make_43_retained_newline_does_not_rewrite_a_census_command(self):
        with stood_in(SOURCES) as root:
            # Exercise the 4.3 read result without depending on the host allocator or make version.
            wanted = 'build/dc/census/stg13.cmd'
            retaining(root, wanted)
            settle(root)
            args = (SH_ELF, '--eval=MAKE_VERSION := 4.3', 'build/dc/census/stg13.txt')
            status, output = make(root, *args)
            self.assertEqual(status, 0, output)
            stamp = root / wanted
            command = stamp.read_bytes()
            original_time = stamp.stat().st_mtime_ns
            status, output = make(root, '-n', *args)
            self.assertEqual(status, 0, output)
            self.assertNotIn('python3 tools/census.py', output)
            self.assertEqual(stamp.stat().st_mtime_ns, original_time)
            self.assertEqual(stamp.read_bytes(), command)
            # A real difference still invalidates the link, including whitespace inside the command.
            self.assertIn(b' -O2 ', command)
            stamp.write_bytes(command.replace(b' -O2 ', b'  -O2 ', 1))
            status, output = make(root, '-n', *args)
            self.assertEqual(status, 0, output)
            self.assertIn('python3 tools/census.py', output)
            self.assertEqual(stamp.read_bytes(), command)

    def test_takes_a_name_the_main_executables_table_gains_out_of_each_other_census_and_links_nothing(self):
        with stood_in(SOURCES) as root:
            status, output = make(root, 'dc', SH_ELF)
            self.assertEqual(status, 0, output)
            settle(root)
            append('config/1st_read/symbols.txt', '0x8c010100 other\n')(root)
            status, output = make(root, '-n', 'dc', SH_ELF)
        self.assertEqual(status, 0, output)
        self.assertEqual(commands(output), {}, output)
        self.assertIn('python3 tools/census.py build/dc/census/stg13.o build/dc/census/stg13.txt', output)
        self.assertNotIn('python3 tools/census.py build/dc/census/1st_read.o', output)

    def test_writes_an_empty_census_for_an_image_that_places_no_source(self):
        title = {'config/title/splits.txt': 'file SONIC2/TITLE.PRS\nP 0x8c500000 0x8c500100\n'}
        with stood_in(title) as root:
            status, output = make(root, 'dc', SH_ELF)
            self.assertEqual(status, 0, output)
            self.assertEqual((root / 'build/dc/census/title.in').read_text(), '\n')
            self.assertTrue((root / 'build/dc/census/title.txt').exists())


class Check(unittest.TestCase):
    def test_layout_only_bodies_stay_out_of_the_production_link(self):
        stage = 'modules/shared/a'
        check_obj, real_obj = f'build/dc/check/{stage}.o', f'build/dc/{stage}.o'
        # make takes a.c for a body source, though it includes no body, and config/bodies.mk gives only the two
        # functions dc.mk reads. a.c is no C, so a polygon_lists that declares nothing stands in
        settings = (SH_ELF, f'--eval=override BODY_C := {stage}.c')
        bodies = f'body_root = $2/modules\nbody_includes = $2/{stage}/values.inc\n'
        lists = "import sys\nfrom pathlib import Path\nPath(sys.argv[2]).write_text('')\n"
        with stood_in({**SOURCES, 'config/bodies.mk': bodies, f'build/stub/{stage}/values.inc': '0\n',
                       'tools/polygon_lists.py': lists}) as root:
            status, output = make(root, 'dc-check', *settings)
            self.assertEqual(status, 0, output)
            self.assertTrue((root / check_obj).is_file())
            self.assertFalse((root / real_obj).exists())
            self.assertFalse((root / 'build/dc/check/census/1st_read.o').exists())
            checked, real = (root / f'build/dc/{sub}census/stg13.in' for sub in ('check/', ''))
            self.assertEqual(checked.read_text(), real.read_text().replace(real_obj, check_obj))
            status, output = make(root, 'build/dc/census/stg13.o', *settings)
            self.assertNotEqual(status, 0, output)
            self.assertIn(f'build/gen/{stage}/values.inc', output)
            body = root / f'build/gen/{stage}/values.inc'
            body.parent.mkdir(parents=True)
            body.write_text('42\n')
            status, output = make(root, '-n', '-W', f'{stage}.c', 'dc-check', 'build/dc/census/stg13.o', *settings)
            self.assertEqual(status, 0, output)
            built = commands(output)
            self.assertIn('-Ibuild/stub/modules', built[check_obj])
            self.assertIn('-Ibuild/gen/modules', built[real_obj])
            self.assertNotIn('-Ibuild/stub/modules', built[real_obj])
            # each object compiles the source's polygon list declarations, with the source included ahead of them
            for obj in (check_obj, real_obj):
                self.assertEqual(built[obj][-3:], ['-include', f'{stage}.c', f'build/dc/{stage}.lists.c'])

    def test_polygon_list_sizes_follow_a_header_that_loses_its_local_override(self):
        source = ('#include "element.h"\n'
                  'typedef struct { int *vlist; short *plist; float center[3]; float r; } NJS_CNK_MODEL;\n'
                  'static Element flat[5] = {\n#include "shared/a/flat.inc"\n};\n'
                  'NJS_CNK_MODEL model = {\n#include "shared/a/model.inc"\n};\n')
        local = 'modules/shared/element.h'
        lists = 'build/dc/modules/shared/a.lists.c'
        files = {**SOURCES, 'modules/shared/a.c': source, local: 'typedef long Element;\n',
                 'sdk/include/element.h': 'typedef short Element;\n', 'offsets/modules/shared/a.txt': '',
                 'offsets/modules/shared/a.bindings': 'pointer model 0x00000004 flat\n',
                 'config/bodies.mk': (ROOT / 'config/bodies.mk').read_text()}
        with stood_in(files) as root:
            status, output = make(root, lists, SH_ELF)
            self.assertEqual(status, 0, output)
            self.assertIn('/* polygon list flat 20 0 */', (root / lists).read_text())
            settle(root)
            (root / local).unlink()
            status, output = make(root, lists, SH_ELF)
            self.assertEqual(status, 0, output)
            self.assertIn('/* polygon list flat 10 0 */', (root / lists).read_text())

    def test_compiles_a_body_sources_object_again_once_dc_body_changes_and_on_no_other_edit_to_dc_mk(self):
        # the object's .cmd file holds dc_body's text, which gives the object its search path. The object and the
        # disc-free census that links it build again for a new search path, and for a comment nothing does
        stage = 'modules/shared/a'
        check_obj = f'build/dc/check/{stage}.o'
        settings = (SH_ELF, f'--eval=override BODY_C := {stage}.c')
        bodies = f'body_root = $2/modules\nbody_includes = $2/{stage}/values.inc\n'
        lists = "import sys\nfrom pathlib import Path\nPath(sys.argv[2]).write_text('')\n"
        searched = replace('dc.mk', '$(comma)$(call body_root,$1,build/stub)\n',
                           '$(comma)$(call body_root,$1,build/stub),sdk/include\n')
        edits = [('a comment', append('dc.mk', '# a comment\n'), set()),
                 ('the search path', searched, {check_obj, 'build/dc/check/census/stg13.o'})]
        for name, edit, rebuilt in edits:
            with self.subTest(name), stood_in({**SOURCES, 'config/bodies.mk': bodies, 'tools/polygon_lists.py': lists,
                                               f'build/stub/{stage}/values.inc': '0\n'}) as root:
                status, output = make(root, 'dc-check', *settings)
                self.assertEqual(status, 0, output)
                settle(root)
                edit(root)
                status, output = make(root, '-n', 'dc-check', *settings)
                self.assertEqual(status, 0, output)
                self.assertEqual(set(commands(output)), rebuilt, output)

    def test_fails_on_a_number_for_ram_that_no_row_of_config_addresses_txt_explains(self):
        # a header and a stub body each hold one. make dc-check reads the stub body, and make dc the full build's.
        # The check reads the body's kind from a.c's declarations. make fails on a source that includes a body
        # but has no offsets table, so a.c has an empty one
        stage = 'modules/shared/a'
        settings = (SH_ELF, f'--eval=override BODY_C := {stage}.c')
        bodies = f'body_root = $2/modules\nbody_includes = $2/{stage}/values.inc\n'
        files = {**SOURCES, f'{stage}.c': 'long values[1] = {\n#include "shared/a/values.inc"\n};\n',
                 f'offsets/{stage}.txt': '', 'config/bodies.mk': bodies,
                 'src/areas.h': '#define SLOT ((char *)0x8c500000)\n',
                 f'build/stub/{stage}/values.inc': '0x8c500000\n', f'build/gen/{stage}/values.inc': '0\n'}
        with stood_in(files) as root:
            status, output = make(root, 'dc-check', *settings)
            self.assertNotEqual(status, 0, output)
            self.assertIn('src/areas.h:1: 0x8c500000, which no row of config/addresses.txt explains', output)
            self.assertIn(f'build/stub/{stage}/values.inc:1: 0x8c500000, which no row', output)
            append('config/addresses.txt', 'src/areas.h  0x8c500000  1  anchor  SLOT  the slot\n'
                   f'build/stub/{stage}/values.inc  0x8c500000  1  data  a value\n')(root)
            status, output = make(root, 'dc-check', *settings)
            self.assertEqual(status, 0, output)
            self.assertIn('  addrs  config/addresses.txt\n', output)
            status, output = make(root, 'dc', *settings)
            self.assertEqual(status, 0, output)
            self.assertIn('  addrs  config/addresses.txt\n', output)
            status, output = make(root, '-n', '-W', 'src/areas.h', 'dc', *settings)
        self.assertEqual(status, 0, output)
        self.assertIn('python3 tools/addresses.py --bodies build/dc/addresses/gen.txt ', output)

    def test_sums_input_and_terminal_objects_reports_link_commands_and_tool_identities(self):
        with stood_in(SOURCES) as root:
            status, output = make(root, 'dc-check', SH_ELF)
            self.assertEqual(status, 0, output)
            lines = (root / 'build/dc/check.txt').read_text().splitlines()
        tools = ['bin/sh-elf-' + name for name in ('as', 'gcc', 'ld', 'ar', 'objcopy')]
        tools += [f'{LIBEXEC}/{name}' for name in ('cc1', 'lto1', 'lto-wrapper', 'collect2', 'liblto_plugin.so')]
        expected = [f'sh-elf/{name}' for name in [*tools, LIBGCC]]
        expected += [f'build/dc/census/{image}.{ext}' for image in ('1st_read', 'stg13') for ext in ('cmd', 'o', 'txt')]
        expected += ['build/dc/modules/shared/a.o', 'build/dc/modules/stg13/b.o', 'build/dc/sh4zam/libsh4zam.a',
                     'build/dc/sh4zam/sh4/a.o', 'build/dc/sh4zam/sh4/b.o', 'build/dc/src/main.o',
                     'build/dc/engine/dc/divide.o', 'build/dc/engine/dc/libdivide.a']
        self.assertEqual([line.split('  ')[1] for line in lines], sorted(expected))

    def test_fails_on_each_name_a_census_holds_that_no_row_of_its_image_expects(self):
        # the main executable and the stage each leave shared_name undefined, and the stage leaves stage_name too
        files = {**SOURCES, 'src/main.c': 'main\nU shared_name\n',
                 'modules/shared/a.c': 'a\nU shared_name\nU stage_name\n',
                 'config/imports.txt': '# image  name  reason\nstg13  stage_name  a test\nstg13  shared_name  a test\n'}
        with stood_in(files) as root:
            status, output = make(root, 'dc-check', SH_ELF)
            self.assertNotEqual(status, 0, output)
            self.assertIn('build/dc/census/1st_read.txt: shared_name: undefined, and no row of config/imports.txt '
                          'gives it for 1st_read\n', output)
            self.assertNotIn('census/stg13.txt', output)
            self.assertNotIn('  census ', output)
            append('config/imports.txt', '1st_read  shared_name  a test\n')(root)
            status, output = make(root, 'dc-check', SH_ELF)
        self.assertEqual(status, 0, output)
        self.assertTrue(output.endswith('  census 3 names in 2 censuses, 2 of them distinct\n'), output)

    def test_fails_on_each_row_whose_name_its_images_census_doesnt_hold_and_on_a_row_without_a_reason(self):
        files = {**SOURCES, 'config/imports.txt': '# image  name  reason\n\nstg13  gone  a test\n1st_read  bare\n'}
        with stood_in(files) as root:
            status, output = make(root, 'dc-check', SH_ELF)
        self.assertNotEqual(status, 0, output)
        self.assertIn('config/imports.txt:3: gone: the census of stg13 holds no such name\n', output)
        self.assertIn('config/imports.txt:4: not a row: IMAGE NAME REASON\n', output)
        self.assertNotIn(': bare:', output)

    def test_stops_the_sums_on_a_stamp_line_whose_path_doesnt_open_with_sh_elfs(self):
        # the shell that refreshes GCC's stamp expands SH_ELF's glob, sh-el[f], to sh-elf, the name it matches
        with stood_in(SOURCES) as root:
            status, output = make(root, 'dc-check', 'SH_ELF=sh-el[f]')
            self.assertNotEqual(status, 0, output)
            self.assertIn('  sums   build/dc/check.txt\nbuild/tools/gcc.id:1: not a hash and a path under sh-el[f]/\n',
                          output)
            self.assertFalse((root / 'build/dc/check.txt').exists())

    def test_jobserver_and_one_private_worker_have_distinct_link_receipts(self):
        census = 'build/dc/census/'
        kinder = census + 'chaostgkinder'
        stamps = {census + '1st_read.cmd', census + 'stg13.cmd', kinder + '.cmd', kinder + '-layout.cmd'}
        links = {census + '1st_read.o', census + 'stg13.o', kinder + '.o', kinder + '-sdk.o', kinder + '-layout.o'}
        files = {**SOURCES, 'config/chaostgkinder/bss.ld': '',
                 'config/chaostgkinder/splits.txt': ('file SONIC2/CHAOSTGKINDER.BIN\n'
                                                     'P 0x8c900000 0x8c900040\nPSG 0x8c900040 0x8c900080\n'
                                                     'modules/shared/a.c P 0x8c900000 0x8c900040\n'
                                                     'modules/stg13/b.src PSG 0x8c900040 0x8c900080\n')}
        with stood_in(files) as root:
            def check(budget, expected_links):
                status, output = make(root, '-j2', 'V=1', SH_ELF, 'DC_LTO_JOBS=' + budget, 'dc-check')
                self.assertEqual(status, 0, output)
                self.assertEqual(links.intersection(commands(output)), expected_links, output)
                return sums(root)

            # Both modes pass -flto=1, but only the first inherits Make's pool.
            shared = check('jobserver', links)
            private = check('1', links)
            self.assertEqual(shared.keys(), private.keys())
            self.assertEqual({path for path in shared if shared[path] != private[path]}, stamps)
            self.assertEqual(check('1', set()), private)
            self.assertEqual(check('jobserver', links), shared)

    def test_tool_identity_and_link_flags_survive_a_toolchain_move(self):
        with tempfile.TemporaryDirectory() as outside, stood_in(SOURCES) as root:
            prefix = Path(outside) / 'first'
            (root / 'sh-elf').rename(prefix)

            def receipt():
                status, output = make(root, 'dc-check', f'SH_ELF={prefix}')
                self.assertEqual(status, 0, output)
                return sums(root)

            original = receipt()
            prefix = prefix.rename(Path(outside) / 'second')
            self.assertEqual(receipt(), original)
            tool = f'{LIBEXEC}/lto1'
            (prefix / tool).write_text('new link-time compiler\n')
            changed = receipt()
            self.assertEqual([p for p in original if changed[p] != original[p]], [f'sh-elf/{tool}'])
            replace('config/gcc.mk', '-O2 -flto=', '-O1 -flto=')(root)
            flags = receipt()
            self.assertEqual([p for p in changed if flags[p] != changed[p]],
                             ['build/dc/census/1st_read.cmd', 'build/dc/census/stg13.cmd'])


class Sh4zam(unittest.TestCase):
    def test_compiles_the_sh_4_back_end_alone_and_archives_it(self):
        with stood_in() as root:
            status, output = make(root, 'dc', SH_ELF)
            self.assertEqual(status, 0, output)
            self.assertEqual((root / 'build/dc/sh4zam/libsh4zam.a').read_text(),
                             'build/dc/sh4zam/sh4/a.o\nbuild/dc/sh4zam/sh4/b.o\n')
            self.assertFalse((root / 'build/dc/sh4zam/sw').exists())
            status, output = make(root, '-n', '-W', 'tools/sh4zam/source/sh4/a.c', 'dc', SH_ELF)
        words = commands(output)['build/dc/sh4zam/sh4/a.o']
        self.assertIn('-Isdk/include', words)
        self.assertEqual([word for word in words if word.startswith('-O')], ['-O2'])
        self.assertNotIn('-flto', words)

    def test_copies_each_file_whose_hash_matches_from_sh4zam_and_fetches_the_others(self):
        copy = {f'copy/{path[len("tools/sh4zam/"):]}': text for path, text in LIBRARY.items()}
        unfetched = {path: None for path in LIBRARY}
        for name, altered, fetches in (('all match', {}, False), ('one differs', {'copy/LICENSE': 'other\n'}, True)):
            with self.subTest(name), stood_in({**copy, **altered, 'tools/sh4zam/fetched.txt': ''}) as root:
                for path in unfetched:
                    (root / path).unlink()
                curl = '#!/bin/sh\necho "curl $*" >&2\nexit 1\n'
                (root / 'bin').mkdir()
                (root / 'bin/curl').write_text(curl)
                (root / 'bin/curl').chmod(0o755)
                with host() as path:
                    status, output = make(root, 'dc', SH_ELF, 'SH4ZAM=copy', path=f'{root / "bin"}:{path}')
                self.assertEqual(status != 0, fetches, output)
                downloads = [shlex.split(line) for line in output.splitlines() if line.startswith('curl ')]
                self.assertEqual(len(downloads), int(fetches), output)
                if fetches:
                    self.assertEqual(downloads[0][-3:-1], ['-o', 'tools/sh4zam/LICENSE.part'])
                    self.assertRegex(downloads[0][-1], r'^https://raw\.githubusercontent\.com/'
                                     r'gyrovorbis/sh4zam/[0-9a-f]{40}/LICENSE$')
                self.assertEqual((root / 'tools/sh4zam/fetched.txt').exists(), not fetches)
                if not fetches:
                    self.assertEqual((root / 'tools/sh4zam/source/sh4/a.c').read_text(), 'source/sh4/a.c\n')

    def test_copies_each_file_from_sh4zam_with_a_sha256sum_like_macos_s(self):
        # each file of the copy matches its line, so make fetches none
        copy = {f'copy/{path[len("tools/sh4zam/"):]}': text for path, text in LIBRARY.items()}
        with stood_in({**copy, 'tools/sh4zam/fetched.txt': ''}) as root:
            for path in LIBRARY:
                (root / path).unlink()
            stand_in(root, 'bin/curl', RAN)
            status, output = make(root, 'dc', SH_ELF, 'SH4ZAM=copy', path=macos_sha256sum(root), uname=MACS[0])
            self.assertEqual(status, 0, output)
            self.assertEqual({path: (root / path).read_text() for path in LIBRARY}, LIBRARY)
            self.assertFalse((root / 'ran').exists())

    def test_fetches_for_another_pin_each_file_that_is_missing_or_holds_another_hash_and_no_other(self):
        # the last fetch was another pin's: it left a.h other bytes and no b.s, and each other file as this pin has it
        with stood_in({'tools/sh4zam/include/sh4zam/a.h': "another pin's\n",
                       'tools/sh4zam/fetched.txt': 'another pin\n'}) as root:
            (root / 'tools/sh4zam/source/sh4/b.s').unlink()
            status, output = make(root, '-n', 'dc', SH_ELF)
        self.assertEqual(status, 0, output)
        self.assertEqual(sorted(fetches(output)), ['tools/sh4zam/include/sh4zam/a.h', 'tools/sh4zam/source/sh4/b.s'],
                         output)

    def test_fetches_every_file_for_another_pin_on_a_host_whose_sha256sum_hashes_none(self):
        # make learns which files are in place from sha256sum's lines, so one that prints none leaves none in place
        with stood_in({'tools/sh4zam/fetched.txt': 'another pin\n'}) as root:
            stand_in(root, 'bin/sha256sum', '#!/bin/sh\nexit 1\n')
            status, output = make(root, '-n', 'tools/sh4zam/fetched.txt', SH_ELF,
                                  path=f'{root / "bin"}{os.pathsep}{os.environ["PATH"]}')
        self.assertEqual(status, 0, output)
        self.assertEqual(sorted(fetches(output)), sorted(LIBRARY), output)

    def test_leaves_a_file_another_pin_keeps_its_date_and_compiles_again_only_what_reads_a_file_it_changes(self):
        # main.o reads a.h, as the .d file GCC writes for it says. A pin that changes the guide alone, or adds a
        # document, compiles nothing. One that changes a.h compiles main.o again and what links it, and one that
        # changes a source of the library its object. Each fetches the file it changes and leaves every other its date
        header, guide = 'tools/sh4zam/include/sh4zam/a.h', 'tools/sh4zam/AGENTS.md'
        pins = [
            ('the guide', {**LIBRARY, guide: 'a later guide\n'}, [guide], set()),
            ('a new document', {**LIBRARY, 'tools/sh4zam/NOTES.md': 'notes\n'}, ['tools/sh4zam/NOTES.md'], set()),
            ('a header', {**LIBRARY, header: 'a later header\n'}, [header], {'src/main.o', 'census/1st_read.o'}),
            ('a source', {**LIBRARY, 'tools/sh4zam/source/sh4/a.c': 'a later source\n'},
             ['tools/sh4zam/source/sh4/a.c'], {'sh4zam/sh4/a.o', 'census/1st_read.o', 'census/stg13.o'}),
        ]
        for name, library, fetched, rebuilt in pins:
            copy = {f'copy/{path[len("tools/sh4zam/"):]}': text for path, text in library.items()}
            with self.subTest(name), stood_in(copy) as root:
                status, output = make(root, 'dc', SH_ELF)
                self.assertEqual(status, 0, output)
                append('build/dc/src/main.d', f'build/dc/src/main.o: {header}\n')(root)
                # make knows another pin by its lines, not by the date of tools/SHA256SUMS
                (root / 'tools/SHA256SUMS').write_text(pinned(library))
                settle(root)
                dates = {path: (root / path).stat().st_mtime_ns for path in LIBRARY}
                status, output = make(root, '-n', 'dc', SH_ELF, 'SH4ZAM=copy')
                self.assertEqual(status, 0, output)
                self.assertEqual(fetches(output), fetched, output)
                self.assertEqual({path[len('build/dc/'):] for path in commands(output)}, rebuilt, output)
                status, output = make(root, 'dc', SH_ELF, 'SH4ZAM=copy')
                self.assertEqual(status, 0, output)
                steps = [line.split() for line in output.splitlines()]
                self.assertEqual([step for step in steps if step[0] == 'fetch'], [['fetch', path] for path in fetched])
                if not rebuilt:
                    # the fetch is the run's one step
                    self.assertEqual(len(steps), len(fetched), output)
                self.assertEqual({path: (root / path).read_text() for path in library}, library)
                self.assertEqual({path: (root / path).stat().st_mtime_ns for path in LIBRARY if path not in fetched},
                                 {path: date for path, date in dates.items() if path not in fetched})
                self.assertEqual((root / 'tools/sh4zam/fetched.txt').read_text(), pinned(library))
                self.assertEqual(make(root, 'dc', SH_ELF), (0, f"{Path(MAKE).name}: Nothing to be done for 'dc'.\n"))

    def test_fetches_after_a_run_cut_short_each_file_the_run_left_and_none_it_put_in_place(self):
        # the copy's LICENSE holds another hash and curl fails, so the run stops there, after the guide
        copy = {f'copy/{path[len("tools/sh4zam/"):]}': text for path, text in LIBRARY.items()}
        with stood_in({**copy, 'copy/LICENSE': 'other\n'}) as root:
            for path in LIBRARY:
                (root / path).unlink()
            stand_in(root, 'bin/curl', '#!/bin/sh\nexit 1\n')
            status, output = make(root, 'dc', SH_ELF, 'SH4ZAM=copy',
                                  path=f'{root / "bin"}{os.pathsep}{os.environ["PATH"]}')
            self.assertNotEqual(status, 0, output)
            self.assertEqual((root / 'tools/sh4zam/AGENTS.md').read_text(), 'AGENTS.md\n')
            self.assertFalse((root / 'tools/sh4zam/fetched.txt').exists())
            status, output = make(root, '-n', 'dc', SH_ELF)
        self.assertEqual(status, 0, output)
        self.assertEqual(sorted(fetches(output)), sorted(set(LIBRARY) - {'tools/sh4zam/AGENTS.md'}), output)

    def test_removes_each_file_and_link_the_pin_no_longer_lists_by_its_whole_path(self):
        # a name with a newline in it is one path, not a second one in the checkout
        copy = {f'copy/{path[len("tools/sh4zam/"):]}': text for path, text in LIBRARY.items()}
        with stood_in({**copy, 'tools/sh4zam/old notes.txt': '', 'tools/sh4zam/old\nnotes.txt': '',
                       'notes.txt': 'kept\n', 'elsewhere.h': 'kept\n', 'tools/sh4zam/fetched.txt': 'another pin\n'}) \
                as root:
            (root / 'tools/sh4zam/include/old.h').symlink_to('../../../elsewhere.h')
            status, output = make(root, 'tools/sh4zam/fetched.txt', SH_ELF, 'SH4ZAM=copy')
            self.assertEqual(status, 0, output)
            self.assertFalse((root / 'tools/sh4zam/old notes.txt').exists())
            self.assertFalse((root / 'tools/sh4zam/old\nnotes.txt').exists())
            self.assertFalse((root / 'tools/sh4zam/include/old.h').is_symlink())
            self.assertEqual([(root / path).read_text() for path in ('notes.txt', 'elsewhere.h')], ['kept\n'] * 2)
            self.assertEqual({path: (root / path).read_text() for path in LIBRARY}, LIBRARY)
            self.assertEqual((root / 'tools/sh4zam/fetched.txt').read_text(), SUMS)

    def test_writes_no_record_of_the_fetch_where_find_fails_in_tools_sh4zam(self):
        # as it does where a directory under tools/sh4zam/ can't be read
        with stood_in({'tools/sh4zam/fetched.txt': 'another pin\n'}) as root:
            stand_in(root, 'bin/find', '#!/bin/sh\n[ "$1" != tools/sh4zam ] || '
                     '{ echo "find: tools/sh4zam/x: Permission denied" >&2; exit 1; }\n'
                     f'exec {shlex.quote(shutil.which("find"))} "$@"\n')
            status, output = make(root, 'tools/sh4zam/fetched.txt', SH_ELF,
                                  path=f'{root / "bin"}{os.pathsep}{os.environ["PATH"]}')
            self.assertNotEqual(status, 0, output)
            self.assertIn('tools/sh4zam/x: Permission denied', output)
            self.assertFalse((root / 'tools/sh4zam/fetched.txt').exists())

    def test_removes_nothing_where_tools_sha256sums_names_no_file_of_sh4zams(self):
        for name, sums in (('missing', None), ('no line', '')):
            with self.subTest(name), stood_in() as root:
                (root / 'tools/sh4zam/fetched.txt').unlink()
                if sums is None:
                    (root / 'tools/SHA256SUMS').unlink()
                else:
                    (root / 'tools/SHA256SUMS').write_text(sums)
                status, output = make(root, 'tools/sh4zam/fetched.txt', SH_ELF)
                self.assertNotEqual(status, 0, output)
                self.assertIn('tools/SHA256SUMS: no line for a file under tools/sh4zam/, so make removes none', output)
                self.assertEqual({path: (root / path).read_text() for path in LIBRARY}, LIBRARY)

    def test_writes_no_record_of_the_fetch_over_a_file_edited_since(self):
        with stood_in() as root:
            (root / 'tools/sh4zam/include/sh4zam/a.h').write_text('edited\n')
            status, output = make(root, 'tools/sh4zam/fetched.txt', SH_ELF)
            self.assertNotEqual(status, 0, output)
            self.assertIn('tools/sh4zam: a file differs from its line of tools/SHA256SUMS; make fetches it again',
                          output)
            self.assertFalse((root / 'tools/sh4zam/fetched.txt').exists())
            status, output = make(root, '-n', 'dc', SH_ELF)
        self.assertEqual(status, 0, output)
        self.assertEqual(fetches(output), ['tools/sh4zam/include/sh4zam/a.h'], output)

    def test_archives_again_without_the_member_of_a_source_another_pin_drops(self):
        # ar r adds and replaces the members it names and keeps every other, as this archiver does. A pin that drops
        # b.s leaves b.o in build/dc/, and the archive rewritten of a.o alone, as is each census that links it
        keeping = ('#!/bin/sh\nshift\nout=$1\nshift\n'
                   '{ [ ! -f "$out" ] || cat "$out"; printf "%s\\n" "$@"; } | sort -u > "$out.new" && '
                   'mv "$out.new" "$out"\n')
        archive = 'build/dc/sh4zam/libsh4zam.a'
        with stood_in({'sh-elf/bin/sh-elf-ar': keeping}) as root:
            status, output = make(root, 'dc', SH_ELF)
            self.assertEqual(status, 0, output)
            self.assertEqual((root / archive).read_text(), 'build/dc/sh4zam/sh4/a.o\nbuild/dc/sh4zam/sh4/b.o\n')
            (root / 'tools/SHA256SUMS').write_text(pinned({path: text for path, text in LIBRARY.items()
                                                           if path != 'tools/sh4zam/source/sh4/b.s'}))
            settle(root)
            status, output = make(root, 'dc', SH_ELF)
            self.assertEqual(status, 0, output)
            self.assertFalse((root / 'tools/sh4zam/source/sh4/b.s').exists())
            self.assertTrue((root / 'build/dc/sh4zam/sh4/b.o').exists())
            self.assertEqual((root / archive).read_text(), 'build/dc/sh4zam/sh4/a.o\n')
            for image in ('1st_read', 'stg13'):
                self.assertNotIn('sh4/b.o', (root / f'build/dc/census/{image}.o').read_text(), image)

    def test_assembles_a_pins_assembly_though_its_old_c_of_one_stem_is_still_in_place(self):
        with stood_in({'tools/sh4zam/source/sh4/b.c': 'b\n'}) as root:
            status, output = make(root, '-n', 'dc', SH_ELF)
        self.assertEqual(status, 0, output)
        self.assertEqual(commands(output)['build/dc/sh4zam/sh4/b.o'][0], 'sh-elf/bin/sh-elf-as')


class Toolchain(unittest.TestCase):
    def test_toolchain_recipe_can_be_read_without_game_link_settings(self):
        target = 'tools/sh-elf/bin/sh-elf-gcc'
        with stood_in({'config/gcc.mk': '$(error read game link settings)\n'}) as root:
            status, output = make(root, '-nB', target)
            self.assertEqual(status, 0, output)
            self.assertIn('--target=sh-elf', output)
            self.assertIn('unset MAKEFLAGS MFLAGS MAKELEVEL REGION CFLAGS_FOR_TARGET &&', output)
            self.assertFalse((root / target).exists())

    def test_writes_the_host_into_the_toolchains_receipt(self):
        # the Makefile asks uname for the host before it reads dc.mk, and the receipt holds it
        with stood_in() as root:
            for uname in (LINUX, *MACS):
                with self.subTest(uname):
                    status, output = make(root, '-nB', 'tools/sh-elf/bin/sh-elf-gcc', uname=uname)
                    self.assertEqual(status, 0, output)
                    self.assertIn(f' host {uname} binutils ', output)

    def test_refuses_a_toolchain_built_from_another_request_and_leaves_it_in_place(self):
        pinned = {f'tools/sh-elf/{path}': '' for path in ('bin/sh-elf-gcc', *SH_ELF_FILES)}
        with stood_in({**pinned, 'tools/sh-elf/request.txt': 'another build\n'}) as root:
            status, output = make(root, '-n', 'dc')
            self.assertTrue((root / 'tools/sh-elf/bin/sh-elf-gcc').exists())
        self.assertNotEqual(status, 0, output)
        self.assertIn('tools/sh-elf: its request.txt names another build than dc.mk\'s; remove tools/sh-elf', output)

    def test_refuses_a_toolchain_without_a_program_of_the_link_time_compile_and_names_it(self):
        with stood_in() as root:
            (root / f'sh-elf/{LIBEXEC}/lto1').unlink()
            status, output = make(root, '-n', 'dc', SH_ELF)
        self.assertNotEqual(status, 0, output)
        self.assertIn('sh-elf: its libexec/gcc/sh-elf/*/ holds no lto1, which make dc\'s link-time compile runs; '
                      'SH_ELF must name a toolchain whose GCC was configured with --enable-lto', output)

    def test_refuses_a_toolchain_of_more_than_one_gcc_version_and_names_each(self):
        # the rules name GCC's headers, cc1 and libgcc.a by a glob that takes one version
        with stood_in({'sh-elf/lib/gcc/sh-elf/16.1.0/include/stddef.h': ''}) as root:
            status, output = make(root, '-n', 'dc', SH_ELF)
        self.assertNotEqual(status, 0, output)
        self.assertRegex(output, r'\Adc\.mk:\d+: \*\*\* sh-elf: its lib/gcc/sh-elf/ holds more than one version of '
                                 r'GCC, (16\.1\.0 16\.2\.0|16\.2\.0 16\.1\.0), and make dc takes a toolchain of one\.  '
                                 r'Stop\.\n\Z')

    def test_fetches_the_toolchains_sources_as_tools_sha256sums_pins_them(self):
        pins = ''.join(line for line in (ROOT / 'tools/SHA256SUMS').read_text().splitlines(True)
                       if ' tools/sh-elf.src/' in line)
        with stood_in({'tools/SHA256SUMS': SUMS + pins, 'bin/xz': '#!/bin/sh\n', 'bin/c++': '#!/bin/sh\n'}) as root, \
                host() as path:
            status, output = make(root, '-n', 'dc', path=f'{root / "bin"}:{path}')
        self.assertEqual(status, 0, output)
        for source in ('binutils/binutils-2.47.tar.xz', 'gcc/gcc-16.2.0/gcc-16.2.0.tar.xz', 'mpc/mpc-1.3.1.tar.gz'):
            self.assertIn(f'https://ftp.gnu.org/gnu/{source}', output)
        self.assertIn('--enable-lto', output)

    def test_unpacks_no_toolchain_source_until_each_holds_its_pins_bytes(self):
        # curl writes the name the URL ends in, and each source's line of tools/SHA256SUMS pins those bytes. With
        # each line right, the recipe reaches tar, which stops it. With one wrong, it stops at that source's fetch,
        # leaves the source out of tools/sh-elf.src/, and unpacks none
        sources = [line.split()[1] for line in (ROOT / 'tools/SHA256SUMS').read_text().splitlines()
                   if ' tools/sh-elf.src/' in line]

        def pins(wrong=None):
            served = {path: Path(path).name + ('?' if path == wrong else '') + '\n' for path in sources}
            return SUMS + pinned(served)

        curl = '#!/bin/sh\nwhile [ $# -gt 1 ]; do [ "$1" = -o ] && out=$2; shift; done\necho "${1##*/}" > "$out"\n'
        for wrong in (None, *sources):
            with self.subTest(wrong=wrong), stood_in({'tools/SHA256SUMS': pins(wrong)}) as root:
                stand_in(root, 'bin/curl', curl)
                stand_in(root, 'bin/tar', '#!/bin/sh\ntouch unpacked\nexit 1\n')
                status, output = make(root, 'tools/sh-elf/bin/sh-elf-gcc',
                                      path=f'{root / "bin"}{os.pathsep}{os.environ["PATH"]}')
                self.assertNotEqual(status, 0, output)
                self.assertEqual((root / 'unpacked').exists(), wrong is None, output)
                if wrong:
                    self.assertFalse((root / wrong).exists(), output)
                else:
                    self.assertEqual([path for path in sources if not (root / path).is_file()], [], output)
                self.assertEqual(list((root / 'tools/sh-elf.src').glob('*.part')), [], output)


class Composition(unittest.TestCase):
    def test_pictures_adds_the_recorder_and_rebuilds_only_its_three_callers_both_ways(self):
        # Keep the port's rules for pace.c and the recorder. Give its two
        # Kamui sources a place beside them in this one small resident.
        kamui = ('sdk/ninja/kmsurfac_kamui_lib.c', 'sdk/ninja/interupt_kamui_lib.c')
        callers = ('engine/dc/pace.c', *kamui)
        recorder = 'engine/dc/pictures.c'
        rules = ((ROOT / 'config/dreamcast.mk').read_text() + '\nDC_REPLACED :=\n'
                 'DC_SOFDEC_LAYOUT :=\nDC_TERRAIN_LAYOUT :=\n'
                 'DC_ADDED := $(filter 1st_read:engine/dc/pace.c 1st_read:engine/dc/pictures.c,$(DC_ADDED))\n')
        files = {name: name + '\n' for name in (*callers, recorder)}
        slots = placing(f'{kamui[0]} P 0x8c010100 0x8c010120\n{kamui[1]} P 0x8c010120 0x8c010140\n')
        with stood_in({**SOURCES, **files, **slots, 'config/dreamcast.mk': rules,
                       'config/images.mk': 'dc-disc: dc\n'}) as root:
            initialized = False
            for goal in ('dc', 'dc-pictures', 'dc'):
                with self.subTest(goal=goal):
                    recording = goal == 'dc-pictures'
                    status, output = make(root, goal, SH_ELF)
                    self.assertEqual(status, 0, output)
                    linked = (root / 'build/dc/census/1st_read.o').read_text().splitlines()
                    self.assertEqual(recorder in linked, recording)
                    self.assertEqual('  gcc    src/main.c\n' in output, not initialized)
                    initialized = True
                    for name in ('src/main.c', *callers):
                        if name in callers:
                            self.assertIn(f'  gcc    {name}\n', output)
                        receipt = (root / 'build/dc' / Path(name).with_suffix('.cmd')).read_text()
                        self.assertEqual('-DPORT_PICTURES' in receipt.split(), recording and name in callers, name)
                    settle(root)

    def test_compiles_a_replacement_in_its_sources_place_and_an_addition_into_its_images_census(self):
        composed = {'config/dreamcast.mk': 'DC_REPLACED := modules/stg13/b.src:engine/b.c\nDC_ADDED := stg13:engine/c.c\n',
                    'engine/b.c': 'b in C\n', 'engine/c.c': 'c\n'}
        with stood_in(composed) as root:
            status, output = make(root, 'dc', SH_ELF)
            self.assertEqual(status, 0, output)
            self.assertEqual((root / 'build/dc/modules/stg13/b.o').read_text(), 'b in C\n')
            self.assertEqual((root / 'build/dc/census/stg13.in').read_text(),
                             'build/dc/modules/shared/a.o build/dc/modules/stg13/b.o build/dc/engine/c.o\n')
        self.assertIn('  gcc    engine/b.c\n', output)
        self.assertNotIn('  gas    modules/stg13/b.src\n', output)

    def test_game_include_order_change_rebuilds_replacement_and_added_objects(self):
        composed = {'config/dreamcast.mk': 'DC_REPLACED := modules/stg13/b.src:engine/b.c\nDC_ADDED := stg13:engine/c.c\n',
                    'engine/b.c': 'b in C\n', 'engine/c.c': 'c\n'}
        objects = ('build/dc/modules/stg13/b.o', 'build/dc/engine/c.o')
        with stood_in(composed) as root:
            status, output = make(root, SH_ELF, *objects)
            self.assertEqual(status, 0, output)
            settle(root)
            replace('config/compilers.mk', 'sdk/include,src,modules', 'modules,src,sdk/include')(root)
            status, output = make(root, '-n', SH_ELF, *objects)
        self.assertEqual(status, 0, output)
        compiled = commands(output)
        self.assertEqual(set(compiled), set(objects), output)
        for obj in objects:
            self.assertEqual([word for word in compiled[obj] if word.startswith('-I')],
                             ['-Imodules', '-Isrc', '-Isdk/include', '-I.'])

    def test_compiles_a_source_the_main_executable_adds_that_nothing_calls(self):
        # the Dreamcast engine's kernels: two sources of engine/dc/, each including its header by a quoted name,
        # which the main executable adds and no source of the game calls yet
        kernels = {'config/dreamcast.mk': ('DC_REPLACED :=\n'
                                           'DC_ADDED := 1st_read:engine/dc/xmtrx.c 1st_read:engine/dc/turn.c\n'),
                   'engine/dc/xmtrx.h': '', 'engine/dc/xmtrx.c': 'xmtrx\n', 'engine/dc/turn.c': 'turn\n'}
        with stood_in({**SOURCES, **kernels}) as root:
            status, output = make(root, 'dc', SH_ELF)
            self.assertEqual(status, 0, output)
            self.assertEqual((root / 'build/dc/engine/dc/turn.o').read_text(), 'turn\n')
            self.assertEqual((root / 'build/dc/census/1st_read.in').read_text(),
                             'build/dc/src/main.o build/dc/engine/dc/xmtrx.o build/dc/engine/dc/turn.o\n')
            self.assertTrue((root / 'build/dc/census/1st_read.o').read_text().startswith('main\nxmtrx\nturn\n'))
            status, output = make(root, '-n', '-W', 'engine/dc/xmtrx.c', 'dc', SH_ELF)
        words = commands(output)['build/dc/engine/dc/xmtrx.o']
        self.assertEqual([word for word in words if word.startswith('-I')],
                         ['-Isdk/include', '-Isrc', '-Imodules', '-I.'])
        self.assertIn('-frandom-seed=engine/dc/xmtrx.c', words)
        self.assertEqual(words[-1], 'engine/dc/xmtrx.c')

    def test_compiles_once_a_source_two_images_add(self):
        # the crash screen, which the main executable adds and so does an overlay that boots under the retail one
        composed = {'config/dreamcast.mk': 'DC_REPLACED :=\nDC_ADDED := 1st_read:engine/c.c stg13:engine/c.c\n',
                    'engine/c.c': 'c\n'}
        with stood_in({**SOURCES, **composed}) as root:
            status, output = make(root, 'dc', SH_ELF)
            self.assertEqual(status, 0, output)
            self.assertEqual(output.count('  gcc    engine/c.c\n'), 1, output)
            for image, objects in (('1st_read', 'build/dc/src/main.o'),
                                   ('stg13', 'build/dc/modules/shared/a.o build/dc/modules/stg13/b.o')):
                self.assertEqual((root / f'build/dc/census/{image}.in').read_text(), f'{objects} build/dc/engine/c.o\n')

    def test_the_ports_composition_replaces_each_retail_kernel_that_cannot_run_beside_gccs_code(self):
        # each of these files exports the names its C defines and carries no @asm abi tag, so neither make
        # dc-check's census nor tools/tags.py --abi refuses it: only its row of config/dreamcast.mk, as make reads
        # it, keeps it out of the port
        required = {
            # BSR to a C routine GCC may place out of its reach, and the D8 loop writes the caller's R8
            'sdk/ninja/njDirectPointLoops.src': 'engine/dc/direct_points.c',
            # BSR to a C routine GCC may place out of its reach
            'sdk/ninja/njLine3DKernels.src': 'engine/dc/line.c',
            # _quick_strcmp1 reads a long word at a time, through each terminator's long word
            'sdk/runtime/__strcmp.src': 'engine/dc/strcmp.c',
            # njTexMemCopy runs off the file's end into the branch SHC's njTexScalar.c opens with, and GCC's lacks
            'sdk/ninja/njTexMemCopy.src': 'engine/dc/texture_copy.c',
        }
        with checkout({'config/dreamcast.mk': (ROOT / 'config/dreamcast.mk').read_text()}) as root:
            status, output = make(root, '-f', 'config/dreamcast.mk', '--eval=pairs: ; @printf "%s\\n" $(DC_REPLACED)',
                                  'pairs')
        self.assertEqual(status, 0, output)
        replaced = dict(line.split(':') for line in output.splitlines())
        for source, c in required.items():
            self.assertEqual(replaced.get(source), c, f'config/dreamcast.mk: DC_REPLACED must take {source} from {c}')

    def test_stops_on_an_added_c_that_compiles_to_a_sources_object(self):
        with stood_in({'config/dreamcast.mk': 'DC_REPLACED :=\nDC_ADDED := stg13:src/main.c\n'}) as root:
            status, output = make(root, '-n', 'dc', SH_ELF)
        self.assertNotEqual(status, 0, output)
        self.assertRegex(output, r"\Adc\.mk:\d+: \*\*\* build/dc/src/main\.o: two of make dc's rules build it, by "
                                 r"DC_C_OBJ DC_PAIRED_OBJ\.  Stop\.\n\Z")

    def test_stops_on_an_entry_that_names_no_source_or_no_image(self):
        for text, refused in (('DC_REPLACED := src/none.c:engine/b.c\n', 'src/none.c:engine/b.c: an entry of '
                               'DC_REPLACED'), ('DC_ADDED := stg99:engine/b.c\n', 'stg99:engine/b.c: an entry of '
                                                'DC_ADDED'),
                              ('DC_ADDED := %:engine/b.c\n', '%:engine/b.c: an entry of DC_ADDED'),
                              ('DC_ADDED := stg13::engine/b.c\n', 'stg13::engine/b.c: an entry of DC_ADDED'),
                              ('DC_REPLACED := src/main.c::engine/b.c\n', 'src/main.c::engine/b.c: an entry of '
                               'DC_REPLACED')):
            with self.subTest(text), stood_in({'config/dreamcast.mk': text, 'engine/b.c': ''}) as root:
                status, output = make(root, '-n', 'dc', SH_ELF)
                self.assertNotEqual(status, 0, output)
                self.assertIn(refused, output)


# two sources of C and SH4ZAM's library as make dc builds them with GCC, for
# Checkouts: a function, a constant and an initialized datum, one of them
# from a header, and the library's one C source and its assembly, empty
COMPILED = {'src/main.c': ('#include <a.h>\n#include <sh4zam/a.h>\nstatic const char name[] = "main";\n'
                           'const char *main_name(void) { return name; }\nint main_count = A + SHZ_A;\n'),
            'sdk/include/a.h': '#define A 3\n', 'tools/sh4zam/include/sh4zam/a.h': '#define SHZ_A 4\n',
            'modules/shared/a.c': 'int shared_value = 1;\nint shared(void) { return shared_value; }\n',
            'tools/sh4zam/source/sh4/a.c': 'int shz_a(void) { return 1; }\n', 'tools/sh4zam/source/sh4/b.s': ''}
COMPILED_SUMS = ''.join(f'{hashlib.sha256(text.encode()).hexdigest()}  {path}\n'
                        for path, text in {**LIBRARY, **COMPILED}.items() if path.startswith('tools/sh4zam/'))


class Checkouts(unittest.TestCase):
    def test_compiles_again_what_reads_a_header_of_sh4zam_as_gcc_names_it(self):
        # GCC's dependency file for main.o names the header it read from SH4ZAM's -isystem directory, so a change to
        # that header compiles main.o again, and not the source that doesn't read it
        if not (TOOLCHAIN / 'bin/sh-elf-gcc').is_file():
            self.skipTest('no SH-4 GCC at SH_ELF')
        header = 'tools/sh4zam/include/sh4zam/a.h'
        tree = {**COMPILED, 'tools/census.py': (ROOT / 'tools/census.py').read_text(),
                'tools/SHA256SUMS': COMPILED_SUMS, 'tools/sh4zam/fetched.txt': COMPILED_SUMS}
        with stood_in(tree) as root:
            status, output = make(root, 'dc-check', f'SH_ELF={TOOLCHAIN}')
            self.assertEqual(status, 0, output)
            self.assertIn(header, (root / 'build/dc/src/main.d').read_text().split())
            status, output = make(root, '-n', '-W', header, 'dc-check', f'SH_ELF={TOOLCHAIN}')
        self.assertEqual(status, 0, output)
        compiled = {path for path in commands(output) if path.endswith('.o')}
        self.assertIn('build/dc/src/main.o', compiled)
        self.assertNotIn('build/dc/modules/shared/a.o', compiled)

    def test_two_checkouts_of_one_tree_at_two_paths_write_the_same_sums(self):
        # GCC writes each compile's working directory into an object's intermediate code, so the objects differ;
        # their sums, without it, don't
        if not (TOOLCHAIN / 'bin/sh-elf-gcc').is_file():
            self.skipTest('no SH-4 GCC at SH_ELF')
        tree = {**COMPILED, 'tools/census.py': (ROOT / 'tools/census.py').read_text(),
                'tools/SHA256SUMS': COMPILED_SUMS, 'tools/sh4zam/fetched.txt': COMPILED_SUMS}
        sums, objects = [], []
        for _ in range(2):
            with stood_in(tree) as root, tempfile.TemporaryDirectory() as outside:
                prefix = Path(outside) / 'sh-elf'
                prefix.symlink_to(TOOLCHAIN, target_is_directory=True)
                status, output = make(root, 'dc-check', f'SH_ELF={prefix}')
                self.assertEqual(status, 0, output)
                sums.append((root / 'build/dc/check.txt').read_text())
                objects.append((root / 'build/dc/src/main.o').read_bytes())
        self.assertNotEqual(objects[0], objects[1])
        self.assertEqual(sums[0], sums[1])
        self.assertIn('build/dc/src/main.o', sums[0])
        self.assertIn('build/dc/census/stg13.o', sums[0])

    def test_terminal_code_changes_its_sum_without_changing_the_report(self):
        if not (TOOLCHAIN / 'bin/sh-elf-gcc').is_file():
            self.skipTest('no SH-4 GCC at SH_ELF')
        tree = {**COMPILED, 'tools/census.py': (ROOT / 'tools/census.py').read_text(),
                'tools/SHA256SUMS': COMPILED_SUMS, 'tools/sh4zam/fetched.txt': COMPILED_SUMS}
        with stood_in(tree) as root:
            def receipt():
                status, output = make(root, 'dc-check', f'SH_ELF={TOOLCHAIN}')
                self.assertEqual(status, 0, output)
                return sums(root)

            before = receipt()
            stage = 'build/dc/census/stg13.o'
            self.assertEqual(before[stage], hashlib.sha256((root / stage).read_bytes()).hexdigest())
            code = root / 'code.bin'
            copy = TOOLCHAIN / 'bin/sh-elf-objcopy'
            subprocess.run([copy, '--dump-section', f'.text.shared={code}', stage], cwd=root, check=True)
            section = bytearray(code.read_bytes())
            self.assertGreaterEqual(len(section), 2)
            section[0] ^= 1
            code.write_bytes(section)
            subprocess.run([copy, '--update-section', f'.text.shared={code}', stage], cwd=root, check=True)
            after = receipt()
            self.assertEqual(before.keys(), after.keys())
            self.assertEqual([path for path in before if before[path] != after[path]], [stage])


# CHAO, placing one source, with the rules and the script its census reads, and the race, an area of the disc's;
# the archives' check reads both images' symbols
CHAO = {'config/chao/splits.txt': ('file SONIC2/CHAO.PRS\nP 0x0c500000 0x0c500040\n'
                                   'modules/shared/a.c P 0x0c500000 0x0c500040\n'),
        'config/chaostgrace/splits.txt': ('file SONIC2/CHAOSTGRACE.PRS\nP 0x0c9c0000 0x0c9c0040\n'
                                          'disc P 0x0c9c0000 0x0c9c0040\n'),
        'config/chao/symbols.txt': '', 'config/chaostgrace/symbols.txt': '', 'config/chao/resident.ld': '',
        'config/chao/areas.mk': (ROOT / 'config/chao/areas.mk').read_text(), 'sdk/include/ninja.h': '',
        'sdk/include/sg_xpt.h': ''}
ARCHIVES = ('SONIC2/CHAO_MODEL.PRS', 'SONIC2/CHAO_MOTION.PRS')
# build/gdi extract IMAGE DIRECTORY PATH..., which writes each path as IMAGE's name and fails on one that exists
GDI = ('#!/bin/sh\nimage=$2 into=$3\nshift 3\nfor path; do\n'
       '    [ ! -e "$into/$path" ] || { echo "gdi: $into/$path: can\'t write the file: File exists" >&2; exit 2; }\n'
       '    mkdir -p "$(dirname "$into/$path")" && echo "$image" > "$into/$path" || exit 2\ndone\n')


class ChaoArchives(unittest.TestCase):
    def test_checks_the_archives_orig_or_the_disc_gives_and_says_it_skips_them_without(self):
        # orig/'s archives, read in place, or else DISC_FILES's or a .gdi's, taken into build/dc/chao/
        taken = ' '.join(f'build/dc/chao/{archive}' for archive in ARCHIVES)
        for name, files, settings, take, read in (
                ('orig/', {f'orig/{archive}': '' for archive in ARCHIVES}, (), None,
                 ' '.join(f'orig/{archive}' for archive in ARCHIVES)),
                ('DISC_FILES', {}, ('DISC_FILES=the disc',),
                 "cp 'the disc/SONIC2/CHAO_MODEL.PRS' 'the disc/SONIC2/CHAO_MOTION.PRS' build/dc/chao/SONIC2", taken),
                ('a .gdi', {"orig/Tails' disc.gdi": ''}, (),
                 f"build/gdi extract 'orig/Tails'\\'' disc.gdi' build/dc/chao {' '.join(ARCHIVES)}", taken)):
            with self.subTest(name), stood_in({**SOURCES, **CHAO, **files}) as root:
                status, output = make(root, '-n', 'dc', SH_ELF, *settings)
                self.assertEqual(status, 0, output)
                if take:
                    self.assertIn(take, output)
                self.assertIn(f'python3 tools/check_chao_banks.py {read} --prskit build/prskit > '
                              'build/dc/chao/banks.txt', output)
                self.assertNotIn('skipped', output)
        with stood_in({**SOURCES, **CHAO}) as root:
            status, output = make(root, '-n', 'dc', SH_ELF)
        self.assertEqual(status, 0, output)
        self.assertNotIn('check_chao_banks', output)
        self.assertIn('skipped: orig/ lacks SONIC2/CHAO_MODEL.PRS or SONIC2/CHAO_MOTION.PRS, and neither DISC_FILES '
                      'nor one .gdi gives them', output)

    def test_takes_the_archives_again_from_another_disc_and_checks_them_again(self):
        # each copy holds the name of the disc it came from. The check's stand-in prints what the check prints once
        # both archives pass. build/gdi's stand-in, as build/gdi does, fails rather than replace a file, and a newer
        # build/gdi takes the archives again
        discs = {f'{disc}/{archive}': f'{disc}\n' for disc in ('first', 'second') for archive in ARCHIVES}
        stand_ins = {'tools/check_chao_banks.py': "print('checked')\n", 'build/prskit': '', 'build/gdi': GDI}
        checked, done = '  chao   checked\n', f"{Path(MAKE).name}: 'build/dc/chao/banks.txt' is up to date.\n"
        extracted = f'  gdi    two.gdi\n{checked}'
        with stood_in({**SOURCES, **CHAO, **discs, **stand_ins}) as root:
            for setting, output, held in (('DISC_FILES=first', checked, 'first'), ('DISC_FILES=first', done, 'first'),
                                          ('DISC_FILES=second', checked, 'second'),
                                          ('GDI=one.gdi', f'  gdi    one.gdi\n{checked}', 'one.gdi'),
                                          ('GDI=one.gdi', done, 'one.gdi'), ('GDI=two.gdi', extracted, 'two.gdi')):
                self.assertEqual(make(root, 'build/dc/chao/banks.txt', SH_ELF, setting), (0, output))
                self.assertEqual((root / 'build/dc/chao/SONIC2/CHAO_MOTION.PRS').read_text(), f'{held}\n')
            (root / 'build/gdi').touch()
            self.assertEqual(make(root, 'build/dc/chao/banks.txt', SH_ELF, 'GDI=two.gdi'), (0, extracted))
            # an archive replaced in place, and then orig/'s, older than the last check
            (root / 'second/SONIC2/CHAO_MOTION.PRS').write_text('replaced\n')
            self.assertEqual(make(root, 'build/dc/chao/banks.txt', SH_ELF, 'DISC_FILES=second'), (0, checked))
            self.assertEqual((root / 'build/dc/chao/SONIC2/CHAO_MOTION.PRS').read_text(), 'replaced\n')
            for archive in ARCHIVES:
                (root / 'orig' / archive).parent.mkdir(parents=True, exist_ok=True)
                (root / 'orig' / archive).write_text('orig\n')
                os.utime(root / 'orig' / archive, (0, 0))
            self.assertEqual(make(root, 'build/dc/chao/banks.txt', SH_ELF), (0, checked))


class ChaoResident(unittest.TestCase):
    def test_an_edit_to_the_areas_rules_builds_the_banks_the_placed_resident_and_its_archive_again(self):
        # config/chao/areas.mk holds the recipes of all three, and each depends on the file's text but its comment
        # lines: a change to one of its commands reaches each, and the file's date or a comment none
        produced = ('build/dc/census/chao-bank-objects.ld', 'build/dc/census/chao-placed.o',
                    'build/dc/census/chao-members.a')
        linked = replace('config/chao/areas.mk', '-T config/chao/resident.ld -o', '-T config/chao/resident.ld -s -o')
        edits = [('the date', touch('config/chao/areas.mk'), False),
                 ('a comment', append('config/chao/areas.mk', '# a comment\n'), False),
                 ("the placed resident's link", linked, True)]
        for name, edit, runs in edits:
            with self.subTest(name), stood_in({**SOURCES, **CHAO, 'sh-elf/bin/sh-elf-ld': AS}) as root:
                status, output = make(root, *produced, SH_ELF)
                self.assertEqual(status, 0, output)
                settle(root)
                edit(root)
                status, output = make(root, '-n', *produced, SH_ELF)
                self.assertEqual(status, 0, output)
                for command in ('python3 tools/chao_banks.py c build/dc/census/chao-bank-objects.c',
                                'python3 tools/chao_banks.py ld build/dc/census/chao-bank-objects.ld',
                                '-o build/dc/census/chao-placed.o build/dc/census/chao.o',
                                'sh-elf/bin/sh-elf-ar rcsDP build/dc/census/chao-members.a'):
                    self.assertEqual(command in output, runs, output)

    def test_reads_the_areas_rules_record_through_make_4_3s_retained_newline(self):
        # under make 4.3 keep batches the record it reads back changed, and expands to blank lines, which stay out
        # of the record's path in the rules that name it. The record keeps its text, so nothing builds again
        produced = ('build/dc/census/chao-bank-objects.ld', 'build/dc/census/chao-placed.o',
                    'build/dc/census/chao-members.a')
        record = 'build/dc/rules/config/chao/areas.mk.txt'
        args = (*produced, SH_ELF, '--eval=MAKE_VERSION := 4.3')
        with stood_in({**SOURCES, **CHAO, 'sh-elf/bin/sh-elf-ld': AS}) as root:
            status, output = make(root, *args)
            self.assertEqual(status, 0, output)
            retaining(root, record)
            settle(root)
            kept = ((root / record).stat().st_mtime_ns, (root / record).read_bytes())
            status, output = make(root, '-n', *args)
            self.assertEqual(status, 0, output)
            self.assertEqual(output, ''.join(f"{Path(MAKE).name}: '{path}' is up to date.\n" for path in produced))
            self.assertEqual(((root / record).stat().st_mtime_ns, (root / record).read_bytes()), kept)
            self.assertEqual(list(root.glob('build/.stamps.*')), [])

    def test_compiles_the_banks_again_once_their_flags_change_and_on_no_other_edit_to_config_gcc_mk(self):
        # the banks' object's .cmd file holds its flags, as each GCC object's does
        banks = 'build/dc/census/chao-bank-objects.o'
        edits = [('a comment', append('config/gcc.mk', '# a comment\n'), False),
                 ('the warnings', replace('config/gcc.mk', '-Wno-switch ', ''), True)]
        for name, edit, compiles in edits:
            with self.subTest(name), stood_in({**SOURCES, **CHAO, 'sh-elf/bin/sh-elf-ld': AS}) as root:
                status, output = make(root, banks, SH_ELF)
                self.assertEqual(status, 0, output)
                settle(root)
                edit(root)
                status, output = make(root, '-n', banks, SH_ELF)
                self.assertEqual(status, 0, output)
                self.assertEqual(banks in commands(output), compiles, output)


# what make -n dc-images, dc-files and dc-disc need beyond NEEDS:
# config/images.mk, the final links' rules; the main executable's layout,
# which config/1st_read/startup.mk gives in the tree; and the linker
# scripts. The override empties the memory contract's sources, which the
# tree lacks. With or without them, make -n prints the same commands
IMAGES = {'config/images.mk': (ROOT / 'config/images.mk').read_text(),
          'config/dreamcast.mk': NEEDS['config/dreamcast.mk'] + 'area_bound.build/dc/census/1st_read := '
                                 'build/dc/census/1st_read.o\noverride DC_MEMORY_SOURCES :=\n',
          'config/1st_read/image.ld': '', 'config/overlay.ld': ''}


class Mac(unittest.TestCase):
    def test_plans_each_port_goal_as_x86_64_linux_does(self):
        # macOS refuses the matching build alone: make -n plans each port goal on a Mac as on x86-64 Linux, and
        # reaches no stamp or download of SHC's tools
        with stood_in(IMAGES) as root:
            for goal in PORT_GOALS:
                linux = make(root, '-n', goal, SH_ELF)
                self.assertEqual(linux[0], 0, linux[1])
                for mac in MACS:
                    with self.subTest(goal, mac=mac):
                        self.assertEqual(make(root, '-n', goal, SH_ELF, uname=mac), linux)

    def test_names_make_dc_check_where_a_port_goal_lacks_the_disc(self):
        # stg13's data.txt takes a layout from the disc, so make dc needs orig/ and stops, and names the goal that
        # builds the port without the disc, on x86-64 Linux as on a Mac
        files = {**SOURCES, 'config/stg13/symbols.txt': '0x8c500200 menu_cells\n',
                 'config/stg13/data.txt': '0x8c500200 layout menu#cells\n',
                 'layouts/menu.txt': 'menu_cells texanims 1\n'}
        with stood_in(files) as root:
            append('config/stg13/splits.txt', 'D 0x8c500200 0x8c500214\ndisc D 0x8c500200 0x8c500214\n')(root)
            for uname in (LINUX, *MACS):
                with self.subTest(uname):
                    status, output = make(root, '-n', 'dc', SH_ELF, uname=uname)
                    self.assertNotEqual(status, 0, output)
                    self.assertRegex(output, r"\n  Without the disc, make dc-check builds and sums the port's "
                                             r'objects\.\nMakefile:\d+: \*\*\* no disc in orig/\.  Stop\.\n\Z')
            self.assertEqual(make(root, '-n', 'dc-check', SH_ELF, uname=MACS[0])[0], 0)


class Disc(unittest.TestCase):
    def test_builds_the_disc_of_the_release_region_names_from_a_gdi_or_an_extraction(self):
        eu_link = bytes([2]) * 64
        eu_program = bytes([2]) * 64
        files = {**IMAGES, **RELEASES,
                 'config/regions.txt': (RELEASES['config/regions.txt']
                                        + f'eu  2  EU  MK-51117-50  {hashlib.sha256(eu_link).hexdigest()}\n'),
                 'config/eu-disc.sha256': f'{hashlib.sha256(eu_program).hexdigest()}  1ST_READ.BIN\n',
                 'SHA256SUMS': f'{"0" * 64}  build/link/1st_read/src/main.bin\n{"0" * 64}  orig/1ST_READ.BIN\n'}
        builders = (((), "tools/disc.py build/dc/manifest.txt 'orig'"),
                    (('DISC_FILES=files',), "tools/dc_extracted.py build/dc/manifest.txt 'files'"))
        with stood_in(files) as root:
            for given, region in (((), ''), (('REGION=jp',), ''), (('REGION=us',), ' --region us'),
                                  (('REGION=eu',), ' --region eu')):
                for source, builder in builders:
                    with self.subTest(given=given, source=source):
                        status, output = make(root, '-n', 'dc-disc', SH_ELF, *given, *source)
                        self.assertEqual(status, 0, output)
                        self.assertIn(f'python3 {builder} build/dc/disc{region}\n', output)
            (root / 'config/us-disc.sha256').unlink()
            status, output = make(root, '-n', 'dc-disc', SH_ELF, 'REGION=us', 'DISC_FILES=files')
            self.assertNotEqual(status, 0, output)
            self.assertIn('config/us-disc.sha256', output)


class Matching(unittest.TestCase):
    def test_reads_no_dc_mk_for_a_goal_of_the_matching_build(self):
        broken = {'dc.mk': '$(error dc.mk read)\n', 'config/gcc.mk': '$(error gcc.mk read)\n'}
        with stood_in(broken) as root:
            for goal in ('check', 'help', 'test'):
                with self.subTest(goal=goal):
                    status, output = make(root, '-n', goal)
                    self.assertNotIn('.mk read', output)
            status, output = make(root, '-n', 'dc', SH_ELF)
        self.assertNotEqual(status, 0, output)
        self.assertIn('dc.mk read', output)


def unknown_gcc_pragmas(source):
    # GCC applies pack and GCC diagnostic, and ignores inline and section. split.py removes inline_asm, so one that
    # reaches GCC is one the split left, or one in a header, which no split reads
    known = ('pack', 'GCC', 'inline', 'section')
    unknown = [(line, match[1]) for line, text in enumerate(source.split('\n'))
               if (match := re.match(r'^\s*#\s*pragma\s+(\w+)', text)) and match[1] not in known]
    if not unknown:
        return []
    # A pragma in a matching-only group cannot reach GCC. Treat an unresolved conditional as reachable.
    compiled = split.compiled(source)
    return [pragma for line, pragma in unknown if compiled[line] is not False]


def gcc_pragmas(path):
    source = path.read_text('latin-1')
    # Follow make's INLINE selection for C files. Check the text that reaches
    # GCC so an unconsumed raw block still fails just like an unknown pragma.
    if path.suffix == '.c' and re.search(r'^#pragma (inline_asm|asm)', source, re.M):
        c, _ = split.split(str(path), source, 'inline.s')
        source = '\n'.join(c)
    return unknown_gcc_pragmas(source)


class Pragmas(unittest.TestCase):
    def test_only_a_proven_matching_guard_can_hide_an_unknown_pragma(self):
        guarded = '#ifdef NONMATCHING\n#pragma vendor_a\n#else\n#pragma asm\n#pragma endasm\n#endif\n'
        self.assertEqual(unknown_gcc_pragmas(guarded + '#if VARIANT\n#pragma vendor_b\n#endif\n#pragma asm\n'
                                                       '#pragma inline_asm(twice)\n'),
                         ['vendor_a', 'vendor_b', 'asm', 'inline_asm'])

    def test_gcc_reads_no_pragma_but_those_it_knows_may_ignore_or_the_split_takes_away(self):
        found = [f'{path.relative_to(ROOT)}: #pragma {pragma}'
                 for top in ('src', 'sdk', 'modules', 'engine') for path in sorted((ROOT / top).rglob('*.[ch]'))
                 for pragma in gcc_pragmas(path)]
        self.assertEqual(found, [])


if __name__ == '__main__':
    unittest.main()
