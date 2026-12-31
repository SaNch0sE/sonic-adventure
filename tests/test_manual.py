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
import translations  # noqa: E402

PAGES = ROOT / 'engine/vita/manual'
EACH = [PAGES / folder / f'{n:03d}.png' for folder, _ in translations.folders(translations.load()) for n in range(1, 10)]
NAMES = [f'sce_sys/manual/{path.relative_to(PAGES).as_posix()}' for path in EACH]

try:
    from PIL import Image, ImageChops
except ImportError:  # the tool needs Pillow; without it there is nothing to test
    Image = None


@unittest.skipIf(Image is None, 'Pillow is not installed')
class Manual(unittest.TestCase):
    def test_the_pages_are_numbered_from_one_with_no_gap(self):
        self.assertEqual(sorted(p for p in PAGES.rglob('*') if p.is_file()), sorted(EACH))

    def test_each_page_is_a_whole_screen_as_an_8_bit_palette_png(self):
        for path in EACH:
            with Image.open(path) as im:
                self.assertEqual((im.format, im.mode, im.size), ('PNG', 'P', (960, 544)), path.name)

    def test_nothing_is_drawn_where_the_vita_puts_its_bar(self):
        for path in EACH:
            with Image.open(path) as im:
                low = im.convert('RGB').crop((0, 484, 960, 544))
            self.assertEqual(low.getcolors(), [(960 * 60, (13, 27, 62))], path.name)

    def test_the_pages_are_the_ones_the_tool_draws(self):
        manual = importlib.import_module('manual')
        try:
            manual.font_file('Regular')
            manual.font_file('Regular', 'Noto Sans CJK JP')
        except (SystemExit, OSError, subprocess.CalledProcessError):
            self.skipTest('Open Sans or Noto Sans CJK JP is not installed')
        with tempfile.TemporaryDirectory() as out:
            manual.make(out)
            for path in EACH:
                with Image.open(path) as kept, Image.open(Path(out) / path.relative_to(PAGES)) as drawn:
                    most = max(high for _, high in
                               ImageChops.difference(kept.convert('RGB'), drawn.convert('RGB')).getextrema())
                self.assertLess(most, 64, f'{path.relative_to(PAGES)}: run engine/tools/translations.py')

    def test_the_text_names_what_the_game_shows(self):
        """each guide calls the panel's things what the menus do in its language, or in English where those are"""
        for code, language in translations.load().items():
            menus, words = language['menus'], language['guide']
            if not words or code == 'ja':
                continue
            def named(*english):
                return [menus.get(name) or name for name in english]
            with self.subTest(code):
                self.assertEqual([words['settings']], named('Settings'))
                self.assertEqual([name for name, _ in words['tabs']], named('Display', 'Graphics', 'Controls', 'VMU', 'DLC', 'Saves'))
                self.assertEqual([part[0] for part in words['picture']], named('Aspect ratio', 'Frame rate', 'Screen filter'))
                self.assertEqual([words[name] for name in ('jump', 'action', 'grab', 'camera left', 'camera right')],
                                 named('Jump', 'Action', 'Grab, zoom', 'Camera left', 'Camera right'))
                self.assertEqual([row[0] for row in words['changing'][2:]] + [words['list'][0][0]],
                                 named('Camera', 'Reset to default', 'Back up now'))
                self.assertIn(named('Before switching')[0], words['saves'][3])

    def test_the_japanese_guide_has_the_menus_english_names(self):
        japanese = str(translations.load()['ja']['guide'])
        for name in ('Settings', 'Display', 'Graphics', 'Controls', 'Saves', 'Aspect ratio', 'Frame rate', 'Screen filter',
                     'Reset to default', 'Back up now', 'Before switching'):
            self.assertIn(name, japanese)

    def test_the_maker_packs_every_page(self):
        maker = importlib.import_module('maker')
        with tempfile.TemporaryDirectory() as folder:
            vpk = Path(folder) / 'a.vpk'
            with zipfile.ZipFile(vpk, 'w') as z:
                maker.add_manual(z)
            with zipfile.ZipFile(vpk) as z:
                self.assertEqual(sorted(z.namelist()), sorted(NAMES))

    def test_the_maker_and_the_native_build_pack_the_vmu_s_skins(self):
        maker = importlib.import_module('maker')
        with tempfile.TemporaryDirectory() as folder:
            vpk = Path(folder) / 'a.vpk'
            with zipfile.ZipFile(vpk, 'w') as z:
                maker.add_skins(z)
            with zipfile.ZipFile(vpk) as z:
                names = sorted(z.namelist())
        self.assertEqual(names, sorted(f'skins/{p.name}' for p in (ROOT / 'engine/vmu/skins').glob('*.skin')))
        self.assertIn('skins/vmu.skin', names)
        self.assertRegex((ROOT / 'engine/mk/native.mk').read_text(), r'vita-pack-vpk .*\$\(NATIVE_SKINS_FILES\)')

    def test_the_native_build_packs_the_folder(self):
        rules = (ROOT / 'engine/mk/native.mk').read_text()
        self.assertRegex(rules, r'NATIVE_MANUAL *= .*engine/vita/manual/\*\.png engine/vita/manual/\*/\*\.png')
        self.assertRegex(rules, r'NATIVE_MANUAL_FILES *= .*\$\(NATIVE_MANUAL\)')
        self.assertTrue(re.search(r'vita-pack-vpk .*\$\(NATIVE_MANUAL_FILES\)', rules))


if __name__ == '__main__':
    unittest.main()
