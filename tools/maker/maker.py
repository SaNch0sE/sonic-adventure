"""Sonic Adventure for the PlayStation Vita: make the app from one's own disc.

    python3 maker.py DISC.gdi [OUT.vpk]

DISC.gdi is a dump of the Dreamcast disc, the .gdi beside its track files. The maker checks the disc is the one its
kit was made for, reads the game's data from it, and writes OUT.vpk (Sonic Adventure.vpk by default): the app with
the data in it and the home screen's pictures made from the disc's own art. Install the vpk with VitaShell, and copy
the whole dump, the .gdi and its tracks, to ux0:data/sonicadventure/disk/ on the Vita: the app reads the rest of the
game from there as it plays.

The kit, beside this file in kit/, holds the app's program and the recipe, which says where on the disc each byte of
the data lies. Neither holds a byte of the disc.
"""

import hashlib
import json
import struct
import sys
import tempfile
import zipfile
from pathlib import Path

HERE = Path(getattr(sys, '_MEIPASS', Path(__file__).parent))
sys.path.insert(0, str(HERE))
# run from the tree, the home screen's maker is engine/tools'; a packed maker carries it beside this file
sys.path.insert(1, str(HERE.parent.parent / 'engine' / 'tools'))
from gdrom import Disc  # noqa: E402
from disc_images import read_image  # noqa: E402

KIT = HERE / 'kit'


def say(text):
    print(text, flush=True)


def read_recipe(path):
    data = path.read_bytes()
    magic, version, count, copy_count, word_count = struct.unpack_from('<4sIIII', data)
    if magic != b'SARC' or version != 1:
        sys.exit(f'{path}: no recipe this maker reads')
    at, images = 20, []
    for _ in range(count):
        length = data[at]
        images.append((data[at + 1:at + 1 + length].decode(), struct.unpack_from('<I', data, at + 1 + length)[0]))
        at += 5 + length
    copies = list(struct.iter_unpack('<IIII', data[at:at + 16 * copy_count]))
    at += 16 * copy_count
    words = list(struct.iter_unpack('<II', data[at:at + 8 * word_count]))
    return images, copies, words


def check_disc(disc, manifest):
    ip = disc.ip()
    found = {'product': ip[0x40:0x4a].decode('ascii', 'replace').strip(),
             'version': ip[0x4a:0x50].decode('ascii', 'replace').strip(),
             'region': ip[0x30:0x38].decode('ascii', 'replace').strip()}
    want = manifest['disc']
    if found != want:
        sys.exit(f'This disc is {found["product"]} {found["version"]}, region {found["region"]}. This maker is for '
                 f'{want["product"]} {want["version"]}, region {want["region"]}.')
    say(f'Disc: {found["product"]} {found["version"]}, region {found["region"]}')


def game_data(disc, manifest):
    """The bytes of gamedata.bin, as engine/vita/gamedata.c reads it."""
    images, copies, words = read_recipe(KIT / 'recipe.bin')
    loaded = []
    for k, (name, size) in enumerate(images):
        data = read_image(disc, name)
        expect = manifest['images'][name]
        if len(data) != expect['size'] or hashlib.sha256(data).hexdigest() != expect['sha256']:
            sys.exit(f'{name} on this disc isn\'t the one the maker expects: is the dump whole?')
        loaded.append(data)
        if k % 25 == 0 or k == len(images) - 1:
            say(f'Reading the game: {k + 1} of {len(images)} files')
    runs = []
    for address, index, there, length in sorted(copies):
        piece = loaded[index][there:there + length]
        if runs and runs[-1][0] + len(runs[-1][1]) == address:
            runs[-1][1].extend(piece)
        else:
            runs.append((address, bytearray(piece)))
    out = bytearray(struct.pack('<4sIIIIIIIII', b'SAGB', 1, *manifest['anchors'], *manifest['segments'][0],
                                *manifest['segments'][1], len(words), len(runs)))
    for row in sorted(words):
        out += struct.pack('<II', *row)
    for address, piece in runs:
        out += struct.pack('<II', address, len(piece)) + piece + bytes(-len(piece) % 4)
    return bytes(out)


def home_screen(disc, folder):
    """The home screen's pictures from the disc's homepage art, by engine/tools/livearea.py's make."""
    import livearea
    art = Path(folder) / 'art'
    art.mkdir()
    for path in disc.files:
        if '/' not in path and path.rsplit('.', 1)[-1] in ('GIF', 'JPG'):
            (art / path).write_bytes(disc.read(path))
        elif path.rsplit('/', 1)[-1] == livearea.CARDS:
            (art / livearea.CARDS).write_bytes(disc.read(path))
    out = Path(folder) / 'livearea'
    out.mkdir()
    livearea.make(art, out)
    return out


def add_manual(z):
    """the guide the LiveArea page opens: the port's own pages, in engine/vita/manual, or beside a packed maker"""
    folder = HERE / 'manual' if hasattr(sys, '_MEIPASS') else HERE.parent.parent / 'engine' / 'vita' / 'manual'
    pages = [*sorted(folder.glob('*.png')), *sorted(folder.glob('*/*.png'))]  # English, then each language's folder
    if not pages:
        sys.exit(f'The guide\'s pages are missing from {folder}: get the whole source again')
    for page in pages:
        z.write(page, f'sce_sys/manual/{page.relative_to(folder).as_posix()}')


def add_skins(z):
    """the VMU's skins, which the app copies to the player's folder: from engine/vmu/skins, or beside a packed maker"""
    folder = HERE / 'skins' if hasattr(sys, '_MEIPASS') else HERE.parent.parent / 'engine' / 'vmu' / 'skins'
    skins = sorted(folder.glob('*.skin'))
    if not skins:
        sys.exit(f'The VMU\'s skins are missing from {folder}: get the whole source again')
    for skin in skins:
        z.write(skin, f'skins/{skin.name}')


def main(argv):
    if len(argv) not in (2, 3) or argv[1] in ('-h', '--help'):
        sys.exit(__doc__)
    gdi = Path(argv[1])
    vpk = Path(argv[2]) if len(argv) == 3 else Path('Sonic Adventure.vpk')
    manifest = json.loads((KIT / 'manifest.json').read_text())
    disc = Disc(gdi)
    check_disc(disc, manifest)
    data = game_data(disc, manifest)
    say(f'Game data: {len(data) // 1048576} MB')
    with tempfile.TemporaryDirectory() as folder:
        pictures = home_screen(disc, folder)
        say('Home screen pictures made')
        with zipfile.ZipFile(vpk, 'w', zipfile.ZIP_DEFLATED) as z:
            z.write(KIT / 'param.sfo', 'sce_sys/param.sfo')
            z.write(KIT / 'eboot.bin', 'eboot.bin')
            z.write(KIT / 'names.txt', 'names.txt')
            z.write(pictures / 'icon0.png', 'sce_sys/icon0.png')
            for name in ('bg0.png', 'startup.png', 'vmu.png', 'template.xml'):
                z.write(pictures / name, f'sce_sys/livearea/contents/{name}')
            add_manual(z)
            add_skins(z)
            z.writestr('gamedata.bin', data)
    say(f'Made {vpk}. Install it with VitaShell, and copy the whole dump to ux0:data/sonicadventure/disk/.')


if __name__ == '__main__':
    main(sys.argv)
