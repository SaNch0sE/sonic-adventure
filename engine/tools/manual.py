"""The guide the Vita opens from the game's LiveArea page: eight pictures, drawn here from the text below. They hold
nothing of the disc or of the publisher's art, so they are kept in the tree (engine/vita/manual) and go into the kit.

    manual.py [OUT]

The Vita takes sce_sys/manual/001.png, 002.png and on, with no gap: 960x544, as 8-bit palette PNGs. The font is Open
Sans (Apache License 2.0), found with fontconfig. Its files are not kept here, only the drawn letters.
"""
import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

SIZE = (960, 544)
SCALE = 2  # drawn this much larger, then made smaller, for smooth edges
LEFT, RIGHT, TOP, BOTTOM = 56, 904, 92, 478  # the Vita's own bar, with the page's number, covers what is below
BACK, BOX, LINE = (13, 27, 62), (24, 44, 92), (70, 98, 160)
WHITE, SOFT, ACCENT = (255, 255, 255), (188, 203, 232), (255, 208, 64)
TITLE, HEAD, TEXT, SMALL = 36, 25, 23, 19
CROSS, CIRCLE, SQUARE, TRIANGLE = (130, 170, 255), (255, 120, 120), (255, 150, 215), (110, 225, 170)
FOLDER = 'ux0:data/sonicadventure/'


def font_file(style):
    found = subprocess.run(['fc-match', '-f', '%{family}|%{file}', f'Open Sans:style={style}'],
                           capture_output=True, text=True, check=True).stdout
    family, path = found.split('|')
    if 'Open Sans' not in family:
        raise SystemExit('manual: the Open Sans font is not installed')
    return path


class Page:
    def __init__(self, number, title):
        self.im = Image.new('RGB', (SIZE[0] * SCALE, SIZE[1] * SCALE), BACK)
        self.draw = ImageDraw.Draw(self.im)
        self.number, self.title, self.y = number, title, TOP
        self.up = 0  # how much higher a drawing is put than its numbers say
        self.text(LEFT, 18, title, TITLE, WHITE, True)
        self.box((LEFT, 70, LEFT + 72, 74), ACCENT, radius=2)

    fonts = {}

    def font(self, size, bold):
        key = size, bold
        if key not in self.fonts:
            self.fonts[key] = ImageFont.truetype(font_file('Bold' if bold else 'Regular'), size * SCALE)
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
    p.lines('Ce portage non officiel du jeu Dreamcast', 'utilise votre disque.')
    p.y += 10
    for i, title in enumerate(TITLES[1:], 2):
        y = p.y + (i - 2) * 37
        p.text(LEFT + 24, y, str(i), TEXT, ACCENT, True, 'ma')
        p.text(LEFT + 60, y, title)
    p.text(LEFT, 446, 'Dès la version 0.1.8', SMALL, SOFT)


def controls(p):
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
    label(146, (('L', ACCENT), ('Caméra G', WHITE)), ((224, 146), (336, 146), (336, 164)), False)
    label(240, (('Flèches', ACCENT), ('Menus', WHITE)), ((224, 252), (290, 252)), False)
    label(300, (('Stick G', ACCENT), ('Bouger', WHITE)), ((224, 312), (299, 312)), False)
    label(146, (('R', ACCENT), ('Caméra D', WHITE)), ((736, 146), (624, 146), (624, 164)), True)
    label(312, (('Stick D', ACCENT), ('Caméra', WHITE)), ((736, 312), (661, 312)), True)
    label(384, (('Start', ACCENT), ('Pause', WHITE)), ((736, 384), (644, 384), (644, 348)), True)
    label(384, (('Select', ACCENT), ('Options', WHITE)), ((224, 384), (618, 384), (618, 348)), False)
    for x, name, words in ((LEFT, 'cross', 'Saut'), (210, 'circle', 'Action'), (376, 'square', 'Action'),
                           (542, 'triangle', 'Prise, zoom')):
        p.button(x + 15, 452, name)
        p.text(x + 42, 452, words, TEXT, anchor='lm')
    p.text(LEFT, 488, 'Réglages dans Options (page 5).', SMALL, SOFT)


def settings(p):
    x = p.key(LEFT, p.y + 16, 'Select')
    p.text(x + 14, p.y, 'ouvre les options à l’écran titre, dans les menus et en jeu.')
    p.y += 50
    x = p.key(LEFT, p.y + 16, 'L')
    x = p.key(x + 8, p.y + 16, 'R')
    p.text(x + 14, p.y, 'changent d’onglet.')
    p.y += 62
    p.rows((('Écran', 'Format et cadence d’image'), ('Filtres', 'Filtres de télévision à tube'),
            ('Touches', 'Fonction des touches'), ('Copies', 'Copies de la partie')), 170)
    p.y += 14
    p.lines('Fermez les options pour valider les réglages.', 'Options indisponibles pendant les vidéos.',
            colour=SOFT)


