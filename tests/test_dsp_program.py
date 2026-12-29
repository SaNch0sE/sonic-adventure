import random
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'engine/tools'))

import dsp_program  # noqa: E402

CXX = shutil.which('g++') or shutil.which('c++')
SAMPLES = 3000
# the mixer's DSP on the image it is given, fed a sample of noise in each of its inputs. it prints what it puts out
DRIVER = '''
#include "dsp.h"
#include <stdio.h>
static pc::Dsp dsp;
static unsigned char image[0xc00];
int main(int, char **argv)
{
    FILE *f = fopen(argv[1], "rb");
    unsigned seed = 1;
    if (!f || fread(image, 1, sizeof image, f) != sizeof image)
        return 1;
    dsp.load(image, pc::Dsp::RING_LEAST);
    for (int t = 0; t < %d; t++) {
        int32_t out[16];
        for (int i = 0; i < 16; i++) {
            seed = seed * 1103515245U + 12345U;
            dsp.send(i, static_cast<int16_t>(seed >> 16) >> (t / 64 %% 12));
        }
        if (t == 1500)
            dsp.set_coefficient(5, -0x5ff8);
        dsp.run(out);
        for (int32_t each : out)
            printf("%%d ", each);
        puts("");
    }
}
''' % SAMPLES


def image(seed):
    """A program of 128 steps whose every field is random, with its coefficients and addresses."""
    r = random.Random(seed)
    words = [r.randrange(-4096, 4096) * 8 & 0xffff for _ in range(128)]
    words += [r.randrange(0x10000) for _ in range(64)] + [0] * 64
    for _ in range(128):
        # a step in three has none of the writes, so that what a step leaves is read later on, and not at once
        quiet = r.randrange(3) == 0
        words += [r.randrange(0x10000) & (0xfe00 if quiet else 0xffff), r.randrange(0x10000),
                  r.randrange(0x10000) & (0x0fb7 if quiet else 0xffff), r.randrange(0x10000)]
    return struct.pack('<768I', *words)


def bank(program):
    """A multi unit of one SFPB bank that holds the program's image."""
    at = 0x40
    head = b'SFPB' + struct.pack('<4I', 1, at + len(program), 1, 0x14) + bytes(0x24) + struct.pack('<I', at)
    data = head.ljust(at, b'\0') + program
    unit = b'SMLT' + struct.pack('<2I', 1, 1)
    record = bytes(16) + struct.pack('<2I', 0x40, len(data))
    return (unit.ljust(0x20, b'\0') + record).ljust(0x40, b'\0') + data


@unittest.skipUnless(CXX, 'no C++ compiler')
class DspProgram(unittest.TestCase):
    def built(self, folder, name, *flags):
        """The driver with engine/pc/dsp.cpp, built with flags."""
        out = folder / name
        subprocess.run([CXX, '-std=gnu++17', '-O1', *flags, '-I', ROOT / 'engine/pc', '-I', ROOT / 'engine/include',
                        '-o', out, folder / 'driver.cpp', ROOT / 'engine/pc/dsp.cpp'], check=True)
        return out

    def test_the_code_does_what_the_steps_do(self):
        """The C++ made from a program puts out what the interpreter does, for programs that use every field."""
        with tempfile.TemporaryDirectory() as name:
            folder = Path(name)
            (folder / 'driver.cpp').write_text(DRIVER)
            interpreter = self.built(folder, 'interpreter')
            for seed in range(6):
                with self.subTest(seed=seed):
                    program = image(seed)
                    (folder / 'image').write_bytes(program)
                    (folder / 'bank.mlt').write_bytes(bank(program))
                    dsp_program.main(folder / 'program.inc', [folder / 'bank.mlt'])
                    code = self.built(folder, 'code', f'-DPC_DSP_PROGRAM="{folder}/program.inc"')
                    heard = [subprocess.run([each, folder / 'image'], check=True, capture_output=True).stdout
                             for each in (interpreter, code)]
                    self.assertEqual(heard[0].count(b'\n'), SAMPLES)
                    self.assertGreater(len(set(heard[0].split())), 1000)
                    self.assertEqual(*heard)


if __name__ == '__main__':
    unittest.main()
