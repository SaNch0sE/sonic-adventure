"""Knuckles' full charge let go by a jump, src/player/knuckles.c, under a game of the test's own."""
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from support import REGION_CPP

# engine/engine.mk's flags for build/engine/tests/knuckles_heat, less -g and the dependency file it writes
FLAGS = ['-std=gnu17', '-Wall', '-Wextra', '-Werror', '-DNONMATCHING', *REGION_CPP, '-ffunction-sections',
         '-fdata-sections', '-include', 'engine/native/prelude.h', '-Iengine/include', '-Isrc', '-Imodules', '-I.',
         '-idirafter', 'sdk/include']


class KnucklesHeat(unittest.TestCase):
    @unittest.skipUnless(shutil.which('clang'), 'the test compiles with clang, as the native slice does')
    def test_a_jump_that_lets_go_the_charge_uncurls_him(self):
        root = Path(__file__).resolve().parents[1]
        source = (root / 'src/player/knuckles.c').read_text()
        with tempfile.TemporaryDirectory() as directory:
            for name in re.findall(r'#include "(player/knuckles/\w+\.inc)"', source):
                stub = Path(directory) / name
                stub.parent.mkdir(parents=True, exist_ok=True)
                stub.write_text('#define VALUE_1 0\n' if name.endswith('/values.inc') else '0\n')
            binary = Path(directory) / 'knuckles_heat'
            subprocess.run(['clang', *FLAGS, f'-I{directory}', 'engine/tests/knuckles_heat.c', '-o', binary,
                            '-Wl,--gc-sections'], cwd=root, check=True)
            subprocess.run([binary], check=True)