def picture(p):
    p.head('Format')
    p.lines('4:3 d’origine ou 16:9 en plein écran pendant le jeu.', 'Menus et films en 4:3.')
    p.y += 12
    p.head('Cadence')
    p.lines('30 i/s à l’origine. Le mode 60 i/s est expérimental.',
            'Retour à 30 i/s dans les scènes complexes.')
    p.y += 12
    p.head('Filtre')
    p.lines('Trinitron, Fentes et Grille imitent les téléviseurs à tube.',
            'Net accentue les traits. Chaque filtre est réglable.')


def changing(p):
    p.lines('Lignes pour la Dreamcast, colonnes pour la Vita.')
    p.y += 12
    names = ('cross', 'circle', 'square', 'triangle')
    p.box((LEFT, p.y, RIGHT, p.y + 158), BOX, LINE)
    for row, (words, mine) in enumerate((('Saut', 0), ('Action', 1), ('Prise, zoom', 3))):
        y = p.y + 34 + row * 45
        p.text(LEFT + 24, y, words, TEXT, ACCENT if not row else WHITE, not row, 'lm')
        for i, name in enumerate(names):
            x = 400 + i * 100
            if i == mine:
                p.box((x - 24, y - 20, x + 24, y + 20), LINE, ACCENT if not row else None, 6)
            p.button(x, y, name)
    p.y += 180
    p.rows((('Flèches', 'Se déplacer'), ('Croix', 'Activer ou non'),
            ('Réinitialiser', 'Réglages initiaux')), 220, 38)
    p.y += 8
    p.lines('Chaque action garde au moins une touche.', colour=SOFT)


def saves(p):
    p.box((LEFT, p.y, RIGHT, p.y + 164), BOX, LINE)
    for i, (name, date, time) in enumerate((('Copier', '', ''), ('Avant Chaos 4', '24 déc 2026', '20:15'),
                                            ('Copie 1', '23 déc 2026', '18:40'))):
        y = p.y + 34 + i * 48
        p.text(LEFT + 24, y, name, TEXT, ACCENT if i == 1 else WHITE, i == 1, 'lm')
        p.text(560, y, date, anchor='lm')
        p.text(RIGHT - 24, y, time, anchor='rm')
    p.y += 180
    for x, name, words in ((LEFT, 'cross', 'Charger'), (260, 'triangle', 'Renommer'), (510, 'square', 'Effacer')):
        p.button(x + 15, p.y + 14, name)
        p.text(x + 42, p.y + 14, words, anchor='lm')
    p.y += 44
    p.lines('Copie de la sauvegarde, sans la position en jeu.',
            'Elle inclut les trois parties et vos Chao.',
            'Le jeu redémarre. L’ancienne partie reste', 'sous « Avant chargement ».', gap=32)


def damaged(p):
    p.head('Restauration automatique')
    p.lines('Le jeu garde la sauvegarde précédente.', 'En cas d’erreur, il la rétablit et vous avertit.')
    p.y += 12
    p.head('Si la copie est abîmée')
    p.lines('Le jeu propose de charger la dernière copie.')
    p.y += 12
    p.head('Fichiers')
    p.lines(FOLDER, colour=SOFT)
    p.rows((('card.bin', 'Partie'), ('card.bin.old', 'Sauvegarde précédente'),
            ('saves', 'Dossier des copies')), 200, 35)


def problems(p):
    p.head('Échec au démarrage')
    p.lines('Il faut kubridge 0.3 ou plus et le compilateur', 'de shaders Sony. Suivez les indications à l’écran.')
    p.y += 10
    p.head('Disque illisible')
    p.lines('Recopiez le disque complet dans', FOLDER + 'disk/')
    p.y += 10
    p.head('Arrêt sur erreur')
    p.lines('Ne relancez pas le jeu, il écraserait le journal.', 'Joindre ' + FOLDER + 'log.txt à',
            'github.com/SaNch0sE/sonic-adventure/issues')


TITLES = ('Sonic Adventure sur PS Vita', 'Touches', 'Options', 'Image', 'Changer les touches',
          'Sauvegardes et copies', 'Sauvegarde abîmée', 'Dépannage')
DRAWN = (welcome, controls, settings, picture, changing, saves, damaged, problems)


def make(out):
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    pages = []
    for number, (title, draw) in enumerate(zip(TITLES, DRAWN), 1):
        page = Page(number, title)
        draw(page)
        page.save(out)
        pages.append(page)
    return pages


if __name__ == '__main__':
    make(sys.argv[1] if len(sys.argv) > 1 else Path(__file__).parents[1] / 'vita' / 'manual')
