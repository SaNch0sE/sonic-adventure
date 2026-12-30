"""The guide the Vita opens from the game's LiveArea page: nine pictures in each language, drawn here from the text in
translations/ (translations.py). They hold nothing of the disc or of the publisher's art, so they are kept in the tree
(engine/vita/manual) and go into the kit.

    manual.py [OUT]

The Vita takes sce_sys/manual/001.png, 002.png and on, with no gap: 960x544, as 8-bit palette PNGs. A language's own lie
in a folder beside them, named by its number. The fonts are Open Sans (Apache License 2.0) and, for Japanese, Noto Sans
CJK JP (SIL Open Font License 1.1), found with fontconfig. Their files are not kept here, only the drawn letters.
"""
import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

import translations

SIZE = (960, 544)
SCALE = 2  # drawn this much larger, then made smaller, for smooth edges
LEFT, RIGHT, TOP, BOTTOM = 56, 904, 92, 478  # the Vita's own bar, with the page's number, covers what is below
BACK, BOX, LINE = (13, 27, 62), (24, 44, 92), (70, 98, 160)
WHITE, SOFT, ACCENT = (255, 255, 255), (188, 203, 232), (255, 208, 64)
TITLE, HEAD, TEXT, SMALL = 36, 25, 23, 19
CROSS, CIRCLE, SQUARE, TRIANGLE = (130, 170, 255), (255, 120, 120), (255, 150, 215), (110, 225, 170)
FOLDER = 'ux0:data/sonicadventure/'


def font_file(style, family='Open Sans'):
    """the font's file, and which of the fonts in it"""
    found = subprocess.run(['fc-match', '-f', '%{family}|%{file}|%{index}', f'{family}:style={style}'],
                           capture_output=True, text=True, check=True).stdout
    name, path, index = found.split('|')
    if family not in name:
        raise SystemExit(f'manual: the {family} font is not installed')
    return path, int(index) & 0xffff  # above it is the style's number in a variable font


def font_of(family, bold, size):
    style = 'Bold' if bold else 'Regular'
    path, index = font_file(style, family)
    font = ImageFont.truetype(path, size, index)
    if '-VF' in path:
        font.set_variation_by_name(style)
    return font


