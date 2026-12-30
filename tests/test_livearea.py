"""livearea.py: the Vita home screen's pictures, made from a disc's own homepage art. The tests make stand-ins for the
disc's pictures, so no game art is in the tree."""
import importlib
import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'engine/tools')]

try:
    from PIL import Image
except ImportError:  # the tool needs Pillow; without it there is nothing to test
    Image = None

HEROES = ('SONIC', 'TAILS', 'KNUCKLES', 'AMY', 'BIG', 'E102')


def figure(path, size, colour):
    """a GIF like the disc's character art: a figure on a transparent field, with a transparent margin"""
    w, h = size
    im = Image.new('P', size, 0)
    im.putpalette([0, 0, 0] + list(colour) + [0, 0, 0] * 254)
    im.paste(1, (4, 4, w - 4, h - 4))
    im.save(path, transparency=0)


def packed(data):
    """data, whole eights of bytes, as a PRS file of literals alone"""
    return b''.join(b'\xff' + data[i:i + 8] for i in range(0, len(data), 8)) + b'\x02\0\0'


def cards():
    """the save screen's textures: another one, then a white card, 60x100, in the middle of a clear field"""
    texels = bytearray(128 * 256 * 2)
    for y in range(78, 178):
        for x in range(34, 94):
            struct.pack_into('<H', texels, 2 * (y * 128 + x), 0xffff)
    chunk = b''.join(b'PVRT' + struct.pack('<IBBxxHH', 8 + len(t), 2, 9, w, h) + t
                     for w, h, t in ((8, 8, bytes(128)), (128, 256, bytes(texels))))
    return packed(b'PVMH' + bytes(28) + chunk)


def disc(folder):
    """a folder as the disc's: the water, the logo and the six heroes"""
    Image.new('RGB', (640, 480), (20, 90, 230)).save(folder / 'SP_BG_E.JPG')
    figure(folder / 'ICO_ADV.GIF', (256, 120), (230, 120, 40))
    for i, name in enumerate(HEROES):
        figure(folder / f'{name}.GIF', (300 + 10 * i, 360), (200, 40 * i, 60))
    (folder / 'AVA_VMSSEL.PRS').write_bytes(cards())


@unittest.skipIf(Image is None, 'Pillow is not installed')
class Pictures(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.livearea = importlib.import_module('livearea')

    def make(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        source, out = Path(temp.name) / 'disc', Path(temp.name) / 'out'
        source.mkdir()
        disc(source)
        self.livearea.make(source, out)
        return out

    def test_each_picture_takes_the_vita_s_size_as_an_8_bit_palette_png(self):
        out = self.make()
        for name, size in (('icon0.png', (128, 128)), ('bg0.png', (840, 500)), ('startup.png', (280, 158))):
            with Image.open(out / name) as im:
                self.assertEqual((im.format, im.mode, im.size), ('PNG', 'P', size), name)

    def test_the_template_names_the_background_and_the_start_button(self):
        text = (self.make() / 'template.xml').read_text()
        self.assertIn('<livearea-background><image>bg0.png</image></livearea-background>', text)
        self.assertIn('<startup-image>startup.png</startup-image>', text)

    def test_the_heroes_stand_along_the_bottom_and_the_water_fills_the_top(self):
        with Image.open(self.make() / 'bg0.png') as im:
            rgb = im.convert('RGB')
        top, bottom = rgb.getpixel((420, 20)), [rgb.getpixel((x, 470)) for x in range(20, 820, 40)]
        self.assertGreater(top[2], top[0] + 100, 'the top is blue water')
        self.assertTrue(all(p[0] >= 150 for p in bottom), f'a hero stands at each place along the bottom: {bottom}')

    def test_the_start_button_holds_the_logo_on_the_water(self):
        with Image.open(self.make() / 'startup.png') as im:
            rgb = im.convert('RGB')
        self.assertGreater(rgb.getpixel((140, 79))[0], 200, 'the logo is in the middle')
        corner = rgb.getpixel((2, 2))
        self.assertGreater(corner[2], corner[0] + 100, 'the water is at the corner')

    def test_the_memory_card_is_a_button_without_its_clear_field(self):
        out = self.make()
        with Image.open(out / 'vmu.png') as im:
            self.assertEqual((im.format, im.mode, im.size), ('PNG', 'P', (60, 100)))
            self.assertEqual(im.convert('RGBA').getpixel((30, 50)), (255, 255, 255, 255))
        text = (out / 'template.xml').read_text()
        self.assertIn('<frame id="frame2"><liveitem>\n\t\t<image>vmu.png</image>', text, 'right of the start button')
        self.assertIn('<target>psla:vmu</target>', text)

    def test_a_missing_picture_is_named(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        source = Path(temp.name)
        disc(source)
        (source / 'BIG.GIF').unlink()
        with self.assertRaisesRegex(SystemExit, 'BIG.GIF'):
            self.livearea.make(source, source / 'out')


if __name__ == '__main__':
    unittest.main()
