"""The native slice in each release config/regions.txt lists: marks.py's copy of the game's C, whose texts differ between
them, and the images native.mk finds by a region's tables or its parent's."""

import os
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import regions
from support import MAKE, ROOT, cwd

MARKS = ROOT / 'engine/tools/marks.py'
LATER = ('us', 'eu')


def copied(region, dest):
    return subprocess.run([sys.executable, '-B', str(MARKS), 'tree', dest], cwd=ROOT, text=True, capture_output=True,
                          env={**os.environ, 'REGION': region})


class Tree(unittest.TestCase):
    def test_writes_each_regions_copy(self):
        for region in ('jp', *LATER):
            with self.subTest(region=region), tempfile.TemporaryDirectory() as at:
                done = copied(region, at)
                self.assertEqual((done.returncode, done.stderr), (0, ''))

    def test_hooks_the_later_releases_own_lines(self):
        for region in LATER:
            with self.subTest(region=region), tempfile.TemporaryDirectory() as at:
                self.assertEqual(copied(region, at).returncode, 0)
                read = {name: (Path(at) / name).read_text() for name in (
                    'src/stage/stage.c', 'src/collision/world.c', 'src/sound/sound.c')}
                # the host hears of every step, the 50 Hz display's extra step among them
                self.assertEqual(len(re.findall(r'stage_run_step\(\);\n\s*native_hook_stage_step\(\);',
                                                read['src/stage/stage.c'])), 2)
                # the land goes only where the act changes: past the test of a stage in play
                self.assertRegex(read['src/collision/world.c'],
                                 r'if \(stage_playing\(\)\) \{\n\s*native_land_released\(\);')
                for name in ('set_volume', 'set_pan', 'set_pitch', 'mute', 'unmute'):
                    self.assertIn(f'int native_real_sound_{name}(', read['src/sound/sound.c'])


PLAY = ROOT / 'build/engine/native/play'


@unittest.skipUnless(PLAY.exists() and (ROOT / 'orig/SONICAD').is_dir(), "needs make pc's play for eu, and its disc")
class Boot(unittest.TestCase):
    def test_shows_the_notice_without_a_card(self):
        done = subprocess.run([str(PLAY), 'orig', '900'], cwd=ROOT, text=True, capture_output=True, timeout=120)
        self.assertEqual(done.returncode, 0, done.stderr[-400:])
        self.assertNotIn('signal', done.stderr)


class Rows(unittest.TestCase):
    def test_takes_a_row_in_the_releases_it_names(self):
        sys.path.insert(0, str(ROOT / 'engine/tools'))
        import stubs
        text = ('a function * both\nb function *:japan first\nc function linux:later then\n'
                'b zeros *:later a name may have a row on each side\n')
        with tempfile.TemporaryDirectory() as at:
            table = Path(at) / 'stubs.txt'
            table.write_text(text)
            for later, names in ((False, {'a': 'function', 'b': 'function'}),
                                 (True, {'a': 'function', 'b': 'zeros', 'c': 'function'})):
                with mock.patch.object(stubs, 'LATER', later, create=True):
                    self.assertEqual({n: r.kind for n, r in stubs.rows(table, 'linux').items()}, names)
            for bad in ('a function *:europe x\n', 'a function * x\na function *:later y\n'):
                table.write_text(bad)
                with self.assertRaises(SystemExit):
                    stubs.rows(table, 'linux')


class Programs(unittest.TestCase):
    def test_links_every_image_of_the_chain(self):
        with cwd(ROOT):
            for region in ('jp', *LATER):
                names = {p.parent.name for up in regions.chain(region) for p in Path('config', up).glob('*/splits.txt')}
                names -= {'1st_read', 'advertise', 'movie', 'loader'}
                done = subprocess.run([MAKE, '--no-print-directory', '-f', '-', 'shown'], text=True, capture_output=True,
                                      env={**os.environ, 'REGION': region}, input=PROBE)
                with self.subTest(region=region):
                    self.assertEqual(done.returncode, 0, done.stderr)
                    self.assertEqual(set(done.stdout.split()), names)


# native.mk's two assignments alone, with the Makefile's chain of regions
PROBE = '''REGION ?= jp
CONFIG := config/$(REGION)
CHAIN := $(shell python3 tools/regions.py --chain)
image_dir = $(firstword $(wildcard $(patsubst %,config/%/$1,$(CHAIN))) $(CONFIG)/$1)
$(eval $(shell sed -n '/^NATIVE_PROGRAMS :=/,/[^\\\\]$$/p' engine/mk/native.mk | tr -d '\\\\\\n'))
shown: ; @echo $(NATIVE_PROGRAMS)
'''

if __name__ == '__main__':
    unittest.main()
