"""The list of E-102's targets, src/object/target.c, under a game of the test's own."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from support import REGION_CPP

# engine/engine.mk's flags for build/engine/tests/targets, less -g and the dependency file it writes
FLAGS = ['-std=gnu17', '-Wall', '-Wextra', '-Werror', '-DNONMATCHING', *REGION_CPP, '-ffunction-sections',
         '-fdata-sections', '-include', 'engine/native/prelude.h', '-Iengine/include', '-Isrc', '-Imodules', '-I.',
         '-idirafter', 'sdk/include']


class Targets(unittest.TestCase):
    @unittest.skipUnless(shutil.which('clang'), 'the test compiles with clang, as the native slice does')
    def test_an_act_counts_every_target_it_places(self):
        root = Path(__file__).resolve().parents[1]
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'targets'
            subprocess.run(['clang', *FLAGS, 'engine/tests/targets.c', '-o', binary, '-Wl,--gc-sections',
                            '-Wl,--unresolved-symbols=ignore-all'], cwd=root, check=True)
            subprocess.run([binary], check=True)
