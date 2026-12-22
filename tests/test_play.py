"""Change acts with a placement held, then look at what the restart would read. The same build runs a player up into a
wide box."""
import os
import re
import shlex
import subprocess
import unittest

from support import ROOT, tree


class Play(unittest.TestCase):
    def test_a_held_placement_keeps_its_entry_at_either_place(self):
        # The releases after Japan's compact in their own way.
        self.run_c('tests/object/placement.c')

    def test_a_wide_box_keeps_a_rising_player_under_it(self):
        # The shapes' debug drawing alone reads the disc's tables.
        source = (ROOT / 'src/collision/collision.c').read_text()
        self.run_c('tests/collision/roof.c', *re.findall(r'#include "(collision/collision/\w+\.inc)"', source))

    def run_c(self, source, *tables):
        # What these don't call stays unresolved: the object lists, say, need the disc.
        with tree({table: '' for table in tables}) as root:
            program = root / 'program'
            cc = shlex.split(os.environ.get('CC', 'cc'))
            build = subprocess.run(
                [*cc, '-std=gnu17', '-O1', '-w', '-DNONMATCHING', '-DREGION=2', '-UNDEBUG',
                 '-Isrc', '-Imodules', '-I' + str(root), '-idirafter', 'sdk/include', '-no-pie',
                 '-Wl,--unresolved-symbols=ignore-all', source, '-lm', '-o', program],
                cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            self.assertEqual(build.returncode, 0, build.stdout[-2000:])
            run = subprocess.run([program], capture_output=True, text=True, timeout=10)
            self.assertEqual(run.returncode, 0, run.stderr)
