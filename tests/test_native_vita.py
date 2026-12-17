"""The slice as NATIVE_HOST=vita builds it: what marks.py and vita.py write for the Vita, and what clang makes of it."""
import importlib
import os
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'tools'), str(ROOT / 'engine/tools')]
ARCH = ['--target=armv7a-none-eabihf', '-mcpu=cortex-a9', '-mfpu=neon', '-mfloat-abi=hard', '-mthumb', '-O2']
STRICT = ['-Xclang', '-fexperimental-strict-floating-point', '-frounding-math', '-ffp-contract=off']


class Addresses(unittest.TestCase):
    """the console's hardware, whose place on the Vita is a window past main RAM"""

    @classmethod
    def setUpClass(cls):
        cls.vita = importlib.import_module('vita')

    def test_store_queue_keeps_a_list_s_offset(self):
        got = self.vita.hardware('sq = (Uint32 *)(((Uint32)sq & 0x03ffffff) | 0xe0000000);')
        self.assertEqual(got, 'sq = (Uint32 *)(((Uint32)sq & 0x003fffff) | 0x8d000000);')
        got = self.vita.hardware('text_sq = (Uint8 *)(0xe0000000 | (text_list_ptr & 0x03ffffff));')
        self.assertEqual(got, 'text_sq = (Uint8 *)(0x8d000000 | (text_list_ptr & 0x003fffff));')

    def test_registers(self):
        self.assertEqual(self.vita.hardware('(*(Uint32 *)0xff00003c) = area;'), '(*(Uint32 *)0x8d40003c) = area;')
        self.assertEqual(self.vita.hardware('(*(volatile Uint32 *)0xffd80018)'), '(*(volatile Uint32 *)0x8d400118)')
        self.assertEqual(self.vita.hardware('(*(volatile Uint32 *)0xa05f810c)'), '(*(volatile Uint32 *)0x8d41810c)')

    def test_instruction_cache_call(self):
        got = self.vita.hardware('((void (*)(void))(0xa0000000 | (Uint32)syCacheICI_P2_))();')
        self.assertEqual(got, '((void (*)(void))((Uint32)syCacheICI_P2_))();')

    def test_a_value_like_an_address_stays(self):
        for text in ('attr = 0xe0000000;', 'x = 0xa05f0000;', 'mask = y & 0x03ffffff;', 'z = 0xff00003c;'):
            self.assertEqual(self.vita.hardware(text), text)


class Conversions(unittest.TestCase):
    """the strict mode keeps the game's rounding, and an integer becomes a float in one instruction"""

    def assembled(self, source):
        with tempfile.TemporaryDirectory() as at:
            c, ll = Path(at, 'a.c'), Path(at, 'a.ll')
            c.write_text(source)
            subprocess.run(['clang', *ARCH, *STRICT, '-S', '-emit-llvm', '-Xclang', '-disable-llvm-passes', '-o', ll, c],
                           check=True)
            subprocess.run([sys.executable, ROOT / 'engine/tools/vita.py', 'convert', ll], check=True)
            return subprocess.run(['clang', *ARCH, *STRICT, '-S', '-o', '-', ll], check=True, capture_output=True,
                                  text=True).stdout

    def test_no_quotient_is_folded(self):
        self.assertIn('vdiv.f32', self.assembled('float f(void) { float a = 1.0f, b = 3.0f; return a / b; }'))

    def test_integers_convert_in_one_instruction(self):
        for kind, op in (('int', 's32'), ('unsigned', 'u32'), ('short', 's32'), ('unsigned short', 'u32'),
                         ('signed char', 's32'), ('unsigned char', 'u32')):
            text = self.assembled(f'float f({kind} *a) {{ return (float)*a; }}')
            with self.subTest(kind):
                self.assertRegex(text, rf'vcvt\.f32\.(s32|{op})')
                self.assertNotIn('f64', re.sub(r'^\s*[.@].*$', '', text, flags=re.M))


if __name__ == '__main__':
    unittest.main()