class Page:
    def __init__(self, number, words, family='Open Sans'):
        title = words['titles'][number - 1]
        self.im = Image.new('RGB', (SIZE[0] * SCALE, SIZE[1] * SCALE), BACK)
        self.draw = ImageDraw.Draw(self.im)
        self.number, self.words, self.family, self.y = number, words, family, TOP
        self.up = 0  # how much higher a drawing is put than its numbers say
        self.text(LEFT, 18, title, TITLE, WHITE, True)
        self.box((LEFT, 70, LEFT + 72, 74), ACCENT, radius=2)

    fonts = {}

    def font(self, size, bold):
        key = self.family, size, bold
        if key not in self.fonts:
            self.fonts[key] = font_of(self.family, bold, size * SCALE)
        return self.fonts[key]

    def text(self, x, y, words, size=TEXT, colour=WHITE, bold=False, anchor='la'):
        """words at (x, y), and the x they end at. words off the page stop the run"""
        at = x * SCALE, (y - self.up) * SCALE
        font = self.font(size, bold)
        left, top, right, bottom = (v / SCALE for v in self.draw.textbbox(at, words, font=font, anchor=anchor))
        if left < 24 or right > SIZE[0] - 24 or top < 16 or bottom > BOTTOM:
            raise SystemExit(f'manual: page {self.number}: off the page: {words}')
        self.draw.text(at, words, font=font, fill=colour, anchor=anchor)
        return right

    def box(self, area, fill, outline=None, radius=12, width=2):
        x, y, right, bottom = area
        self.draw.rounded_rectangle([v * SCALE for v in (x, y - self.up, right, bottom - self.up)], radius * SCALE, fill, outline, width * SCALE)

    def line(self, *points, colour=LINE, width=2):
        self.draw.line([(x * SCALE, (y - self.up) * SCALE) for x, y in points], colour, width * SCALE, joint='curve')

    def ring(self, x, y, r, fill=None, outline=WHITE, width=2):
        y -= self.up
        self.draw.ellipse([v * SCALE for v in (x - r, y - r, x + r, y + r)], fill, outline, width * SCALE)

    def button(self, x, y, name, r=15):
        """one of the four face buttons, its middle at (x, y)"""
        self.ring(x, y, r, BACK, LINE)
        k = r * 0.48
        if name == 'cross':
            self.line((x - k, y - k), (x + k, y + k), colour=CROSS)
            self.line((x - k, y + k), (x + k, y - k), colour=CROSS)
        elif name == 'circle':
            self.ring(x, y, k * 1.15, None, CIRCLE)
        elif name == 'square':
            self.line((x - k, y - k), (x + k, y - k), (x + k, y + k), (x - k, y + k), (x - k, y - k - 1), colour=SQUARE)
        else:
            self.line((x, y - k * 1.2), (x + k * 1.15, y + k * 0.8), (x - k * 1.15, y + k * 0.8), (x, y - k * 1.2),
                      colour=TRIANGLE)

    def key(self, x, y, name):
        """a key with its name on it, its middle at height y; the x it ends at"""
        width = self.font(SMALL, True).getlength(name) / SCALE + 22
        self.box((x, y - 16, x + width, y + 16), BOX, LINE, 8)
        self.text(x + width / 2, y, name, SMALL, WHITE, True, 'mm')
        return x + width

    def head(self, words):
        self.text(LEFT, self.y, words, HEAD, ACCENT, True)
        self.y += 38

    def lines(self, *rows, colour=WHITE, gap=33):
        for row in rows:
            self.text(LEFT, self.y, row, TEXT, colour)
            self.y += gap

    def parts(self, name, gap=12):
        """a heading and its lines, one after another"""
        for i, (head, *rows) in enumerate(self.words[name]):
            self.y += gap if i else 0
            self.head(head)
            self.lines(*(row.format(folder=FOLDER) for row in rows))

    def rows(self, rows, column=250, gap=46):
        """a name and what it is, line by line"""
        for name, words in rows:
            self.text(LEFT, self.y, name, TEXT, ACCENT, True)
            self.text(LEFT + column, self.y, words)
            self.y += gap

    def save(self, folder):
        small = self.im.resize(SIZE, Image.LANCZOS)
        path = Path(folder) / f'{self.number:03d}.png'
        out = small.quantize(256, Image.Quantize.MAXCOVERAGE, dither=Image.Dither.NONE)
        # the palette's own background is a little off, and differently on each page: that shows from page to page
        back = out.getpixel((2, 2)) * 3
        palette = out.getpalette()
        palette[back:back + 3] = BACK
        out.putpalette(palette)
        out.save(path, optimize=True)


def welcome(p):
    p.lines(*p.words['welcome'])
    p.y += 10
    for i, title in enumerate(p.words['titles'][1:], 2):
        y = p.y + (i - 2) * 33
        p.text(LEFT + 24, y, str(i), TEXT, ACCENT, True, 'ma')
        p.text(LEFT + 60, y, title)
    p.text(LEFT, 446, p.words['since'], SMALL, SOFT)


def controls(p):
    w = p.words
    p.up = 38
    # the console
    p.box((270, 178, 690, 372), BOX, LINE, 92, 3)
    p.box((362, 200, 598, 350), BACK, LINE, 6)
    p.text(480, 275, 'PS Vita', SMALL, LINE, True, 'mm')
    p.box((300, 164, 372, 178), BOX, LINE, 5)
    p.box((588, 164, 660, 178), BOX, LINE, 5)
    for box in ((307, 226, 325, 278), (290, 243, 342, 261)):
        p.box(box, BACK, LINE, 4)
    p.box((309, 245, 323, 259), BACK, radius=0)
    p.ring(316, 312, 17, BACK, LINE)
    p.ring(644, 312, 17, BACK, LINE)
    for x, y, name in ((644, 230, 'triangle'), (666, 252, 'circle'), (644, 274, 'cross'), (622, 252, 'square')):
        p.button(x, y, name, 11)
    p.box((610, 340, 626, 348), BACK, LINE, 3, 1)
    p.box((636, 340, 652, 348), BACK, LINE, 3, 1)

    def label(y, words, points, right):
        p.line(*points, colour=SOFT, width=1)
        x = 744 if right else 216
        for i, (word, colour) in enumerate(words):
            p.text(x, y + i * 24, word, SMALL, colour, not i, 'lm' if right else 'rm')
    label(146, (('L', ACCENT), (w['camera left'], WHITE)), ((224, 146), (336, 146), (336, 164)), False)
    label(240, ((w['d-pad'], ACCENT), (w['menus'], WHITE)), ((224, 252), (290, 252)), False)
    label(300, ((w['left stick'], ACCENT), (w['move'], WHITE)), ((224, 312), (299, 312)), False)
    label(146, (('R', ACCENT), (w['camera right'], WHITE)), ((736, 146), (624, 146), (624, 164)), True)
    label(312, ((w['right stick'], ACCENT), (w['camera'], WHITE)), ((736, 312), (661, 312)), True)
    label(384, (('Start', ACCENT), (w['pause'], WHITE)), ((736, 384), (644, 384), (644, 348)), True)
    label(384, (('Select', ACCENT), (w['settings'], WHITE)), ((224, 384), (618, 384), (618, 348)), False)
    for x, name, words in ((LEFT, 'cross', w['jump']), (210, 'circle', w['action']), (376, 'square', w['action']),
                           (542, 'triangle', w['grab'])):
        p.button(x + 15, 452, name)
        p.text(x + 42, 452, words, TEXT, anchor='lm')
    p.text(LEFT, 488, w['change them'], SMALL, SOFT)


