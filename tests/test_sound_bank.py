"""A sound bank the disc lacks, src/sound/sound.c, under a disc of the test's own."""
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from support import REGION_CPP

# engine/engine.mk's flags for build/engine/tests/sound_bank, less -g and the dependency file it writes
FLAGS = ['-std=gnu17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-Wno-unused-parameter',
         '-Wno-pointer-to-int-cast', '-DNONMATCHING', *REGION_CPP, '-ffunction-sections', '-fdata-sections', '-include',
         'engine/native/prelude.h', '-Iengine/include', '-Isrc', '-Imodules', '-I.', '-idirafter', 'sdk/include']


class SoundBank(unittest.TestCase):
    @unittest.skipUnless(shutil.which('clang'), 'the test compiles with clang, as the native slice does')
    def test_a_missing_bank_is_left_out(self):
        root = Path(__file__).resolve().parents[1]
        source = (root / 'src/sound/sound.c').read_text()
        with tempfile.TemporaryDirectory() as directory:
            table = Path(directory) / 'sound/sound/text.inc'
            table.parent.mkdir(parents=True)
            table.write_text(''.join(f'#define {name} ""\n' for name in
                                     sorted(set(re.findall(r'\bTEXT_\d+\b(?!_)', source)))))
            binary = Path(directory) / 'sound_bank'
            subprocess.run(['clang', *FLAGS, f'-I{directory}', 'engine/tests/sound_bank.c', '-o', binary,
                            '-Wl,--gc-sections'], cwd=root, check=True)
            subprocess.run([binary], check=True)
