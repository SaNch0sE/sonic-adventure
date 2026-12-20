"""Pack the maker's kit: what the maker ships beside its code, none of it a byte of the disc. The stand-in program
(eboot.bin), its param.sfo and names.txt, the recipe, and manifest.json: the disc it was made from (product, version
and region from the boot header), each image's size and hash, so the maker can tell the user's disc is that disc,
and the link addresses bake reads from the stand-in program.

    REGION=eu python3 tools/maker/kit.py STAND_IN_DIR RECIPE GDI OUT

STAND_IN_DIR is the stand-in's native build tree, which holds eboot.bin, param.sfo, names.txt and sa1.elf. GDI is
the disc the recipe was made from, read only for its boot header and the images' hashes.
"""

import hashlib
import json
import os
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent))
from gdrom import Disc  # noqa: E402
from disc_images import read_image  # noqa: E402
import recipe as recipes  # noqa: E402
from gamedata_diff import symbols  # noqa: E402


def boot_header(disc):
    ip = disc.ip()
    return {'product': ip[0x40:0x4a].decode('ascii').strip(), 'version': ip[0x4a:0x50].decode('ascii').strip(),
            'region': ip[0x30:0x38].decode('ascii').strip()}


def main(stand_dir, recipe_path, gdi, out):
    stand_dir, out = Path(stand_dir), Path(out)
    out.mkdir(parents=True, exist_ok=True)
    for name in ('eboot.bin', 'param.sfo', 'names.txt'):
        shutil.copyfile(stand_dir / name, out / name)
    shutil.copyfile(recipe_path, out / 'recipe.bin')
    images, _, _ = recipes.read(recipe_path)
    disc = Disc(gdi)
    hashes = {}
    for name, size in images:
        data = read_image(disc, name)
        if len(data) != size:
            sys.exit(f'{name}: {len(data)} bytes on the disc, {size} in the recipe')
        hashes[name] = {'size': size, 'sha256': hashlib.sha256(data).hexdigest()}
    elf = stand_dir / 'sa1.elf'
    anchors = {name: at for at, _, name in symbols(os.environ.get('NM', 'arm-vita-eabi-nm'), str(elf))
               if name in ('gamedata_text_anchor', 'gamedata_data_anchor')}
    (text_lo, text_hi), (data_lo, data_hi) = recipes.segments(elf)
    manifest = {
        'disc': boot_header(disc),
        'images': hashes,
        'anchors': [anchors['gamedata_text_anchor'], anchors['gamedata_data_anchor']],
        'segments': [[text_lo, text_hi], [data_lo, data_hi]],
        'eboot_sha256': hashlib.sha256((out / 'eboot.bin').read_bytes()).hexdigest(),
    }
    (out / 'manifest.json').write_text(json.dumps(manifest, indent=1) + '\n')
    print(f'{out}: kit for {manifest["disc"]}, {len(hashes)} images')


if __name__ == '__main__':
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    main(*sys.argv[1:])