def settings(p):
    x = p.key(LEFT, p.y + 16, 'Select')
    p.text(x + 14, p.y, p.words['select opens'])
    p.y += 50
    x = p.key(LEFT, p.y + 16, 'L')
    x = p.key(x + 8, p.y + 16, 'R')
    p.text(x + 14, p.y, p.words['l r'])
    p.y += 62
    p.rows(p.words['tabs'], 170, 40)
    p.y += 8
    p.lines(*p.words['settings notes'], colour=SOFT)


def picture(p):
    p.parts('picture')


def changing(p):
    w = p.words
    p.lines(w['table'])
    p.y += 12
    names = ('cross', 'circle', 'square', 'triangle')
    p.box((LEFT, p.y, RIGHT, p.y + 158), BOX, LINE)
    for row, (words, mine) in enumerate(((w['jump'], 0), (w['action'], 1), (w['grab'], 3))):
        y = p.y + 34 + row * 45
        p.text(LEFT + 24, y, words, TEXT, ACCENT if not row else WHITE, not row, 'lm')
        for i, name in enumerate(names):
            x = 400 + i * 100
            if i == mine:
                p.box((x - 24, y - 20, x + 24, y + 20), LINE, ACCENT if not row else None, 6)
            p.button(x, y, name)
    p.y += 174
    p.rows(w['changing'], 220, 33)
    p.y += 4
    p.lines(w['changing note'], colour=SOFT)


def vmu(p):
    p.parts('vmu')


def saves(p):
    w = p.words
    p.box((LEFT, p.y, RIGHT, p.y + 164), BOX, LINE)
    for i, (name, date, time) in enumerate(w['list']):
        y = p.y + 34 + i * 48
        p.text(LEFT + 24, y, name, TEXT, ACCENT if i == 1 else WHITE, i == 1, 'lm')
        p.text(560, y, date, anchor='lm')
        p.text(RIGHT - 24, y, time, anchor='rm')
    p.y += 180
    for x, name, words in ((LEFT, 'cross', w['use']), (260, 'triangle', w['rename']), (510, 'square', w['delete'])):
        p.button(x + 15, p.y + 14, name)
        p.text(x + 42, p.y + 14, words, anchor='lm')
    p.y += 44
    p.lines(*w['saves'], gap=32)


def damaged(p):
    p.parts('damaged')
    p.y += 12
    p.head(p.words['files'])
    p.lines(FOLDER, colour=SOFT)
    p.rows(tuple(zip(('card.bin', 'card.bin.old', 'saves'), p.words['file rows'])), 200, 35)


def problems(p):
    p.parts('problems', 10)


DRAWN = (welcome, controls, settings, picture, changing, vmu, saves, damaged, problems)


def make(out):
    """each language's pages into its folder of out"""
    for folder, language in translations.folders(translations.load()):
        (Path(out) / folder).mkdir(parents=True, exist_ok=True)
        for number, draw in enumerate(DRAWN, 1):
            page = Page(number, language['guide'], language.get('font', 'Open Sans'))
            draw(page)
            page.save(Path(out) / folder)


if __name__ == '__main__':
    make(sys.argv[1] if len(sys.argv) > 1 else Path(__file__).parents[1] / 'vita' / 'manual')
