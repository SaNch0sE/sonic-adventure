"""The Vita home screen's pictures, made from one's own disc: the art of the game's homepage, the offline web pages the
disc holds for the Dreamcast's browser. The pictures stay Sega's, so they are made where the disc is and never kept in
the tree.

    livearea.py DISC OUT

DISC is a folder of the disc's files, OUT the folder for icon0.png 128x128, bg0.png 840x500, startup.png 280x158 and
template.xml, as native.mk's NATIVE_LIVEAREA takes them: 8-bit palette PNGs, as the Vita's home screen wants.

- bg0: the homepage's watercolour water (SP_BG_E.JPG's panel), the six heroes standing along the bottom on a soft white
  fade
- startup: the game's logo (ICO_ADV.GIF) on the water
- icon0: Sonic (SONIC.GIF) on the water
"""
import sys
from pathlib import Path

from PIL import Image, ImageFilter

HEROES = ('SONIC', 'TAILS', 'KNUCKLES', 'AMY', 'BIG', 'E102')
# each hero's height on the background, in pixels: Sonic leads, E-102 stands a little taller than the rest
HEIGHTS = {'SONIC': 190, 'E102': 185}
HEIGHT = 175
WATER = 'SP_BG_E.JPG'
WATER_BOX = (30, 130, 330, 400)  # the panel of water, below the page's title bar and left of its Sonic
LOGO = 'ICO_ADV.GIF'
MARGIN = 10
TEMPLATE = '''<?xml version="1.0" encoding="utf-8"?>
<livearea style="a1" format-ver="01.00" content-rev="2">
\t<livearea-background><image>bg0.png</image></livearea-background>
\t<gate><startup-image>startup.png</startup-image></gate>
</livearea>
'''


def read(source, name):
    path = source / name
    if not path.is_file():
        raise SystemExit(f'livearea: {path} is missing: DISC must be a folder of the disc\'s files')
    with Image.open(path) as im:
        return im.convert('RGBA')


def cut(im):
    """a figure without its transparent margin"""
    box = im.getchannel('A').getbbox()
    return im.crop(box) if box else im


def sized(im, height):
    return im.resize((max(1, round(im.width * height / im.height)), height), Image.LANCZOS)


def fitted(im, width, height):
    scale = min(width / im.width, height / im.height)
    return im.resize((max(1, round(im.width * scale)), max(1, round(im.height * scale))), Image.LANCZOS)


def water(source, size, blur):
    field = read(source, WATER).crop(WATER_BOX).resize(size, Image.BICUBIC)
    return field.filter(ImageFilter.GaussianBlur(blur))


def fade(size, height, strongest):
    """white, clear at its top and strongest at the bottom, height high"""
    w, h = size
    layer = Image.new('RGBA', size, (255, 255, 255, 0))
    for y in range(h - height, h):
        alpha = round(strongest * 255 * (y - (h - height)) / height)
        layer.paste((255, 255, 255, alpha), (0, y, w, y + 1))
    return layer


def background(source):
    size = (840, 500)
    picture = Image.alpha_composite(water(source, size, 3), fade(size, 150, 0.55))
    heroes = [sized(cut(read(source, f'{name}.GIF')), HEIGHTS.get(name, HEIGHT)) for name in HEROES]
    # spread along the width, overlapping when they are wider than it
    gap = (size[0] - 2 * MARGIN - sum(h.width for h in heroes)) / (len(heroes) - 1)
    x = MARGIN
    for hero in heroes:
        picture.alpha_composite(hero, (round(x), size[1] - MARGIN - hero.height))
        x += hero.width + gap
    return picture


def centred(source, size, figure, room):
    picture = water(source, size, 4)
    art = fitted(cut(figure), *room)
    picture.alpha_composite(art, ((size[0] - art.width) // 2, (size[1] - art.height) // 2))
    return picture


def palette(im):
    """an 8-bit palette PNG's image, as the Vita's home screen takes"""
    return im.convert('RGB').quantize(256, method=Image.Quantize.MEDIANCUT)


def make(source, out):
    source, out = Path(source), Path(out)
    pictures = {
        'bg0.png': background(source),
        'startup.png': centred(source, (280, 158), read(source, LOGO), (250, 140)),
        'icon0.png': centred(source, (128, 128), read(source, 'SONIC.GIF'), (120, 120)),
    }
    out.mkdir(parents=True, exist_ok=True)
    for name, picture in pictures.items():
        palette(picture).save(out / name)
    (out / 'template.xml').write_text(TEMPLATE)


def main(argv):
    if len(argv) != 3:
        raise SystemExit(__doc__)
    make(argv[1], argv[2])


if __name__ == '__main__':
    main(sys.argv)
