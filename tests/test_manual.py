"""The guide on the Vita's LiveArea page: the pages kept in the tree, and that each vpk takes them all."""
import importlib
import re
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'engine/tools'), str(ROOT / 'tools/maker'), str(ROOT / 'tools')]
PAGES = ROOT / 'engine/vita/manual'

try:
    from PIL import Image, ImageChops
except ImportError:  # the tool needs Pillow; without it there is nothing to test
    Image = None


@unittest.skipIf(Image is None, 'Pillow is not installed')
class Manual(unittest.TestCase):
    def test_the_pages_are_numbered_from_one_with_no_gap(self):
        names = sorted(p.name for p in PAGES.iterdir())
        self.assertEqual(names, [f'{n:03d}.png' for n in range(1, 9)])

    def test_each_page_is_a_whole_screen_as_an_8_bit_palette_png(self):
        for path in PAGES.iterdir():
            with Image.open(path) as im:
                self.assertEqual((im.format, im.mode, im.size), ('PNG', 'P', (960, 544)), path.name)

    def test_nothing_is_drawn_where_the_vita_puts_its_bar(self):
        for path in PAGES.iterdir():
            with Image.open(path) as im:
                low = im.convert('RGB').crop((0, 484, 960, 544))
            self.assertEqual(low.getcolors(), [(960 * 60, (13, 27, 62))], path.name)

    def test_the_pages_are_the_ones_the_tool_draws(self):
        manual = importlib.import_module('manual')
        try:
            manual.font_file('Regular')
        except (SystemExit, OSError, subprocess.CalledProcessError):
            self.skipTest('Open Sans is not installed')
        with tempfile.TemporaryDirectory() as out:
            manual.make(out)
            for path in PAGES.iterdir():
                with Image.open(path) as kept, Image.open(Path(out) / path.name) as drawn:
                    most = max(high for _, high in
                               ImageChops.difference(kept.convert('RGB'), drawn.convert('RGB')).getextrema())
                self.assertLess(most, 64, f'{path.name}: run engine/tools/manual.py')

    def test_the_text_names_what_the_game_shows(self):
        text = (ROOT / 'engine/tools/manual.py').read_text()
        shown = ''.join((ROOT / 'engine/sa1' / name).read_text() for name in ('panel.c', 'saves.c', 'controls.c'))
        for name in ('Display', 'Graphics', 'Controls', 'Saves', 'Aspect ratio', 'Frame rate', 'Screen filter',
                     'Reset to default', 'Back up now', 'Jump', 'Action', 'Grab, zoom', 'Camera left', 'Camera right'):
            self.assertIn(f"'{name}'", text)
            self.assertIn(f'"{name}"', shown)

    def test_the_maker_packs_every_page(self):
        maker = importlib.import_module('maker')
        with tempfile.TemporaryDirectory() as folder:
            vpk = Path(folder) / 'a.vpk'
            with zipfile.ZipFile(vpk, 'w') as z:
                maker.add_manual(z)
            with zipfile.ZipFile(vpk) as z:
                self.assertEqual(z.namelist(), [f'sce_sys/manual/{n:03d}.png' for n in range(1, 9)])

    def test_the_native_build_packs_the_folder(self):
        rules = (ROOT / 'engine/mk/native.mk').read_text()
        self.assertRegex(rules, r'NATIVE_MANUAL_FILES *= .*engine/vita/manual/\*\.png')
        self.assertTrue(re.search(r'vita-pack-vpk .*\$\(NATIVE_MANUAL_FILES\)', rules))


if __name__ == '__main__':
    unittest.main()
